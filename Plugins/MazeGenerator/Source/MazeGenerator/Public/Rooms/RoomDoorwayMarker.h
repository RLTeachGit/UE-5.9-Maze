/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RoomDoorwayMarker.generated.h"

class UBoxComponent;

/**
 * Marks a doorway in a baked room level: a gap in a wall where a door can be put.
 * It sits in the middle of the doorway at floor level, with its forward (X) direction pointing out of the room.
 * The box shows the size of the opening in the editor. It is invisible in game and never blocks the player.
 * Find them all with Get All Actors Of Class, or by the tag "Doorway".
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API ARoomDoorwayMarker : public AActor
{
	GENERATED_BODY()

public:
	ARoomDoorwayMarker();

	/** Width of the opening. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Doorway", meta = (ClampMin = "1.0"))
	float Width = 100.f;

	/** Height of the opening. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Doorway", meta = (ClampMin = "1.0"))
	float Height = 220.f;

	/** Thickness of the wall the doorway goes through. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Doorway", meta = (ClampMin = "1.0"))
	float Depth = 100.f;

	/** The room this doorway leads out of, or -1 if it joins two corridors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Doorway")
	int32 RoomId = -1;

	/** Resize the box to match the sizes above. */
	UFUNCTION(BlueprintCallable, Category = "Doorway")
	void UpdateDoorway();

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Doorway")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Doorway")
	TObjectPtr<UBoxComponent> Opening;
};
