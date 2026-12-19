/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RoomTeleporter.generated.h"

class ARoomLevelActor;
class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInterface;

/**
 * A pad that takes the player to another level when they walk onto it.
 * A Room Level makes one for every T1, T2, ... in its floor plan: T2 goes to level 2.
 * Make a Blueprint child to change how it looks, and choose it as the Teleporter Class on the Room Level.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API ARoomTeleporter : public AActor
{
	GENERATED_BODY()

public:
	ARoomTeleporter();

	/** Which level this goes to: 2 for T2. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleporter", meta = (ClampMin = "1"))
	int32 Number = 1;

	/** The Room Level this belongs to. Empty in a baked level, where the teleporter opens a map by itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleporter")
	TObjectPtr<ARoomLevelActor> Rooms;

	/**
	 * Only used when there is no Room Level: the map to open is this followed by the number.
	 * Empty means the name of the current map with the number on its end taken off.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleporter")
	FString LevelPrefix;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleporter")
	FLinearColor Color = FLinearColor(0.05f, 0.6f, 1.f);

	/** Send the player to this teleporter's level. Happens by itself when a player walks onto the pad. */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Teleporter")
	void UseTeleporter(APawn* Player);

	/** Apply Color. */
	UFUNCTION(BlueprintCallable, Category = "Teleporter")
	void UpdateTeleporter();

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/**
	 * A movable point to hang your meshes, lights and effects on. The actor's own origin is where the level puts it
	 * (the middle of the tile, at floor level) and cannot be moved inside the Blueprint, but this can: select Visuals
	 * in a Blueprint child, add your mesh under it, then move, turn or scale Visuals to place everything at once,
	 * for example to lift a coin off the floor and stand it on its edge.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter|Components")
	TObjectPtr<USceneComponent> Visuals;

	/** Walking into this uses the teleporter. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter|Components")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter|Components")
	TObjectPtr<UStaticMeshComponent> Pad;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PadMaterial;
};
