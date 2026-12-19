/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Level/LevelMarker.h"
#include "LevelSetup.generated.h"

class ACharacter;
class APlayerController;
class ARoomTeleporter;
class AMazePickup;
class AMazeEnemy;

/**
 * Runs the Level Markers in a level you built yourself, the way a Room Level runs the letters in a floor plan.
 * Put one in the level and fill in Pickup Classes and Enemy Classes. When the game starts it puts the player on the
 * S marker, makes a pickup on each P marker, an enemy on each E marker and a teleporter on each T marker.
 * If the level has markers but no Level Setup, one with these default settings is made when the game starts.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API ALevelSetup : public AActor
{
	GENERATED_BODY()

public:
	ALevelSetup();

	/** What to make at P1, P2, P3 ... markers. The first entry is P1. Only Maze Pickup and classes based on it are listed, which includes Maze Key. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level")
	TArray<TSubclassOf<AMazePickup>> PickupClasses;

	/** What to make at E1, E2, E3 ... markers. The first entry is E1. Enemies are made 100 units above their marker. Only Maze Enemy and classes based on it are listed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level")
	TArray<TSubclassOf<AMazeEnemy>> EnemyClasses;

	/**
	 * The start of the name of the map a T marker opens, before its number.
	 * Empty means the name of this map with the number on its end taken off: in Level_1, T2 opens Level_2.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level")
	FString TeleportLevelPrefix;

	/** What is put on each T marker. Make a Blueprint child of Room Teleporter to change its look. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level", AdvancedDisplay)
	TSubclassOf<ARoomTeleporter> TeleporterClass;

	/** Put the player on the S marker when the game starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level|Player")
	bool bMovePlayerToStart = true;

	/**
	 * Give the player a walking character if they are not one already (the default player in an empty project flies).
	 * A player that is already a Character is kept and just moved to the start.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level|Player")
	bool bUseMazeCharacter = true;

	/** The character the player is given. Change it to use your own character Blueprint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level|Player", meta = (EditCondition = "bUseMazeCharacter"))
	TSubclassOf<ACharacter> PlayerCharacterClass;

	// ------------------------------------------------------------- Nodes

	/** Every Level Marker of one kind in the level. */
	UFUNCTION(BlueprintPure, Category = "Level")
	TArray<ALevelMarker*> GetMarkers(ELevelMarkerKind Kind) const;

	/** Remove the pickups, enemies and teleporters made from markers and make them again. Happens by itself when the game starts. */
	UFUNCTION(BlueprintCallable, Category = "Level")
	void SpawnPickupsAndEnemies();

	/** The pickups, enemies and teleporters made from markers that still exist. */
	UFUNCTION(BlueprintPure, Category = "Level")
	TArray<AActor*> GetSpawnedPickupsAndEnemies() const;

	/** Is there an S marker in the level? */
	UFUNCTION(BlueprintPure, Category = "Level|Player")
	bool HasStart() const;

	/** Where the player starts: just above the S marker, facing the way it faces. */
	UFUNCTION(BlueprintPure, Category = "Level|Player")
	FTransform GetPlayerStartTransform() const;

	/** Move every player to the S marker. */
	UFUNCTION(BlueprintCallable, Category = "Level|Player")
	void MovePlayersToStart();

	/** Swap a player's pawn for a walking character on the S marker. Returns nothing if they already are a Character. */
	UFUNCTION(BlueprintCallable, Category = "Level|Player")
	ACharacter* GivePlayerMazeCharacter(APlayerController* Player);

	/** The name of the map a T marker with this number opens, such as Level_2. */
	UFUNCTION(BlueprintPure, Category = "Level")
	FString GetTeleportLevelName(int32 Number) const;

	/** Open the map for this number, the way a T marker does. @return false if there is no map with that name. */
	UFUNCTION(BlueprintCallable, Category = "Level")
	bool TeleportToLevel(int32 Number);

	/** The Level Setup in a level. With bCreate, one with default settings is made if there is none. */
	static ALevelSetup* Find(UWorld* World, bool bCreate = false);

	/** Called by a goal marker when a player reaches it. */
	void NotifyGoalReached(ALevelMarker* Marker, APawn* Player);

	/** Fires for each pickup made from a P marker. Number is 1 for P1, 2 for P2 and so on. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Level", meta = (DisplayName = "Pickup Spawned"))
	void ReceivePickupSpawned(AActor* Pickup, int32 Number, ALevelMarker* Marker);

	/** Fires for each enemy made from an E marker. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Level", meta = (DisplayName = "Enemy Spawned"))
	void ReceiveEnemySpawned(AActor* Enemy, int32 Number, ALevelMarker* Marker);

	/** Fires when a player walks onto an X marker. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Level", meta = (DisplayName = "Goal Reached"))
	void ReceiveGoalReached(ALevelMarker* Marker, APawn* Player);

	/** Fires when a player walks onto any X marker in the level. */
	UPROPERTY(BlueprintAssignable, Category = "Level")
	FLevelGoalReached OnGoalReached;

protected:
	virtual void BeginPlay() override;

private:
	void PlacePlayers();

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> Spawned;

	FTimerHandle PlayerTimer;
	int32 PlayerAttemptsLeft = 0;
	/** Players already put on the start, so they are not pulled back to it later. */
	TSet<TWeakObjectPtr<APlayerController>> PlacedPlayers;
};
