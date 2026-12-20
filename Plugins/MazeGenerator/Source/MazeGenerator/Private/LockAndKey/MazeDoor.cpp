/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazeDoor.h"
#include "LockAndKey/MazeDoorMoverComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** The engine cube is this big, so a box of a given size is the cube scaled by size / 100. */
	const double CubeSize = 100.0;

	/** A box from its lowest corner to its highest, as a cube instance. */
	FTransform Box(const FVector& Min, const FVector& Max)
	{
		return FTransform(FQuat::Identity, (Min + Max) * 0.5, (Max - Min) / CubeSize);
	}

	void Paint(UObject* Owner, UMeshComponent* Component, UMaterialInterface* Material, const FLinearColor& Color)
	{
		if (!Component || !Material)
		{
			return;
		}
		UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
		if (!Dynamic || Dynamic->Parent != Material)
		{
			Dynamic = UMaterialInstanceDynamic::Create(Material, Owner);
			Component->SetMaterial(0, Dynamic);
		}
		Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

AMazeDoor::AMazeDoor()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Succeeded() ? Cube.Object : nullptr;
	PaintMaterial = ShapeMaterial.Succeeded() ? ShapeMaterial.Object : nullptr;

	const auto MakeParts = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UInstancedStaticMeshComponent* Parts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Parts->SetupAttachment(Parent);
		Parts->SetStaticMesh(CubeMesh);
		Parts->SetMobility(EComponentMobility::Movable);
		Parts->SetCollisionProfileName(TEXT("BlockAll"));
		Parts->SetCanEverAffectNavigation(false);
		return Parts;
	};

	FrameParts = MakeParts(TEXT("FrameParts"), Visuals);
	HingeParts = MakeParts(TEXT("HingeParts"), Visuals);
	HingeParts->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Leaf = CreateDefaultSubobject<USceneComponent>(TEXT("Leaf"));
	Leaf->SetupAttachment(Visuals);
	LeafParts = MakeParts(TEXT("LeafParts"), Leaf);
	MetalParts = MakeParts(TEXT("MetalParts"), Leaf);
	MetalParts->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Glass = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glass"));
	Glass->SetupAttachment(Leaf);
	Glass->SetStaticMesh(CubeMesh);
	Glass->SetMobility(EComponentMobility::Movable);
	Glass->SetCollisionProfileName(TEXT("BlockAll"));
	Glass->SetCanEverAffectNavigation(false);
	Glass->SetCastShadow(false);

	Mover = CreateDefaultSubobject<UMazeDoorMoverComponent>(TEXT("Mover"));
	Mover->SetupAttachment(Leaf);
}

void AMazeDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildDoor();
}

void AMazeDoor::SetOpeningSize(FVector OpeningSize)
{
	if (OpeningSize.X > 0.0)
	{
		FrameDepth = OpeningSize.X;
	}
	if (OpeningSize.Y > 0.0)
	{
		DoorWidth = OpeningSize.Y;
	}
	if (OpeningSize.Z > 0.0)
	{
		DoorHeight = OpeningSize.Z;
	}
	RebuildDoor();
}

