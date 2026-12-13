/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelMarker.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class UArrowComponent;
class UMaterialInterface;
class ALevelMarker;

/** What a Level Marker stands for. The letters are the same as in a spreadsheet floor plan. */
UENUM(BlueprintType)
enum class ELevelMarkerKind : uint8
{
	/** S: where the player starts. */
	Start,
	/** X: the goal. */
	End,
	/** P1, P2, ...: a pickup. */
	Pickup,
	/** E1, E2, ...: an enemy. */
	Enemy,
	/** T1, T2, ...: a teleporter to level 1, level 2, ... */
	Teleporter
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLevelGoalReached, ALevelMarker*, Marker, APawn*, Player);

/**
 * A marker to place by hand in a level you built yourself. It does the job a letter does in a spreadsheet
 * floor plan: S for the start, X for the goal, P1 for a pickup, E1 for an enemy, T2 for a teleporter to level 2.
 * Put it on the floor where the thing should be. A Level Setup actor in the same level says what P1, E1 and so on are.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API ALevelMarker : public AActor
{
	GENERATED_BODY()

public:
	ALevelMarker();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level Marker")
	ELevelMarkerKind Kind = ELevelMarkerKind::Pickup;

	/** Which pickup, enemy or level: 2 for P2, E2 or T2. Not used by the start or the goal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level Marker", meta = (ClampMin = "1"))
	int32 Number = 1;

	/**
	 * What to make here when the game starts, for this marker only.
	 * Leave empty to use the Pickup Classes or Enemy Classes list on the Level Setup actor.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level Marker")
	TSubclassOf<AActor> ActorClass;

	/** Show the start and goal markers while the game is running. Other markers are only ever seen in the editor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level Marker")
	bool bShowStartAndGoalInGame = true;

	/** Height of the beacon on the start and goal markers. 0 gives a pad with no beacon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level Marker", meta = (ClampMin = "0.0"))
	float BeaconHeight = 300.f;

	/** Fires on a goal marker when a player walks onto it. */
	UPROPERTY(BlueprintAssignable, Category = "Level Marker")
	FLevelGoalReached OnGoalReached;

	/** The letters for this marker, as they would be in a floor plan: S, X, P1, E2, T3. */
	UFUNCTION(BlueprintPure, Category = "Level Marker")
	FString GetSymbol() const;

	/** Where the thing this marker stands for goes: on the marker for most, a little above the floor for players and enemies. */
	UFUNCTION(BlueprintPure, Category = "Level Marker")
	FTransform GetSpawnTransform() const;

	/** Apply the settings above to how the marker looks. */
	UFUNCTION(BlueprintCallable, Category = "Level Marker")
	void UpdateMarker();

	/** The colour used for each kind of marker, the same as on a Room Level. */
	UFUNCTION(BlueprintPure, Category = "Level Marker")
	static FLinearColor GetKindColor(ELevelMarkerKind MarkerKind);

	/** The first marker of a kind in the level, or nothing. */
	static ALevelMarker* FindFirst(const UWorld* World, ELevelMarkerKind MarkerKind);

	virtual void OnConstruction(const FTransform& Transform) override;

#if WITH_EDITOR
	// In the editor the label turns to face the camera, so it can be read from any side.
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
	virtual void Tick(float DeltaSeconds) override;
#endif

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Level Marker|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Level Marker|Components")
	TObjectPtr<UStaticMeshComponent> Pad;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Level Marker|Components")
	TObjectPtr<UStaticMeshComponent> Beacon;

	/** The marker's letters, floating above it in the editor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Level Marker|Components")
	TObjectPtr<UTextRenderComponent> Label;

	/** Shows which way the player or enemy made here will face. Editor only. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Level Marker|Components")
	TObjectPtr<UArrowComponent> Arrow;

	/** Walking into this on a goal marker reaches the goal. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Level Marker|Components")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MarkerMaterial;
};
