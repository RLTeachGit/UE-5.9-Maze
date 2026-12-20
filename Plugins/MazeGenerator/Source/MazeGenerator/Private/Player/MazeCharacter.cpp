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
#include "GameFramework/SpringArmComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "TimerManager.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"

AMazeCharacter::AMazeCharacter()
{
	// Ticks only in the views from outside, to tell the see-through walls where the camera is.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // After the camera has moved this frame.

	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	// First-person camera at eye height that turns with the mouse. In the other views it moves onto the boom.
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, EyeHeight));
	Camera->bUsePawnControlRotation = true;

	// The boom holds the camera away from the player in the views from outside. RefreshView sets it up for each.
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetCapsuleComponent());
	CameraBoom->TargetArmLength = ThirdPersonDistance;
	CameraBoom->bDoCollisionTest = false;

	// The plain body, like a Maze Enemy's: a cylinder with a ball at each end, and a visor to show which way it faces.
	Visuals = CreateDefaultSubobject<USceneComponent>(TEXT("Visuals"));
	Visuals->SetupAttachment(GetCapsuleComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	BodyMaterial = ShapeMaterial.Succeeded() ? ShapeMaterial.Object : nullptr;
	static ConstructorHelpers::FObjectFinder<UMaterialParameterCollection> ViewValues(TEXT("/MazeGenerator/Materials/MPC_MazeView.MPC_MazeView"));
	ViewCollection = ViewValues.Succeeded() ? ViewValues.Object : nullptr;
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
		Part->SetVisibility(false);   // Shown by RefreshView in the views from outside.
		return Part;
	};
	// The basic shapes are 100 across. The capsule is 68 across and 176 tall.
	UStaticMesh* Cylinder = CylinderMesh.Succeeded() ? CylinderMesh.Object.Get() : nullptr;
	UStaticMesh* Sphere = SphereMesh.Succeeded() ? SphereMesh.Object.Get() : nullptr;
	UStaticMesh* Cube = CubeMesh.Succeeded() ? CubeMesh.Object.Get() : nullptr;
	Body = MakePart(TEXT("Body"), Cylinder, FVector::ZeroVector, FVector(0.66, 0.66, 1.08));
	BodyTop = MakePart(TEXT("BodyTop"), Sphere, FVector(0.0, 0.0, 54.0), FVector(0.66));
	BodyBottom = MakePart(TEXT("BodyBottom"), Sphere, FVector(0.0, 0.0, -54.0), FVector(0.66));
	Visor = MakePart(TEXT("Visor"), Cube, FVector(24.0, 0.0, EyeHeight - 4.0), FVector(0.22, 0.5, 0.14));

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->AirControl = 0.2f;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 720.f, 0.f);
}

void AMazeCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshView();
}

void AMazeCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	StartingHealth = Health;
	RefreshView();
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
	NextViewAction  = MakeAction(TEXT("MazeNextView"),  EInputActionValueType::Boolean);
	TurnLeftAction  = MakeAction(TEXT("MazeTurnLeft"),  EInputActionValueType::Boolean);
	TurnRightAction = MakeAction(TEXT("MazeTurnRight"), EInputActionValueType::Boolean);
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
	MappingContext->MapKey(NextViewAction, EKeys::V);
	MappingContext->MapKey(NextViewAction, EKeys::Gamepad_RightThumbstick);
	MappingContext->MapKey(TurnLeftAction, EKeys::Q);
	MappingContext->MapKey(TurnLeftAction, EKeys::Gamepad_LeftShoulder);
	MappingContext->MapKey(TurnRightAction, EKeys::E);
	MappingContext->MapKey(TurnRightAction, EKeys::Gamepad_RightShoulder);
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
	FRotator Aim = MyController->GetControlRotation();
	Aim.Yaw += YawDegrees;
	Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch) + PitchDegrees,
		-static_cast<double>(Settings.MaxLookDown), static_cast<double>(Settings.MaxLookUp));
	Aim.Roll = 0.0;
	MyController->SetControlRotation(Aim);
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
	Input->BindAction(NextViewAction, ETriggerEvent::Started, this, &AMazeCharacter::OnNextView);
	Input->BindAction(TurnLeftAction, ETriggerEvent::Started, this, &AMazeCharacter::OnTurnLeft);
	Input->BindAction(TurnRightAction, ETriggerEvent::Started, this, &AMazeCharacter::OnTurnRight);

	AddInputMapping();
}

