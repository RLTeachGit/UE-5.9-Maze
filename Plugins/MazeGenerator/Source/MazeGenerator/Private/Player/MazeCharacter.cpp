/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Player/MazeCharacter.h"
#include "Maze/MazeTypes.h"
#include "LockAndKey/MazePickup.h"
#include "Enemies/MazeEnemy.h"
#include "Engine/Engine.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"

AMazeCharacter::AMazeCharacter()
{
	PrimaryActorTick.bCanEverTick = false;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	// First-person camera at eye height that turns with the mouse.
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
	Camera->bUsePawnControlRotation = true;

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->AirControl = 0.2f;
}

void AMazeCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	StartingHealth = Health;
	if (Health <= 0.f)
	{
		Die(nullptr);
	}
}

void AMazeCharacter::CreateInput()
{
	if (MappingContext)
	{
		return;
	}

	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name, RF_Transient);
		Action->ValueType = Type;
		return Action;
	};

	ForwardAction   = MakeAction(TEXT("MazeForward"),   EInputActionValueType::Boolean);
	BackAction      = MakeAction(TEXT("MazeBack"),      EInputActionValueType::Boolean);
	LeftAction      = MakeAction(TEXT("MazeLeft"),      EInputActionValueType::Boolean);
	RightAction     = MakeAction(TEXT("MazeRight"),     EInputActionValueType::Boolean);
	JumpAction      = MakeAction(TEXT("MazeJump"),      EInputActionValueType::Boolean);
	MoveStickAction = MakeAction(TEXT("MazeMoveStick"), EInputActionValueType::Axis2D);
	MouseLookAction = MakeAction(TEXT("MazeMouseLook"), EInputActionValueType::Axis2D);
	LookStickAction = MakeAction(TEXT("MazeLookStick"), EInputActionValueType::Axis2D);

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("MazeInput"), RF_Transient);
	MappingContext->MapKey(ForwardAction, EKeys::W);
	MappingContext->MapKey(ForwardAction, EKeys::Up);
	MappingContext->MapKey(BackAction, EKeys::S);
	MappingContext->MapKey(BackAction, EKeys::Down);
	MappingContext->MapKey(LeftAction, EKeys::A);
	MappingContext->MapKey(LeftAction, EKeys::Left);
	MappingContext->MapKey(RightAction, EKeys::D);
	MappingContext->MapKey(RightAction, EKeys::Right);
	MappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	MappingContext->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
	MappingContext->MapKey(MoveStickAction, EKeys::Gamepad_Left2D);
	MappingContext->MapKey(MouseLookAction, EKeys::Mouse2D);
	MappingContext->MapKey(LookStickAction, EKeys::Gamepad_Right2D);
}

void AMazeCharacter::AddInputMapping()
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (Subsystem)
	{
		CreateInput();
		if (!Subsystem->HasMappingContext(MappingContext))
		{
			Subsystem->AddMappingContext(MappingContext, 0);
		}
	}
}

void AMazeCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	AddInputMapping();
	ApplyLookLimits();
}

const FMazeLookSettings& AMazeCharacter::GetLookSettings() const
{
	return bUseProjectLookSettings ? GetDefault<UMazeInputSettings>()->Look : Look;
}

void AMazeCharacter::SetLookSettings(const FMazeLookSettings& NewSettings)
{
	Look = NewSettings;
	bUseProjectLookSettings = false;
	ApplyLookLimits();
}

void AMazeCharacter::ApplyLookLimits()
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		const FMazeLookSettings& Settings = GetLookSettings();
		PlayerController->PlayerCameraManager->ViewPitchMax = FMath::Clamp(Settings.MaxLookUp, 0.f, 89.f);
		PlayerController->PlayerCameraManager->ViewPitchMin = -FMath::Clamp(Settings.MaxLookDown, 0.f, 89.f);
	}
}

void AMazeCharacter::TurnView(double YawDegrees, double PitchDegrees)
{
	AController* MyController = GetController();
	if (!MyController)
	{
		return;
	}
	const FMazeLookSettings& Settings = GetLookSettings();
	FRotator View = MyController->GetControlRotation();
	View.Yaw += YawDegrees;
	View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + PitchDegrees,
		-static_cast<double>(Settings.MaxLookDown), static_cast<double>(Settings.MaxLookUp));
	View.Roll = 0.0;
	MyController->SetControlRotation(View);
}

void AMazeCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogMaze, Warning, TEXT("Maze Character needs Enhanced Input. In Project Settings > Input, set Default Input Component Class to EnhancedInputComponent."));
		return;
	}

	CreateInput();
	Input->BindAction(ForwardAction, ETriggerEvent::Triggered, this, &AMazeCharacter::OnForward);
	Input->BindAction(BackAction, ETriggerEvent::Triggered, this, &AMazeCharacter::OnBack);
	Input->BindAction(LeftAction, ETriggerEvent::Triggered, this, &AMazeCharacter::OnLeft);
	Input->BindAction(RightAction, ETriggerEvent::Triggered, this, &AMazeCharacter::OnRight);
	Input->BindAction(MoveStickAction, ETriggerEvent::Triggered, this, &AMazeCharacter::OnMoveStick);
	Input->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AMazeCharacter::OnMouseLook);
	Input->BindAction(LookStickAction, ETriggerEvent::Triggered, this, &AMazeCharacter::OnLookStick);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &AMazeCharacter::OnJumpPressed);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &AMazeCharacter::OnJumpReleased);

	AddInputMapping();
}

void AMazeCharacter::OnForward(const FInputActionValue&) { Walk(GetActorForwardVector(), 1.f); }
void AMazeCharacter::OnBack(const FInputActionValue&)    { Walk(GetActorForwardVector(), -1.f); }
void AMazeCharacter::OnRight(const FInputActionValue&)   { Walk(GetActorRightVector(), 1.f); }
void AMazeCharacter::OnLeft(const FInputActionValue&)    { Walk(GetActorRightVector(), -1.f); }

bool AMazeCharacter::CanMove_Implementation() const
{
	return !bIsDead;
}

void AMazeCharacter::Walk(FVector Direction, float Amount)
{
	if (CanMove())
	{
		AddMovementInput(Direction, Amount);
	}
}

void AMazeCharacter::OnMoveStick(const FInputActionValue& Value)
{
	// The same dead zone as looking, but no curve: walking should answer evenly.
	FMazeLookSettings Shape = GetLookSettings();
	Shape.StickCurve = 1.f;
	const FVector2D Stick = Shape.ShapeStick(Value.Get<FVector2D>());
	Walk(GetActorForwardVector(), Stick.Y);
	Walk(GetActorRightVector(), Stick.X);
}

void AMazeCharacter::OnMouseLook(const FInputActionValue& Value)
{
	const FMazeLookSettings& Settings = GetLookSettings();
	const FVector2D Mouse = Value.Get<FVector2D>() * Settings.MouseSensitivity;
	AddControllerYawInput(Mouse.X);
	AddControllerPitchInput(Settings.bInvertLookUpDown ? Mouse.Y : -Mouse.Y);   // Moving the mouse up looks up.
}

void AMazeCharacter::OnLookStick(const FInputActionValue& Value)
{
	const FMazeLookSettings& Settings = GetLookSettings();
	const FVector2D Stick = Settings.ShapeStick(Value.Get<FVector2D>());
	const double Seconds = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0;
	const double Pitch = Stick.Y * Settings.StickLookUpRate * Seconds;
	TurnView(Stick.X * Settings.StickTurnRate * Seconds, Settings.bInvertLookUpDown ? -Pitch : Pitch);
}

void AMazeCharacter::OnJumpPressed(const FInputActionValue&)
{
	if (bAllowJump && CanMove())
	{
		Jump();
	}
}

void AMazeCharacter::OnJumpReleased(const FInputActionValue&)
{
	StopJumping();
}

// ----- Health, hits and pickups -------------------------------------------------------------------------

namespace
{
	FString NameOf(const AActor* Actor)
	{
		if (!Actor)
		{
			return TEXT("something");
		}
		if (const AMazeEnemy* Enemy = Cast<AMazeEnemy>(Actor))
		{
			return Enemy->GetEnemyName();
		}
		FString Name = Actor->GetClass()->GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		return Name;
	}
}

void AMazeCharacter::PrintMessage(const FString& Message, FLinearColor Color) const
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

float AMazeCharacter::TakeHit(AActor* From, float Damage, const FString& Description)
{
	if (bIsDead)
	{
		return 0.f;
	}
	Damage = FMath::Clamp(Damage, 0.f, 1000.f);
	const float Blocked = FMath::Clamp(Defend(From, Damage, Description), 0.f, Damage);
	const float Lost = FMath::Min((Damage - Blocked) / FMath::Max(DamagePerHealthPoint, 0.01f), Health);
	Health -= Lost;

	HitTaken(From, Damage, Blocked, Lost, Description);
	if (Lost > 0.f)
	{
		OnHealthChanged.Broadcast(this, Health, -Lost);
	}
	if (Health <= 0.f)
	{
		Die(From);
	}
	return Lost;
}

