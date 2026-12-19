/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Enemies/MazeProjectile.h"
#include "Player/MazeCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

AMazeProjectile::AMazeProjectile()
{
	PrimaryActorTick.bCanEverTick = false;

	Collider = CreateDefaultSubobject<USphereComponent>(TEXT("Collider"));
	SetRootComponent(Collider);
	Collider->InitSphereRadius(15.f);
	// Stopped by walls and floors, passes through everything else, and notices characters.
	Collider->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collider->SetCollisionObjectType(ECC_WorldDynamic);
	Collider->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collider->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collider->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Collider->SetGenerateOverlapEvents(true);
	Collider->SetCanEverAffectNavigation(false);

	Visuals = CreateDefaultSubobject<USceneComponent>(TEXT("Visuals"));
	Visuals->SetupAttachment(Collider);

	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	Ball->SetupAttachment(Visuals);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		Ball->SetStaticMesh(SphereMesh.Object);
	}
	Ball->SetRelativeScale3D(FVector(0.3));
	Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ball->SetGenerateOverlapEvents(false);
	Ball->SetCanEverAffectNavigation(false);
	Ball->SetCastShadow(false);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->SetUpdatedComponent(Collider);
	Movement->InitialSpeed = Speed;
	Movement->MaxSpeed = 0.f;
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;
	Movement->bShouldBounce = false;
	Movement->OnProjectileStop.AddDynamic(this, &AMazeProjectile::HandleStopped);
}

void AMazeProjectile::BeginPlay()
{
	Super::BeginPlay();
	// Speed may have been changed in a Blueprint child or on the spawned actor.
	Movement->Velocity = GetActorForwardVector() * Speed;
	SetLifeSpan(FMath::Max(LifeTime, 0.1f));
}

void AMazeProjectile::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);
	AMazeCharacter* Target = Cast<AMazeCharacter>(OtherActor);
	// Never whoever fired it.
	if (bLanded || !Target || Target == GetOwner() || Target == GetInstigator() || Target->IsDead()
		|| (bOnlyHitPlayers && Cast<APlayerController>(Target->GetController()) == nullptr))
	{
		return;
	}
	bLanded = true;
	ApplyTo(Target);
	OnHitCharacter.Broadcast(this, Target);
	Destroy();
}

void AMazeProjectile::ApplyTo_Implementation(AMazeCharacter* Target)
{
	if (Target)
	{
		// The projectile says what it inflicts. What the player does about it is the player's business.
		Target->TakeHit(this, Damage, Description);
	}
}

void AMazeProjectile::HandleStopped(const FHitResult& ImpactResult)
{
	if (!bLanded)
	{
		bLanded = true;
		Destroy();
	}
}