void AMazeCharacter::OnForward(const FInputActionValue&) { Walk(GetWalkForward(), 1.f); }
void AMazeCharacter::OnBack(const FInputActionValue&)    { Walk(GetWalkForward(), -1.f); }
void AMazeCharacter::OnRight(const FInputActionValue&)   { Walk(GetWalkRight(), 1.f); }
void AMazeCharacter::OnLeft(const FInputActionValue&)    { Walk(GetWalkRight(), -1.f); }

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
	Walk(GetWalkForward(), Stick.Y);
	Walk(GetWalkRight(), Stick.X);
}

void AMazeCharacter::OnMouseLook(const FInputActionValue& Value)
{
	if (IsViewFromAbove())
	{
		return;   // From above the camera stays put: Q and E turn it.
	}
	const FMazeLookSettings& Settings = GetLookSettings();
	const FVector2D Mouse = Value.Get<FVector2D>() * Settings.MouseSensitivity;
	AddControllerYawInput(Mouse.X);
	AddControllerPitchInput(Settings.bInvertLookUpDown ? Mouse.Y : -Mouse.Y);   // Moving the mouse up looks up.
}

void AMazeCharacter::OnLookStick(const FInputActionValue& Value)
{
	if (IsViewFromAbove())
	{
		return;
	}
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

// ----- View -----------------------------------------------------------------------------------------------

namespace
{
	const FName RoofTag(TEXT("hide_in_playback"));
	const FName UpperFloorTag(TEXT("hide_above_in_playback"));
}

void AMazeCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HiddenAboveTimer);
	}
	ShowHiddenAbove();
	UpdateSeeThrough(false);
	Super::EndPlay(EndPlayReason);
}

void AMazeCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateSeeThrough(GetView() != EMazeView::FirstPerson && bSeeThroughWalls && IsSeenThroughMe());
}

bool AMazeCharacter::IsSeenThroughMe() const
{
	// The holes and hiding belong to the first player's camera. Another Maze Character in the level, with no one
	// controlling it, must not move them. With no player at all (as in a test) the character answers for itself.
	const UWorld* World = GetWorld();
	const APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	return !PlayerController || PlayerController->GetViewTarget() == this;
}