void AMazeDoor::RebuildDoor()
{
	if (!FrameParts || !HingeParts || !LeafParts || !MetalParts || !Glass || !Leaf)
	{
		return;
	}

	// The door's own space: X through the wall (forward is out of the room), Y across the doorway, Z up from the floor.
	const double Width = FMath::Max(DoorWidth, 20.f);
	const double Height = FMath::Max(DoorHeight, 20.f);
	const double Depth = FMath::Max(FrameDepth, 1.f);
	const double Bar = FMath::Clamp<double>(FrameWidth, 0.0, FMath::Min(Width, Height) * 0.25);
	const double Thick = FMath::Clamp<double>(LeafThickness, 1.0, 50.0);
	const double HalfThick = Thick * 0.5;

	// The door itself fills what the frame leaves, clear of the floor by a hair so it never scrapes.
	const double LeafLeft = -Width * 0.5 + Bar;
	const double LeafRight = Width * 0.5 - Bar;
	const double LeafBottom = 0.5;
	const double LeafTop = Height - Bar;
	// Left is the low Y side: that is the left as seen from inside the room, looking out.
	const double HingeY = bHingeOnLeft ? LeafLeft : LeafRight;
	const double HandleSign = bHingeOnLeft ? 1.0 : -1.0;   // The handle goes on the side away from the hinges.

	// ---- Frame: two posts and a bar across the top.
	TArray<FTransform> Frame;
	if (Bar > 0.0)
	{
		Frame.Add(Box(FVector(-Depth * 0.5, -Width * 0.5, 0.0), FVector(Depth * 0.5, LeafLeft, Height)));
		Frame.Add(Box(FVector(-Depth * 0.5, LeafRight, 0.0), FVector(Depth * 0.5, Width * 0.5, Height)));
		Frame.Add(Box(FVector(-Depth * 0.5, LeafLeft, LeafTop), FVector(Depth * 0.5, LeafRight, Height)));
	}

	// ---- Hinges: two close together near the top, one lower down and one near the bottom.
	TArray<FTransform> Hinges;
	const bool bHinged = Opening == EMazeDoorOpening::Swing || Opening == EMazeDoorOpening::Custom;
	for (const double Fraction : { 0.84, 0.72, 0.45, 0.10 })
	{
		if (!bHinged)
		{
			break;   // A sliding door has none.
		}
		const double Middle = LeafBottom + (LeafTop - LeafBottom) * Fraction;
		Hinges.Add(Box(FVector(-HalfThick - 1.5, HingeY - 1.5, Middle - 6.0), FVector(HalfThick + 1.5, HingeY + 1.5, Middle + 6.0)));
	}

	// ---- The door: one panel, or four round a window.
	TArray<FTransform> Panels;
	const double Stile = 6.0;   // The least door left beside and above a window.
	const double PaneWidth = FMath::Min<double>(WindowWidth, LeafRight - LeafLeft - 2.0 * Stile);
	const double PaneBottom = FMath::Clamp<double>(WindowBottom, LeafBottom + Stile, LeafTop - Stile - 5.0);
	const double PaneTop = FMath::Min<double>(PaneBottom + WindowHeight, LeafTop - Stile);
	const bool bHasWindow = bWindow && PaneWidth >= 5.0 && PaneTop - PaneBottom >= 5.0;
	const double PaneLeft = -PaneWidth * 0.5;
	const double PaneRight = PaneWidth * 0.5;
	if (bHasWindow)
	{
		Panels.Add(Box(FVector(-HalfThick, LeafLeft, LeafBottom), FVector(HalfThick, LeafRight, PaneBottom)));   // Below the window.
		Panels.Add(Box(FVector(-HalfThick, LeafLeft, PaneTop), FVector(HalfThick, LeafRight, LeafTop)));         // Above it.
		Panels.Add(Box(FVector(-HalfThick, LeafLeft, PaneBottom), FVector(HalfThick, PaneLeft, PaneTop)));       // Either side.
		Panels.Add(Box(FVector(-HalfThick, PaneRight, PaneBottom), FVector(HalfThick, LeafRight, PaneTop)));
		// A raised trim round the window, standing a little proud of the door on both faces.
		const double Trim = 2.5;
		const double Proud = HalfThick + 0.8;
		Panels.Add(Box(FVector(-Proud, PaneLeft - Trim, PaneBottom - Trim), FVector(Proud, PaneRight + Trim, PaneBottom)));
		Panels.Add(Box(FVector(-Proud, PaneLeft - Trim, PaneTop), FVector(Proud, PaneRight + Trim, PaneTop + Trim)));
		Panels.Add(Box(FVector(-Proud, PaneLeft - Trim, PaneBottom), FVector(Proud, PaneLeft, PaneTop)));
		Panels.Add(Box(FVector(-Proud, PaneRight, PaneBottom), FVector(Proud, PaneRight + Trim, PaneTop)));
	}
	else
	{
		Panels.Add(Box(FVector(-HalfThick, LeafLeft, LeafBottom), FVector(HalfThick, LeafRight, LeafTop)));
	}

	// ---- Metal: a plate along the bottom, and a handle on both faces.
	TArray<FTransform> Metal;
	Metal.Add(Box(FVector(-HalfThick - 0.4, LeafLeft, LeafBottom), FVector(HalfThick + 0.4, LeafRight, LeafBottom + 3.0)));
	const double HandleZ = FMath::Clamp<double>(HandleHeight, LeafBottom + 12.0, LeafTop - 12.0);
	const double HandleEdge = bHingeOnLeft ? LeafRight : LeafLeft;
	const double PlateY = HandleEdge - HandleSign * 9.0;   // The middle of the handle, in from the edge.
	if (bHinged)
	{
		// A lever handle: a back plate through the door, and a lever on each face pointing back towards the hinges.
		Metal.Add(Box(FVector(-HalfThick - 1.0, PlateY - 2.5, HandleZ - 9.0), FVector(HalfThick + 1.0, PlateY + 2.5, HandleZ + 9.0)));
		const double LeverEnd = PlateY - HandleSign * 14.0;
		for (const double Face : { -1.0, 1.0 })
		{
			const double Near = Face * (HalfThick + 1.0);
			const double Far = Face * (HalfThick + 4.0);
			Metal.Add(Box(FVector(FMath::Min(Near, Far), FMath::Min(PlateY, LeverEnd), HandleZ + 2.0), FVector(FMath::Max(Near, Far), FMath::Max(PlateY, LeverEnd), HandleZ + 4.5)));
		}
	}
	else
	{
		// A sliding door has a pull bar on each face, standing off the door on two short posts. It runs up and
		// down on a door that slides sideways and across on one that slides up: square to the way you pull.
		const bool bUpright = Opening == EMazeDoorOpening::SlideSideways;
		const double HalfLong = FMath::Min(15.0, (bUpright ? LeafTop - LeafBottom : LeafRight - LeafLeft) * 0.2);
		const double BarY = bUpright ? PlateY : 0.0;
		const double BarZ = bUpright ? HandleZ : FMath::Clamp<double>(HandleZ, LeafBottom + 6.0, FMath::Max(LeafBottom + 6.0, (bHasWindow ? PaneBottom : LeafTop) - 8.0));
		// Half the bar's size across the door (Y) and up it (Z).
		const FVector2D Half = bUpright ? FVector2D(1.0, HalfLong) : FVector2D(HalfLong, 1.0);
		const FVector2D Post = bUpright ? FVector2D(0.0, HalfLong - 2.5) : FVector2D(HalfLong - 2.5, 0.0);
		for (const double Face : { -1.0, 1.0 })
		{
			const double Near = Face * HalfThick;
			const double Mid = Face * (HalfThick + 2.5);
			const double Far = Face * (HalfThick + 4.5);
			Metal.Add(Box(FVector(FMath::Min(Mid, Far), BarY - Half.X, BarZ - Half.Y), FVector(FMath::Max(Mid, Far), BarY + Half.X, BarZ + Half.Y)));
			for (const double End : { -1.0, 1.0 })
			{
				const FVector2D At(BarY + Post.X * End, BarZ + Post.Y * End);
				Metal.Add(Box(FVector(FMath::Min(Near, Mid), At.X - 1.0, At.Y - 1.0), FVector(FMath::Max(Near, Mid), At.X + 1.0, At.Y + 1.0)));
			}
		}
	}

	const auto Fill = [](UInstancedStaticMeshComponent* Parts, const TArray<FTransform>& Transforms)
	{
		Parts->ClearInstances();
		if (Transforms.Num() > 0)
		{
			Parts->AddInstances(Transforms, false);
		}
	};
	Fill(FrameParts, Frame);
	Fill(HingeParts, Hinges);
	Fill(LeafParts, Panels);
	Fill(MetalParts, Metal);

	Paint(this, FrameParts, PaintMaterial, FrameColor);
	Paint(this, LeafParts, PaintMaterial, DoorColor);
	Paint(this, HingeParts, PaintMaterial, MetalColor);
	Paint(this, MetalParts, PaintMaterial, MetalColor);

	// ---- Glass: a thin pane in the hole. Drawn only if there is something to draw it with.
	if (bHasWindow)
	{
		Glass->SetRelativeTransform(Box(FVector(-0.5, PaneLeft, PaneBottom), FVector(0.5, PaneRight, PaneTop)));
		Glass->SetMaterial(0, GlassMaterial);
	}
	Glass->SetVisibility(bHasWindow && GlassMaterial != nullptr);
	Glass->SetCollisionEnabled(bHasWindow && bGlassBlocks ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);

	// ---- Opening: sliding by its own size, which is just enough to clear the doorway...
	if (Mover && (Opening == EMazeDoorOpening::SlideSideways || Opening == EMazeDoorOpening::SlideUp))
	{
		Mover->Mode = EMazeDoorMode::Slide;
		Mover->Distance = 0.f;
		Mover->Direction = Opening == EMazeDoorOpening::SlideUp ? EMazeDoorDirection::Up
			: bHingeOnLeft ? EMazeDoorDirection::Left : EMazeDoorDirection::Right;
	}
	// ---- ...or swinging round the hinge side, a quarter turn into the room or out of it.
	else if (Mover && Opening == EMazeDoorOpening::Swing)
	{
		Mover->Mode = EMazeDoorMode::Rotate;
		Mover->Axis = EMazeDoorAxis::Z;
		Mover->Hinge = bHingeOnLeft ? EMazeDoorSide::Left : EMazeDoorSide::Right;
		const float Turn = FMath::Abs(Mover->Angle) > 0.f ? FMath::Abs(Mover->Angle) : 90.f;
		// With the hinge on the left a plus angle swings into the room; on the right it is the other way round.
		Mover->Angle = (bHingeOnLeft == bOpensIntoRoom) ? Turn : -Turn;
	}
}
