/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerPlayback.h"
#include "PlayerTracker.h"
#include "PlayerTrackerWidget.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerPlayback)

namespace
{
	/** The engine's basic shapes are 100 units across. */
	const float ShapeSize = 100.f;

	/** The trail gets a new piece each time the ghost has moved this far. */
	const float TrailStep = 15.f;

	void MakeDecorative(UPrimitiveComponent* Component)
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(false);
	}
}

APlayerTrackerPlayback::APlayerTrackerPlayback()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	ShapeMaterial = Material.Succeeded() ? Material.Object : nullptr;
	SphereMesh = Sphere.Succeeded() ? Sphere.Object : nullptr;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Ghost = CreateDefaultSubobject<USceneComponent>(TEXT("Ghost"));
	Ghost->SetupAttachment(SceneRoot);

	// About the size of a person, centred on the recorded position.
	GhostBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GhostBody"));
	GhostBody->SetupAttachment(Ghost);
	GhostBody->SetRelativeScale3D(FVector(0.6, 0.6, 1.7));
	MakeDecorative(GhostBody);
	if (Cylinder.Succeeded())
	{
		GhostBody->SetStaticMesh(Cylinder.Object);
	}

	// A cone lying on its side, pointing forwards.
	GhostNose = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GhostNose"));
	GhostNose->SetupAttachment(Ghost);
	GhostNose->SetRelativeLocation(FVector(45.0, 0.0, 50.0));
	GhostNose->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
	GhostNose->SetRelativeScale3D(FVector(0.35, 0.35, 0.5));
	MakeDecorative(GhostNose);
	if (Cone.Succeeded())
	{
		GhostNose->SetStaticMesh(Cone.Object);
	}

	// Trail pieces are placed in world space, so the trail does not move with the actor.
	Trail = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Trail"));
	Trail->SetupAttachment(SceneRoot);
	Trail->SetUsingAbsoluteLocation(true);
	Trail->SetUsingAbsoluteRotation(true);
	Trail->SetUsingAbsoluteScale(true);
	MakeDecorative(Trail);
	if (Cube.Succeeded())
	{
		Trail->SetStaticMesh(Cube.Object);
	}

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SceneRoot);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
}

void APlayerTrackerPlayback::Tint(UStaticMeshComponent* Component, const FLinearColor& Color) const
{
	if (Component && ShapeMaterial)
	{
		UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(ShapeMaterial, Component);
		Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
		Component->SetMaterial(0, Dynamic);
	}
}

void APlayerTrackerPlayback::Play()
{
	const UWorld* World = GetWorld();
	const FPlayerTrackRecording Here = Recording.ForMap(UPlayerTracker::GetMapName(World));
	Path = Here.Samples;
	Events.Reset();
	for (const FPlayerTrackEvent& Event : Here.Events)
	{
		if (bShowAutomaticEvents || !Event.bAutomatic)
		{
			Events.Add(Event);
		}
	}

	if (Path.IsEmpty() && Events.IsEmpty())
	{
		UE_LOG(LogPlayerTracker, Warning, TEXT("Play Back: nothing was recorded in this level. Call Start Tracking first."));
	}

	StartTime = Path.IsEmpty() ? (Events.IsEmpty() ? 0.f : Events[0].Time) : Path[0].Time;
	EndTime = Path.IsEmpty() ? StartTime : Path.Last().Time;
	if (!Events.IsEmpty())
	{
		StartTime = FMath::Min(StartTime, Events[0].Time);
		EndTime = FMath::Max(EndTime, Events.Last().Time);
	}

	Tint(GhostBody, GhostColor);
	Tint(GhostNose, GhostColor);
	Tint(Trail, TrailColor);
	Trail->SetVisibility(bShowTrail);
	BuildEventMarkers();

	bPlaying = true;
	bPaused = false;
	bFinished = false;
	FinishedFor = 0.f;
	Time = StartTime;
	EventsReached = 0;
	Trail->ClearInstances();
	TrailNext = 0;
	bHaveTrailPoint = false;

	Refresh(true);
	TakeView();

	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	if (bShowWindow && PlayerController && !Widget)
	{
		Widget = CreateWidget<UPlayerTrackerWidget>(PlayerController, WidgetClass ? WidgetClass.Get() : UPlayerTrackerWidget::StaticClass());
		if (Widget)
		{
			Widget->Playback = this;
			Widget->AddToViewport(50);
		}
	}
}