void AMazeCharacter::Die(AActor* KilledBy)
{
	if (bIsDead)
	{
		return;
	}
	Health = 0.f;
	bIsDead = true;
	// Stop where it stands (it still falls if it was in the air). Looking around carries on.
	if (!CanMove())
	{
		StopJumping();
		ConsumeMovementInputVector();
		FVector Velocity = GetCharacterMovement()->Velocity;
		Velocity.X = 0.0;
		Velocity.Y = 0.0;
		GetCharacterMovement()->Velocity = Velocity;
	}
	Died(KilledBy);
	OnDied.Broadcast(this, KilledBy);
}

void AMazeCharacter::SetHealth(float NewHealth, AActor* From)
{
	if (bIsDead)
	{
		return;
	}
	const float Before = Health;
	Health = FMath::Max(NewHealth, 0.f);
	if (Health != Before)
	{
		OnHealthChanged.Broadcast(this, Health, Health - Before);
	}
	if (Health <= 0.f)
	{
		Die(From);
	}
}

float AMazeCharacter::Defend_Implementation(AActor* From, float Damage, const FString& Description)
{
	return Defence;
}

void AMazeCharacter::HitTaken_Implementation(AActor* From, float Damage, float Blocked, float HealthLost, const FString& Description)
{
	PrintMessage(FString::Printf(TEXT("Hit by %s (%s): damage %.0f, blocked %.0f, health lost %.1f, health now %.1f"),
		*NameOf(From), Description.IsEmpty() ? TEXT("hit") : *Description, Damage, Blocked, HealthLost, Health), FLinearColor(1.f, 0.35f, 0.3f));
}

void AMazeCharacter::Died_Implementation(AActor* KilledBy)
{
	PrintMessage(FString::Printf(TEXT("Died, killed by %s"), *NameOf(KilledBy)), FLinearColor::Red);
}

float AMazeCharacter::Heal(float Amount, AActor* From)
{
	if (bIsDead || Amount <= 0.f)
	{
		return 0.f;
	}
	const float Before = Health;
	Health = MaxHealth > 0.f ? FMath::Min(Health + Amount, FMath::Max(MaxHealth, Before)) : Health + Amount;
	const float Gained = Health - Before;
	Healed(Gained, From);
	if (Gained > 0.f)
	{
		OnHealthChanged.Broadcast(this, Health, Gained);
	}
	return Gained;
}

void AMazeCharacter::Healed_Implementation(float Amount, AActor* From)
{
	PrintMessage(FString::Printf(TEXT("Healed %.1f by %s, health now %.1f"), Amount, *NameOf(From), Health), FLinearColor(0.4f, 1.f, 0.5f));
}

void AMazeCharacter::Collect_Implementation(AMazePickup* Pickup)
{
	if (!Pickup)
	{
		return;
	}
	FString Message = FString::Printf(TEXT("Picked up %s, value %d"), *Pickup->GetPickupName(), Pickup->Value);
	if (!Pickup->SpecialPower.IsEmpty())
	{
		Message += FString::Printf(TEXT(", special power: %s"), *Pickup->SpecialPower);
	}
	PrintMessage(Message, FLinearColor(1.f, 0.9f, 0.3f));
	OnCollected.Broadcast(this, Pickup);
}

void AMazeCharacter::Revive(float NewHealth)
{
	const float Before = Health;
	bIsDead = false;
	Health = NewHealth > 0.f ? NewHealth : FMath::Max(StartingHealth, 1.f);
	if (Health != Before)
	{
		OnHealthChanged.Broadcast(this, Health, Health - Before);
	}
	Revived();
	OnRevived.Broadcast(this);
}

void AMazeCharacter::Revived_Implementation()
{
	PrintMessage(FString::Printf(TEXT("Back to life, health %.1f"), Health), FLinearColor(0.4f, 1.f, 0.5f));
}

float AMazeCharacter::GetHealthFraction() const
{
	return FMath::Clamp(Health / (MaxHealth > 0.f ? MaxHealth : 100.f), 0.f, 1.f);
}
