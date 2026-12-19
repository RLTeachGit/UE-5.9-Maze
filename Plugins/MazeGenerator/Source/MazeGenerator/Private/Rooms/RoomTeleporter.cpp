/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Rooms/RoomTeleporter.h"
#include "Rooms/RoomLevelActor.h"
#include "Level/LevelSetup.h"
#include "Maze/MazeTypes.h"
#include "Maze/MazeMarker.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"

ARoomTeleporter::ARoomTeleporter()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// The root is the actor's origin and cannot be moved in a Blueprint child. This can.
	Visuals = CreateDefaultSubobject<USceneComponent>(TEXT("Visuals"));
	Visuals->SetupAttachment(SceneRoot);

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(SceneRoot);
	Trigger->SetBoxExtent(FVector(30.0, 30.0, 100.0));
	Trigger->SetRelativeLocation(FVector(0.0, 0.0, 100.0));
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Trigger->SetCanEverAffectNavigation(false);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ARoomTeleporter::HandleOverlap);

	Pad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pad"));
	Pad->SetupAttachment(SceneRoot);
	AMazeMarker::SetupMarkerComponent(Pad);
	PadMaterial = AMazeMarker::FindDefaultMarkerMaterial();
}

void ARoomTeleporter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateTeleporter();
}

void ARoomTeleporter::UpdateTeleporter()
{
	AMazeMarker::StyleMarker(Pad, nullptr, PadMaterial, FVector::ZeroVector, Color, 40.f, 0.f, true);
}

void ARoomTeleporter::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (Pawn && Pawn->IsPlayerControlled())
	{
		UseTeleporter(Pawn);
	}
}

void ARoomTeleporter::UseTeleporter_Implementation(APawn* Player)
{
	if (Rooms)
	{
		Rooms->TeleportToLevel(Number);
		return;
	}
	// A level built by hand: the Level Setup knows the name, unless this pad was given its own.
	if (LevelPrefix.IsEmpty())
	{
		if (ALevelSetup* Setup = ALevelSetup::Find(GetWorld()))
		{
			Setup->TeleportToLevel(Number);
			return;
		}
	}
	const FString Prefix = LevelPrefix.IsEmpty() ? ARoomLevelActor::RemoveNumberFromEnd(ARoomLevelActor::GetCurrentMapName(this)) : LevelPrefix;
	const FString Name = FString::Printf(TEXT("%s%d"), *Prefix, Number);
	if (!ARoomLevelActor::OpenMapNamed(this, Name))
	{
		UE_LOG(LogMaze, Warning, TEXT("%s: teleporter T%d has nowhere to go. There is no map called %s."), *GetName(), Number, *Name);
	}
}
