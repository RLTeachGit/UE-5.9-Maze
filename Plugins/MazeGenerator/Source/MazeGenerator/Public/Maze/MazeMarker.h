/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MazeMarker.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;

/**
 * A coloured marker for a maze cell: a flat pad on the floor and a tall beacon that can be seen over the walls.
 * The Maze actor draws its own start and end markers; this actor is what a baked maze level uses,
 * and can also be placed by hand to mark any spot. It never blocks the player.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeMarker : public AActor
{
	GENERATED_BODY()

public:
	AMazeMarker();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Marker")
	FLinearColor Color = FLinearColor(0.1f, 0.9f, 0.2f);

	/** Radius of the pad on the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Marker", meta = (ClampMin = "1.0"))
	float PadRadius = 120.f;

	/** Height of the beacon. 0 gives a pad with no beacon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Marker", meta = (ClampMin = "0.0"))
	float BeaconHeight = 1000.f;

	/** The material the marker is drawn with. It needs a colour parameter called "Color". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Marker")
	TObjectPtr<UMaterialInterface> MarkerMaterial;

	/** Apply the colour and sizes above. Call this after changing them while the game is running. */
	UFUNCTION(BlueprintCallable, Category = "Maze Marker")
	void UpdateMarker();

	virtual void OnConstruction(const FTransform& Transform) override;

	// Shared with the Maze actor, which has marker components of its own.

	/** Constructor only: give a component the marker shape and make sure it never blocks or casts shadows. */
	static void SetupMarkerComponent(UStaticMeshComponent* Component);

	/** Constructor only: the default material. */
	static UMaterialInterface* FindDefaultMarkerMaterial();

	/** Place, size and colour a pad and beacon. LocalBase is the point on the floor, relative to the components' parent. */
	static void StyleMarker(UStaticMeshComponent* Pad, UStaticMeshComponent* Beacon, UMaterialInterface* Material,
		const FVector& LocalBase, const FLinearColor& Color, float PadRadius, float BeaconHeight, bool bVisible);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Marker")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Marker")
	TObjectPtr<UStaticMeshComponent> Pad;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Marker")
	TObjectPtr<UStaticMeshComponent> Beacon;
};
