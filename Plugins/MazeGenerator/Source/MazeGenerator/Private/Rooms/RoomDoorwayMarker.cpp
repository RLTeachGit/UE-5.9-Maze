/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Rooms/RoomDoorwayMarker.h"
#include "Components/BoxComponent.h"

ARoomDoorwayMarker::ARoomDoorwayMarker()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Opening = CreateDefaultSubobject<UBoxComponent>(TEXT("Opening"));
	Opening->SetupAttachment(SceneRoot);
	Opening->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Opening->SetGenerateOverlapEvents(false);
	Opening->ShapeColor = FColor(255, 170, 0);

	Tags.Add(TEXT("Doorway"));
	UpdateDoorway();
}

void ARoomDoorwayMarker::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateDoorway();
}

void ARoomDoorwayMarker::UpdateDoorway()
{
	if (Opening)
	{
		Opening->SetBoxExtent(FVector(Depth, Width, Height) * 0.5f);
		Opening->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f));
	}
}
