/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Enemies/MazeEnemy.h"
#include "Enemies/MazeProjectile.h"
#include "Enemies/MazeEnemyStatusWidget.h"
#include "Maze/MazeTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Player/MazeCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

AMazeEnemy::AMazeEnemy()
{
	// Only to keep the name and bar facing the player.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	// Two capsules block each other and so never overlap. This slightly larger area is what notices the touch.
	AttackArea = CreateDefaultSubobject<USphereComponent>(TEXT("AttackArea"));
	AttackArea->SetupAttachment(GetCapsuleComponent());
	AttackArea->InitSphereRadius(75.f);
	AttackArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AttackArea->SetCollisionObjectType(ECC_WorldDynamic);
	AttackArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	AttackArea->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	AttackArea->SetGenerateOverlapEvents(true);
	AttackArea->SetCanEverAffectNavigation(false);
	AttackArea->OnComponentBeginOverlap.AddDynamic(this, &AMazeEnemy::HandleAreaOverlap);

	Visuals = CreateDefaultSubobject<USceneComponent>(TEXT("Visuals"));
	Visuals->SetupAttachment(GetCapsuleComponent());

	// The plain body. There is no capsule among the engine's basic shapes, so it is a cylinder with a ball at each end.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	BodyMaterial = ShapeMaterial.Succeeded() ? ShapeMaterial.Object : nullptr;
	const auto MakePart = [this](const TCHAR* Name, UStaticMesh* Mesh, const FVector& At, const FVector& Scale)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Visuals);
		Part->SetStaticMesh(Mesh);
		Part->SetRelativeLocation(At);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		return Part;
	};
	// The basic shapes are 100 across. The capsule is 68 across and 176 tall.
	UStaticMesh* Cylinder = CylinderMesh.Succeeded() ? CylinderMesh.Object.Get() : nullptr;
	UStaticMesh* Sphere = SphereMesh.Succeeded() ? SphereMesh.Object.Get() : nullptr;
	Body = MakePart(TEXT("Body"), Cylinder, FVector::ZeroVector, FVector(0.68, 0.68, 1.08));
	BodyTop = MakePart(TEXT("BodyTop"), Sphere, FVector(0.0, 0.0, 54.0), FVector(0.68));
	BodyBottom = MakePart(TEXT("BodyBottom"), Sphere, FVector(0.0, 0.0, -54.0), FVector(0.68));

	Status = CreateDefaultSubobject<UWidgetComponent>(TEXT("Status"));
	Status->SetupAttachment(GetCapsuleComponent());
	Status->SetRelativeLocation(FVector(0.0, 0.0, StatusHeight));
	Status->SetWidgetSpace(EWidgetSpace::World);
	Status->SetDrawSize(FVector2D(260.0, 64.0));
	Status->SetRelativeScale3D(FVector(0.5));
	Status->SetTwoSided(true);
	Status->SetBlendMode(EWidgetBlendMode::Transparent);
	Status->SetBackgroundColor(FLinearColor::Transparent);
	Status->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Status->SetGenerateOverlapEvents(false);
	Status->SetCanEverAffectNavigation(false);
	Status->SetCastShadow(false);
	StatusWidgetClass = UMazeEnemyStatusWidget::StaticClass();

	// Enemies made by a level when the game starts get an AI controller too, so AI Move To works.
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	ProjectileClass = AMazeProjectile::StaticClass();
}

void AMazeEnemy::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshLook();
}

void AMazeEnemy::BeginPlay()
{
	Super::BeginPlay();
	RefreshLook();
}

FString AMazeEnemy::GetEnemyName() const
{
	if (!EnemyName.IsEmpty())
	{
		return EnemyName;
	}
	FString Name = GetClass()->GetName();
	Name.RemoveFromEnd(TEXT("_C"));
	return Name;
}

float AMazeEnemy::GetHealthFraction() const
{
	return FMath::Clamp(Health / FMath::Max(MaxHealth, 1.f), 0.f, 1.f);
}

void AMazeEnemy::RefreshLook()
{
	for (UStaticMeshComponent* Part : { Body.Get(), BodyTop.Get(), BodyBottom.Get() })
	{
		if (!Part)
		{
			continue;
		}
		Part->SetVisibility(bShowDefaultBody);
		if (bShowDefaultBody && BodyMaterial)
		{
			UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
			if (!Dynamic)
			{
				Dynamic = UMaterialInstanceDynamic::Create(BodyMaterial, this);
				Part->SetMaterial(0, Dynamic);
			}
			Dynamic->SetVectorParameterValue(TEXT("Color"), BodyColor);
		}
	}

	if (!Status)
	{
		return;
	}
	Status->SetVisibility(bShowStatus);
	Status->SetRelativeLocation(FVector(0.0, 0.0, StatusHeight));
	if (StatusWidgetClass && Status->GetWidgetClass() != StatusWidgetClass)
	{
		Status->SetWidgetClass(StatusWidgetClass);
	}
	if (UMazeEnemyStatusWidget* Widget = Cast<UMazeEnemyStatusWidget>(Status->GetUserWidgetObject()))
	{
		Widget->Label = GetEnemyName();
		Widget->Fraction = GetHealthFraction();
	}
}

void AMazeEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Status || !bShowStatus)
	{
		return;
	}
	// The widget is made a moment after the game starts, so keep it filled in.
	if (UMazeEnemyStatusWidget* Widget = Cast<UMazeEnemyStatusWidget>(Status->GetUserWidgetObject()))
	{
		Widget->Label = GetEnemyName();
		Widget->Fraction = GetHealthFraction();
	}
	// Turn the name and bar to face whoever is looking.
	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	if (Player && Player->PlayerCameraManager)
	{
		// Flat to the screen rather than aimed at the camera, so the bar stays level wherever the enemy is in view.
		Status->SetWorldRotation((-Player->PlayerCameraManager->GetCameraRotation().Vector()).Rotation());
	}
}

void AMazeEnemy::PrintMessage(const FString& Message, FLinearColor Color) const
{
	if (!bPrintMessages)
	{
		return;
	}
	UE_LOG(LogMaze, Log, TEXT("%s: %s"), *GetName(), *Message);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 4.f, Color.ToFColor(true), Message);
	}
}

float AMazeEnemy::TakeHit(AActor* From, float Damage, const FString& Description)
{
	if (bDead)
	{
		return 0.f;
	}
	Damage = FMath::Clamp(Damage, 0.f, 1000.f);
	const float Blocked = FMath::Clamp(Defend(From, Damage, Description), 0.f, Damage);
	const float Lost = FMath::Min((Damage - Blocked) / FMath::Max(DamagePerHealthPoint, 0.01f), Health);
	Health -= Lost;
	RefreshLook();

	HitTaken(From, Damage, Blocked, Lost, Description);
	if (Lost > 0.f)
	{
		OnHealthChanged.Broadcast(this, Health, -Lost);
	}
	if (Health <= 0.f)
	{
		Health = 0.f;
		bDead = true;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(CooldownTimer);
		}
		Died(From);
		OnDied.Broadcast(this, From);
		if (bDestroyWhenDead)
		{
			Destroy();
		}
	}
	return Lost;
}

float AMazeEnemy::Defend_Implementation(AActor* From, float Damage, const FString& Description)
{
	return Defence;
}

void AMazeEnemy::HitTaken_Implementation(AActor* From, float Damage, float Blocked, float HealthLost, const FString& Description)
{
	PrintMessage(FString::Printf(TEXT("%s hit (%s): damage %.0f, blocked %.0f, health lost %.1f, health now %.1f"),
		*GetEnemyName(), Description.IsEmpty() ? TEXT("hit") : *Description, Damage, Blocked, HealthLost, Health), FLinearColor(1.f, 0.7f, 0.3f));
}

void AMazeEnemy::Died_Implementation(AActor* KilledBy)
{
	PrintMessage(FString::Printf(TEXT("%s died"), *GetEnemyName()), FLinearColor(1.f, 0.7f, 0.3f));
}

float AMazeEnemy::Heal(float Amount)
{
	if (bDead || Amount <= 0.f)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = FMath::Min(Health + Amount, FMath::Max(MaxHealth, Before));
	const float Gained = Health - Before;
	RefreshLook();
	if (Gained > 0.f)
	{
		OnHealthChanged.Broadcast(this, Health, Gained);
	}
	return Gained;
}

void AMazeEnemy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CooldownTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool AMazeEnemy::MayAttack(const AMazeCharacter* Target) const
{
	return Target && !Target->IsDead() && (!bOnlyAttackPlayers || Cast<APlayerController>(Target->GetController()) != nullptr);
}

AMazeCharacter* AMazeEnemy::GetTouchedTarget() const
{
	TArray<AActor*> Touching;
	AttackArea->GetOverlappingActors(Touching, AMazeCharacter::StaticClass());
	for (AActor* Actor : Touching)
	{
		AMazeCharacter* Character = Cast<AMazeCharacter>(Actor);
		if (MayAttack(Character))
		{
			return Character;
		}
	}
	return nullptr;
}

void AMazeEnemy::HandleAreaOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	UWorld* World = GetWorld();
	if (!bAttackOnTouch || !World || World->GetTimerManager().IsTimerActive(CooldownTimer) || !MayAttack(Cast<AMazeCharacter>(OtherActor)))
	{
		return;
	}
	TouchAttack();
}

void AMazeEnemy::TouchAttack()
{
	AMazeCharacter* Target = bAttackOnTouch ? GetTouchedTarget() : nullptr;
	if (!Target)
	{
		return;
	}
	Attack(Target);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(CooldownTimer, this, &AMazeEnemy::TouchAttack, FMath::Max(AttackCooldown, 0.05f), false);
	}
}

float AMazeEnemy::Attack(AMazeCharacter* Target)
{
	if (!Target || bDead)
	{
		return 0.f;
	}
	// The enemy says what it inflicts. What the player does about it is the player's business.
	const float Lost = Target->TakeHit(this, AttackPower, AttackDescription);
	ReceiveAttackLanded(Target, Lost);
	OnAttacked.Broadcast(this, Target, Lost);
	return Lost;
}

AMazeProjectile* AMazeEnemy::Fire(AActor* Target)
{
	UWorld* World = GetWorld();
	if (!World || !ProjectileClass || bDead)
	{
		return nullptr;
	}
	const FVector From = GetActorLocation() + FVector(0.0, 0.0, BaseEyeHeight);
	FVector Direction = Target ? (Target->GetActorLocation() - From) : GetActorForwardVector();
	if (!Direction.Normalize())
	{
		Direction = GetActorForwardVector();
	}

	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.Instigator = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Start just outside this enemy's own body.
	return World->SpawnActor<AMazeProjectile>(ProjectileClass, From + Direction * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 30.f),
		Direction.Rotation(), Parameters);
}