void AMazeCharacter::UpdateSeeThrough(bool bOn)
{
	UWorld* World = GetWorld();
	if (!World || !ViewCollection)
	{
		return;
	}
	// Only the character that turned the hole on may move it or turn it off, so a spare one cannot undo the player's.
	if (!bOn && !bOwnsSeeThrough)
	{
		return;
	}
	bOwnsSeeThrough = bOn;
	// The camera as it really is this frame, after any smoothing, or the camera component if there is no player controller.
	FVector CameraAt = Camera ? Camera->GetComponentLocation() : GetActorLocation();
	if (const APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (PlayerController->PlayerCameraManager)
		{
			CameraAt = PlayerController->PlayerCameraManager->GetCameraLocation();
		}
	}
	const double HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.0;
	const FVector Middle = GetActorLocation();
	UKismetMaterialLibrary::SetVectorParameterValue(this, ViewCollection, TEXT("PlayerPosition"), FLinearColor(Middle.X, Middle.Y, Middle.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, ViewCollection, TEXT("CameraPosition"), FLinearColor(CameraAt.X, CameraAt.Y, CameraAt.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, ViewCollection, TEXT("SeeThrough"),
		FLinearColor(SeeThroughSize, bOn ? 1.f : 0.f, Middle.Z - HalfHeight - 5.0, 0.f));
}

void AMazeCharacter::UpdateHiddenAbove()
{
	UWorld* World = GetWorld();
	if (!World || GetView() == EMazeView::FirstPerson || !bHideWhatIsAbove || !IsSeenThroughMe())
	{
		ShowHiddenAbove();
		return;
	}

	// Looking at every actor is slow, so the tagged parts are found again only once a second, in case the level was rebuilt.
	if (World->GetTimeSeconds() >= NextPartSearchTime)
	{
		NextPartSearchTime = World->GetTimeSeconds() + 1.0;
		RoofParts.Reset();
		FloorParts.Reset();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (*It == this)
			{
				continue;
			}
			const bool bWholeActorIsRoof = It->ActorHasTag(RoofTag);
			for (UActorComponent* Component : It->GetComponents())
			{
				USceneComponent* Scene = Cast<USceneComponent>(Component);
				if (!Scene)
				{
					continue;
				}
				if (Scene->ComponentHasTag(UpperFloorTag))
				{
					FloorParts.Add(Scene);
				}
				else if (bWholeActorIsRoof || Scene->ComponentHasTag(RoofTag))
				{
					RoofParts.Add(Scene);
				}
			}
		}
	}

	const auto Hide = [this](USceneComponent* Scene, bool bHide)
	{
		const bool bHiddenByMe = HiddenByView.Contains(Scene);
		if (bHide && !bHiddenByMe && !Scene->bHiddenInGame)
		{
			Scene->SetHiddenInGame(true);
			HiddenByView.Add(Scene);
		}
		else if (!bHide && bHiddenByMe)
		{
			Scene->SetHiddenInGame(false);
			HiddenByView.Remove(Scene);
		}
	};

	for (const TWeakObjectPtr<USceneComponent>& Part : RoofParts)
	{
		if (USceneComponent* Scene = Part.Get())
		{
			Hide(Scene, true);
		}
	}
	// An upper floor's parts sit at that floor's height: hide the ones above the top of the player's head.
	const double Head = GetActorLocation().Z + (GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.0);
	for (const TWeakObjectPtr<USceneComponent>& Part : FloorParts)
	{
		if (USceneComponent* Scene = Part.Get())
		{
			Hide(Scene, Scene->GetComponentLocation().Z > Head);
		}
	}
}

void AMazeCharacter::ShowHiddenAbove()
{
	for (const TWeakObjectPtr<USceneComponent>& Part : HiddenByView)
	{
		if (USceneComponent* Scene = Part.Get())
		{
			Scene->SetHiddenInGame(false);
		}
	}
	HiddenByView.Reset();
	RoofParts.Reset();
	FloorParts.Reset();
	NextPartSearchTime = 0.0;
}

void AMazeCharacter::OnNextView(const FInputActionValue&)
{
	if (bAllowViewSwitching)
	{
		NextView();
	}
}

void AMazeCharacter::OnTurnLeft(const FInputActionValue&)  { TurnViewAround(false); }
void AMazeCharacter::OnTurnRight(const FInputActionValue&) { TurnViewAround(true); }

EMazeView AMazeCharacter::GetView() const
{
	return bUseProjectView ? GetDefault<UMazeInputSettings>()->View : View;
}

bool AMazeCharacter::IsViewFromAbove() const
{
	const EMazeView Now = GetView();
	return Now == EMazeView::TopDown || Now == EMazeView::Isometric;
}

void AMazeCharacter::SetView(EMazeView NewView)
{
	View = NewView;
	bUseProjectView = false;
	RefreshView();
}

void AMazeCharacter::NextView()
{
	const int32 Count = static_cast<int32>(EMazeView::Isometric) + 1;
	SetView(static_cast<EMazeView>((static_cast<int32>(GetView()) + 1) % Count));
}

void AMazeCharacter::TurnViewAround(bool bClockwise)
{
	if (IsViewFromAbove())
	{
		float& Turn = GetView() == EMazeView::TopDown ? TopDownTurn : IsometricTurn;
		Turn = FRotator::NormalizeAxis(Turn + (bClockwise ? -90.f : 90.f));
		RefreshView();
	}
}

FVector AMazeCharacter::GetWalkForward() const
{
	double Yaw = GetActorRotation().Yaw;
	switch (GetView())
	{
	case EMazeView::ThirdPerson:
		Yaw = GetControlRotation().Yaw;
		break;
	case EMazeView::TopDown:
	case EMazeView::Isometric:
		// Up the screen is the way the camera faces, flattened onto the floor.
		Yaw = CameraBoom ? CameraBoom->GetComponentRotation().Yaw : (GetView() == EMazeView::TopDown ? TopDownTurn : IsometricTurn);
		break;
	default:
		break;
	}
	return FRotator(0.0, Yaw, 0.0).Vector();
}

FVector AMazeCharacter::GetWalkRight() const
{
	const FVector Forward = GetWalkForward();
	return FVector(-Forward.Y, Forward.X, 0.0);
}

void AMazeCharacter::RefreshView()
{
	if (!Camera || !CameraBoom)
	{
		return;
	}
	const EMazeView Now = GetView();
	const bool bFirstPerson = Now == EMazeView::FirstPerson;
	const bool bFromAbove = IsViewFromAbove();
	const bool bChanged = !bViewApplied || AppliedView != Now;
	AController* MyController = GetController();

	// Where the camera hangs: at the eyes, or on the end of the boom.
	if (bFirstPerson)
	{
		if (Camera->GetAttachParent() != GetCapsuleComponent())
		{
			Camera->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::KeepRelativeTransform);
		}
		Camera->SetRelativeLocationAndRotation(FVector(0.0, 0.0, EyeHeight), FRotator::ZeroRotator);
		Camera->bUsePawnControlRotation = true;
		Camera->SetFieldOfView(FirstPersonFieldOfView);
	}
	else
	{
		if (Camera->GetAttachParent() != CameraBoom)
		{
			Camera->AttachToComponent(CameraBoom, FAttachmentTransformRules::KeepRelativeTransform, USpringArmComponent::SocketName);
		}
		Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Camera->bUsePawnControlRotation = false;
		Camera->SetFieldOfView(Now == EMazeView::Isometric ? IsometricFieldOfView : FirstPersonFieldOfView);
	}

	// The boom: swung by the mouse behind the player, or held still above.
	CameraBoom->bEnableCameraLag = false;
	switch (Now)
	{
	case EMazeView::ThirdPerson:
		CameraBoom->SetUsingAbsoluteRotation(false);
		CameraBoom->SetRelativeLocation(FVector(0.0, 0.0, ThirdPersonHeight));
		CameraBoom->TargetArmLength = ThirdPersonDistance;
		CameraBoom->bUsePawnControlRotation = true;
		CameraBoom->bEnableCameraRotationLag = false;
		// With see-through walls the camera stays where it is and the walls in the way open up. Without them,
		// the camera is pulled in front of a wall behind the player.
		CameraBoom->bDoCollisionTest = !(bSeeThroughWalls && ViewCollection);
		CameraBoom->ProbeSize = 12.f;
		break;
	case EMazeView::TopDown:
	case EMazeView::Isometric:
	{
		const bool bTopDown = Now == EMazeView::TopDown;
		CameraBoom->SetUsingAbsoluteRotation(true);
		CameraBoom->SetRelativeLocation(FVector::ZeroVector);
		CameraBoom->TargetArmLength = bTopDown ? TopDownHeight : IsometricDistance;
		CameraBoom->bUsePawnControlRotation = false;
		CameraBoom->bDoCollisionTest = false;
		// A turn with Q or E swings round smoothly rather than jumping.
		CameraBoom->bEnableCameraRotationLag = !bChanged;
		CameraBoom->CameraRotationLagSpeed = 8.f;
		// Straight down is a tiny bit off, so "up the screen" is never in doubt.
		CameraBoom->SetWorldRotation(FRotator(bTopDown ? -89.f : -IsometricAngle, bTopDown ? TopDownTurn : IsometricTurn, 0.f));
		break;
	}
	default:
		CameraBoom->bUsePawnControlRotation = false;
		CameraBoom->bDoCollisionTest = false;
		break;
	}

	// Turning: with the mouse in first person, towards the way it walks otherwise.
	bUseControllerRotationYaw = bFirstPerson;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = !bFirstPerson;
	}

	// Keep facing the same way across a change, so the view does not spin round.
	if (bChanged && bViewApplied && MyController)
	{
		if (bFirstPerson)
		{
			MyController->SetControlRotation(FRotator(0.0, GetActorRotation().Yaw, 0.0));
		}
		else if (Now == EMazeView::ThirdPerson)
		{
			MyController->SetControlRotation(FRotator(-15.0, GetActorRotation().Yaw, 0.0));
		}
	}

	// The body is seen in every view but first person.
	const bool bShowBody = bShowDefaultBody && !bFirstPerson;
	for (UStaticMeshComponent* Part : { Body.Get(), BodyTop.Get(), BodyBottom.Get(), Visor.Get() })
	{
		if (!Part)
		{
			continue;
		}
		Part->SetVisibility(bShowBody);
		if (bShowBody && BodyMaterial)
		{
			UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
			if (!Dynamic)
			{
				Dynamic = UMaterialInstanceDynamic::Create(BodyMaterial, this);
				Part->SetMaterial(0, Dynamic);
			}
			const bool bIsVisor = Part == Visor.Get();
			Dynamic->SetVectorParameterValue(TEXT("Color"), bIsVisor ? FLinearColor(0.02f, 0.02f, 0.03f) : BodyColor);
		}
	}

	// Hide what is above the player in the views from outside; show it again in first person.
	if (UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		if (!bFirstPerson && bHideWhatIsAbove)
		{
			if (!World->GetTimerManager().IsTimerActive(HiddenAboveTimer))
			{
				World->GetTimerManager().SetTimer(HiddenAboveTimer, this, &AMazeCharacter::UpdateHiddenAbove, 0.2f, true);
			}
			UpdateHiddenAbove();
		}
		else
		{
			World->GetTimerManager().ClearTimer(HiddenAboveTimer);
			ShowHiddenAbove();
		}

		// See-through walls: told every frame where the camera and the player are, in the views from outside.
		const bool bSeeThrough = !bFirstPerson && bSeeThroughWalls && ViewCollection;
		SetActorTickEnabled(bSeeThrough);
		UpdateSeeThrough(bSeeThrough && IsSeenThroughMe());
	}

	AppliedView = Now;
	const bool bAnnounce = bChanged && bViewApplied;
	bViewApplied = true;
	if (bAnnounce)
	{
		OnViewChanged.Broadcast(this, Now);
	}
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