void APlayerTrackerPlayback::BuildEventMarkers()
{
	for (UStaticMeshComponent* Marker : EventMarkers)
	{
		if (Marker)
		{
			Marker->DestroyComponent();
		}
	}
	for (UTextRenderComponent* Label : EventLabels)
	{
		if (Label)
		{
			Label->DestroyComponent();
		}
	}
	EventMarkers.Reset();
	EventLabels.Reset();
	if (!bShowEventMarkers)
	{
		return;
	}

	for (const FPlayerTrackEvent& Event : Events)
	{
		UStaticMeshComponent* Marker = NewObject<UStaticMeshComponent>(this);
		Marker->SetStaticMesh(SphereMesh);
		MakeDecorative(Marker);
		Marker->SetupAttachment(SceneRoot);
		Marker->RegisterComponent();
		Marker->SetWorldLocation(Event.Location);
		Marker->SetWorldScale3D(FVector(0.3));
		Tint(Marker, EventColor);
		Marker->SetVisibility(false);
		EventMarkers.Add(Marker);

		UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
		Label->SetupAttachment(SceneRoot);
		Label->RegisterComponent();
		Label->SetWorldLocation(Event.Location + FVector(0.0, 0.0, 40.0));
		Label->SetText(FText::FromString(Event.Name));
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextBottom);
		Label->SetWorldSize(26.f);
		Label->SetTextRenderColor(EventColor.ToFColor(true));
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->SetVisibility(false);
		EventLabels.Add(Label);
	}
}

void APlayerTrackerPlayback::Refresh(bool bAnnounceEvents)
{
	FVector Location;
	FRotator Rotation;
	const bool bHavePath = FPlayerTrackRecording::GetTransformAtTime(Path, Time, MaxGap, Location, Rotation);
	Ghost->SetVisibility(bHavePath, true);
	if (bHavePath)
	{
		// The ghost stays upright: only the way the player faced matters.
		Ghost->SetWorldLocationAndRotation(Location, FRotator(0.0, Rotation.Yaw, 0.0));
	}

	int32 Reached = 0;
	while (Reached < Events.Num() && Events[Reached].Time <= Time + UE_KINDA_SMALL_NUMBER)
	{
		++Reached;
	}
	for (int32 Index = 0; Index < EventMarkers.Num(); ++Index)
	{
		EventMarkers[Index]->SetVisibility(Index < Reached);
		EventLabels[Index]->SetVisibility(Index < Reached);
	}
	if (bAnnounceEvents)
	{
		for (int32 Index = EventsReached; Index < Reached; ++Index)
		{
			OnPlaybackEvent.Broadcast(Events[Index]);
		}
	}
	EventsReached = Reached;

	UpdateTrail();
	UpdateCamera();
}

void APlayerTrackerPlayback::UpdateTrail()
{
	if (!bShowTrail)
	{
		return;
	}
	if (bHaveTrailPoint && TrailPointTime > Time)
	{
		// Playback went backwards: start the trail again.
		Trail->ClearInstances();
		TrailNext = 0;
		bHaveTrailPoint = false;
	}
	const FVector Lift(0.0, 0.0, TrailHeightOffset);
	for (; TrailNext < Path.Num() && Path[TrailNext].Time <= Time; ++TrailNext)
	{
		const FPlayerTrackSample& Sample = Path[TrailNext];
		const FVector Point = Sample.Location + Lift;
		const bool bGap = TrailNext > 0 && Sample.Time - Path[TrailNext - 1].Time > MaxGap;
		if (!bHaveTrailPoint || bGap)
		{
			bHaveTrailPoint = true;
			TrailPoint = Point;
			TrailPointTime = Sample.Time;
			continue;
		}
		const double Length = FVector::Dist(TrailPoint, Point);
		if (Length >= TrailStep)
		{
			const double Thick = TrailThickness / ShapeSize;
			const FTransform Piece((Point - TrailPoint).Rotation(), (TrailPoint + Point) * 0.5,
				FVector((Length + TrailThickness) / ShapeSize, Thick, Thick));
			Trail->AddInstance(Piece, true);
			TrailPoint = Point;
			TrailPointTime = Sample.Time;
		}
	}
}

void APlayerTrackerPlayback::UpdateCamera()
{
	const FVector Target = Ghost->GetComponentLocation();
	if (View == EPlayerTrackerView::TopDown)
	{
		Camera->SetWorldLocationAndRotation(Target + FVector(0.0, 0.0, CameraDistance * 1.4), FRotator(-90.0, 0.0, 0.0));
	}
	else
	{
		// Above and behind, looking down at 45 degrees.
		const double Offset = CameraDistance * 0.7071;
		Camera->SetWorldLocationAndRotation(Target + FVector(-Offset, 0.0, Offset), FRotator(-45.0, 0.0, 0.0));
	}

	// Event names turn to face whoever is watching.
	const UWorld* World = GetWorld();
	const APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		const FVector Eye = bTookView ? Camera->GetComponentLocation() : PlayerController->PlayerCameraManager->GetCameraLocation();
		const FRotator Facing = bTookView ? (-Camera->GetForwardVector()).Rotation() : FRotator::ZeroRotator;
		for (UTextRenderComponent* Label : EventLabels)
		{
			if (Label && Label->IsVisible())
			{
				// From a fixed camera every name faces the same way, so they stay level and easy to read.
				Label->SetWorldRotation(bTookView ? Facing : (Eye - Label->GetComponentLocation()).Rotation());
				// Bigger from further away, so a name is always readable.
				Label->SetWorldSize(FMath::Max(FVector::Dist(Eye, Label->GetComponentLocation()) * 0.035, 20.0));
			}
		}
	}
}

