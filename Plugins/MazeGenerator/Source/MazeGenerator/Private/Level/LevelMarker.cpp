/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Level/LevelMarker.h"
#include "Level/LevelSetup.h"
#include "Maze/MazeMarker.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/ArrowComponent.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#endif

ALevelMarker::ALevelMarker()
{
	// Ticks in the editor only, to turn the label towards the camera.
	PrimaryActorTick.bCanEverTick = WITH_EDITOR != 0;
	PrimaryActorTick.bStartWithTickEnabled = WITH_EDITOR != 0;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Pad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pad"));
	Pad->SetupAttachment(SceneRoot);
	AMazeMarker::SetupMarkerComponent(Pad);

	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(SceneRoot);
	AMazeMarker::SetupMarkerComponent(Beacon);

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(SceneRoot);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextCenter);
	Label->SetWorldSize(60.f);
	Label->SetHiddenInGame(true);
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	Arrow->SetupAttachment(SceneRoot);
	Arrow->SetRelativeLocation(FVector(0.0, 0.0, 20.0));
	Arrow->ArrowSize = 0.8f;
	Arrow->SetHiddenInGame(true);

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(SceneRoot);
	Trigger->SetBoxExtent(FVector(40.0, 40.0, 100.0));
	Trigger->SetRelativeLocation(FVector(0.0, 0.0, 100.0));
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Trigger->SetCanEverAffectNavigation(false);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ALevelMarker::HandleOverlap);

	MarkerMaterial = AMazeMarker::FindDefaultMarkerMaterial();
}

FLinearColor ALevelMarker::GetKindColor(ELevelMarkerKind MarkerKind)
{
	switch (MarkerKind)
	{
	case ELevelMarkerKind::Start:      return FLinearColor(0.1f, 0.9f, 0.2f);
	case ELevelMarkerKind::End:        return FLinearColor(0.9f, 0.1f, 0.1f);
	case ELevelMarkerKind::Pickup:     return FLinearColor(1.f, 0.8f, 0.05f);
	case ELevelMarkerKind::Enemy:      return FLinearColor(0.9f, 0.35f, 0.05f);
	default:                           return FLinearColor(0.05f, 0.6f, 1.f);
	}
}

FString ALevelMarker::GetSymbol() const
{
	switch (Kind)
	{
	case ELevelMarkerKind::Start:  return TEXT("S");
	case ELevelMarkerKind::End:    return TEXT("X");
	case ELevelMarkerKind::Pickup: return FString::Printf(TEXT("P%d"), Number);
	case ELevelMarkerKind::Enemy:  return FString::Printf(TEXT("E%d"), Number);
	default:                       return FString::Printf(TEXT("T%d"), Number);
	}
}

FTransform ALevelMarker::GetSpawnTransform() const
{
	// Players and enemies start 100 units up so a standard character capsule (88 half-height) is clear of the floor.
	const bool bRaised = Kind == ELevelMarkerKind::Start || Kind == ELevelMarkerKind::Enemy;
	return FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation() + FVector(0.0, 0.0, bRaised ? 100.0 : 0.0));
}

ALevelMarker* ALevelMarker::FindFirst(const UWorld* World, ELevelMarkerKind MarkerKind)
{
	if (World)
	{
		for (TActorIterator<ALevelMarker> It(World); It; ++It)
		{
			if (It->Kind == MarkerKind)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void ALevelMarker::UpdateMarker()
{
	const bool bStartOrGoal = Kind == ELevelMarkerKind::Start || Kind == ELevelMarkerKind::End;
	const bool bInGame = bStartOrGoal && bShowStartAndGoalInGame;
	const float Tall = bStartOrGoal ? BeaconHeight : (Kind == ELevelMarkerKind::Enemy ? 180.f : 0.f);
	AMazeMarker::StyleMarker(Pad, Tall > 0.f ? Beacon.Get() : nullptr, MarkerMaterial, FVector::ZeroVector, GetKindColor(Kind),
		Kind == ELevelMarkerKind::Pickup ? 30.f : 40.f, Tall, true);
	Pad->SetHiddenInGame(!bInGame);
	Beacon->SetVisibility(Tall > 0.f);
	Beacon->SetHiddenInGame(!bInGame);

	Label->SetText(FText::FromString(GetSymbol()));
	Label->SetTextRenderColor(GetKindColor(Kind).ToFColor(true));
	Label->SetRelativeLocation(FVector(0.0, 0.0, FMath::Max(Tall, 0.f) + 60.0));

	// Facing only matters for the things that have a front.
	Arrow->SetVisibility(Kind == ELevelMarkerKind::Start || Kind == ELevelMarkerKind::Enemy);
	Arrow->SetArrowColor(GetKindColor(Kind));

	// Only the goal needs to notice the player, so only the goal shows its box.
	Trigger->SetVisibility(Kind == ELevelMarkerKind::End);
	Trigger->SetCollisionEnabled(Kind == ELevelMarkerKind::End ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ALevelMarker::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateMarker();
}

#if WITH_EDITOR
void ALevelMarker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	if (Label && World && World->WorldType == EWorldType::Editor && GCurrentLevelEditingViewportClient)
	{
		const FVector ToCamera = GCurrentLevelEditingViewportClient->GetViewLocation() - Label->GetComponentLocation();
		if (!ToCamera.IsNearlyZero())
		{
			Label->SetWorldRotation(ToCamera.Rotation());
		}
	}
}
#endif

void ALevelMarker::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(false);   // The label is not shown in the game.
	UpdateMarker();
	// Markers need a Level Setup to act on them. If the level has none, one with default settings is made.
	ALevelSetup::Find(GetWorld(), true);
}

void ALevelMarker::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (Kind == ELevelMarkerKind::End && Pawn && Pawn->IsPlayerControlled())
	{
		OnGoalReached.Broadcast(this, Pawn);
		if (ALevelSetup* Setup = ALevelSetup::Find(GetWorld()))
		{
			Setup->NotifyGoalReached(this, Pawn);
		}
	}
}
