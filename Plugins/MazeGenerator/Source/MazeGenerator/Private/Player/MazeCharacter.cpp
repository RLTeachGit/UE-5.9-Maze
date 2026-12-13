/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Player/MazeCharacter.h"
#include "Maze/MazeTypes.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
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

void AMazeCharacter::OnForward(const FInputActionValue&) { AddMovementInput(GetActorForwardVector(), 1.f); }
void AMazeCharacter::OnBack(const FInputActionValue&)    { AddMovementInput(GetActorForwardVector(), -1.f); }
void AMazeCharacter::OnRight(const FInputActionValue&)   { AddMovementInput(GetActorRightVector(), 1.f); }
void AMazeCharacter::OnLeft(const FInputActionValue&)    { AddMovementInput(GetActorRightVector(), -1.f); }

void AMazeCharacter::OnMoveStick(const FInputActionValue& Value)
{
	const FVector2D Stick = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), Stick.Y);
	AddMovementInput(GetActorRightVector(), Stick.X);
}

void AMazeCharacter::OnMouseLook(const FInputActionValue& Value)
{
	const FVector2D Mouse = Value.Get<FVector2D>();
	AddControllerYawInput(Mouse.X * MouseSensitivity);
	AddControllerPitchInput(-Mouse.Y * MouseSensitivity);   // Moving the mouse up looks up.
}

void AMazeCharacter::OnLookStick(const FInputActionValue& Value)
{
	const FVector2D Stick = Value.Get<FVector2D>();
	const float Degrees = GamepadTurnRate * (GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
	AddControllerYawInput(Stick.X * Degrees);
	AddControllerPitchInput(-Stick.Y * Degrees);
}

void AMazeCharacter::OnJumpPressed(const FInputActionValue&)
{
	if (bAllowJump)
	{
		Jump();
	}
}

void AMazeCharacter::OnJumpReleased(const FInputActionValue&)
{
	StopJumping();
}
