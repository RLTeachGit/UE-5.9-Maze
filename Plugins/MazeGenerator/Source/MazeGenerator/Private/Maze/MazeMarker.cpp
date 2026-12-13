/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Maze/MazeMarker.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The engine cylinder is 100 units across and 100 units tall, centred on its origin.
	const float CylinderSize = 100.f;
	const float PadThickness = 4.f;
}

AMazeMarker::AMazeMarker()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Pad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pad"));
	Pad->SetupAttachment(SceneRoot);
	SetupMarkerComponent(Pad);

	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(SceneRoot);
	SetupMarkerComponent(Beacon);

	MarkerMaterial = FindDefaultMarkerMaterial();
}

void AMazeMarker::SetupMarkerComponent(UStaticMeshComponent* Component)
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Component)
	{
		return;
	}
	if (CylinderMesh.Succeeded())
	{
		Component->SetStaticMesh(CylinderMesh.Object);
	}
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
}

UMaterialInterface* AMazeMarker::FindDefaultMarkerMaterial()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	return Material.Succeeded() ? Material.Object : nullptr;
}

void AMazeMarker::StyleMarker(UStaticMeshComponent* Pad, UStaticMeshComponent* Beacon, UMaterialInterface* Material,
	const FVector& LocalBase, const FLinearColor& Color, float PadRadius, float BeaconHeight, bool bVisible)
{
	auto Apply = [&](UStaticMeshComponent* Component, const FVector& Size, bool bShow)
	{
		if (!Component)
		{
			return;
		}
		Component->SetVisibility(bShow);
		if (!bShow)
		{
			return;
		}
		Component->SetRelativeLocation(LocalBase + FVector(0.0, 0.0, Size.Z * 0.5));
		Component->SetRelativeScale3D(Size / CylinderSize);
		if (Material)
		{
			// Each marker gets its own copy of the material so it can have its own colour.
			UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
			if (!Dynamic || Dynamic->Parent != Material)
			{
				Dynamic = UMaterialInstanceDynamic::Create(Material, Component);
				Component->SetMaterial(0, Dynamic);
			}
			Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
		}
	};

	const float Radius = FMath::Max(PadRadius, 1.f);
	Apply(Pad, FVector(Radius * 2.f, Radius * 2.f, PadThickness), bVisible);
	// The beacon is a thin column standing on the middle of the pad.
	Apply(Beacon, FVector(Radius * 0.25f, Radius * 0.25f, BeaconHeight), bVisible && BeaconHeight > 0.f);
}

void AMazeMarker::UpdateMarker()
{
	StyleMarker(Pad, Beacon, MarkerMaterial, FVector::ZeroVector, Color, PadRadius, BeaconHeight, true);
}

void AMazeMarker::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateMarker();
}

void AMazeMarker::BeginPlay()
{
	Super::BeginPlay();
	UpdateMarker();
}