void APlayerTrackerPlayback::TakeView()
{
	const UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	if (View == EPlayerTrackerView::PlayerView || !PlayerController || bTookView)
	{
		return;
	}
	PreviousViewTarget = PlayerController->GetViewTarget();
	PlayerController->SetViewTargetWithBlend(this, 0.4f);
	PlayerController->SetIgnoreMoveInput(true);
	PlayerController->SetIgnoreLookInput(true);
	bTookView = true;
	HideTagged();
}

void APlayerTrackerPlayback::HideTagged()
{
	UWorld* World = GetWorld();
	if (!World || HideTag.IsNone())
	{
		return;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor == this)
		{
			continue;
		}
		if (Actor->ActorHasTag(HideTag))
		{
			if (!Actor->IsHidden())
			{
				Actor->SetActorHiddenInGame(true);
				HiddenActors.Add(Actor);
			}
			continue;
		}
		for (UActorComponent* Component : Actor->GetComponents())
		{
			USceneComponent* Scene = Cast<USceneComponent>(Component);
			if (Scene && Scene->ComponentHasTag(HideTag) && Scene->IsVisible())
			{
				Scene->SetVisibility(false);
				HiddenComponents.Add(Scene);
			}
		}
	}
}

void APlayerTrackerPlayback::ShowHidden()
{
	for (const TWeakObjectPtr<AActor>& Actor : HiddenActors)
	{
		if (Actor.IsValid())
		{
			Actor->SetActorHiddenInGame(false);
		}
	}
	for (const TWeakObjectPtr<USceneComponent>& Component : HiddenComponents)
	{
		if (Component.IsValid())
		{
			Component->SetVisibility(true);
		}
	}
	HiddenActors.Reset();
	HiddenComponents.Reset();
}

void APlayerTrackerPlayback::RestoreView()
{
	if (!bTookView)
	{
		return;
	}
	bTookView = false;
	ShowHidden();
	const UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	if (PlayerController)
	{
		PlayerController->SetIgnoreMoveInput(false);
		PlayerController->SetIgnoreLookInput(false);
		AActor* Back = PreviousViewTarget.IsValid() ? PreviousViewTarget.Get() : PlayerController->GetPawn();
		if (Back && Back != this)
		{
			PlayerController->SetViewTargetWithBlend(Back, 0.4f);
		}
	}
}

void APlayerTrackerPlayback::SetPlaybackTime(float NewTime)
{
	Time = FMath::Clamp(NewTime, StartTime, EndTime);
	bFinished = false;
	FinishedFor = 0.f;
	Refresh(false);
}

void APlayerTrackerPlayback::AdvancePlayback(float DeltaSeconds)
{
	if (!bPlaying)
	{
		return;
	}
	if (bFinished)
	{
		FinishedFor += DeltaSeconds;
		UpdateCamera();
		if (bCloseWhenFinished && FinishedFor >= CloseDelay)
		{
			StopPlayback();
		}
		return;
	}
	if (bPaused)
	{
		UpdateCamera();
		return;
	}

	Time += DeltaSeconds * PlaybackSpeed;
	if (Time < EndTime)
	{
		Refresh(true);
		return;
	}

	Time = EndTime;
	Refresh(true);
	if (bLoop && EndTime > StartTime)
	{
		Time = StartTime;
		EventsReached = 0;
		Refresh(true);
		return;
	}
	bFinished = true;
	FinishedFor = 0.f;
	OnPlaybackFinished.Broadcast();
}

void APlayerTrackerPlayback::StopPlayback()
{
	bPlaying = false;
	RestoreView();
	Destroy();
}

TArray<FPlayerTrackEvent> APlayerTrackerPlayback::GetEventsReached() const
{
	TArray<FPlayerTrackEvent> Result;
	Result.Append(Events.GetData(), FMath::Min(EventsReached, Events.Num()));
	return Result;
}

FVector APlayerTrackerPlayback::GetGhostLocation() const
{
	return Ghost->GetComponentLocation();
}

void APlayerTrackerPlayback::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AdvancePlayback(DeltaSeconds);
}

void APlayerTrackerPlayback::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreView();
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
