/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MazeKeyRingComponent.generated.h"

class AMazeKey;
class UMazeKeyRingComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMazeKeysChanged, UMazeKeyRingComponent*, KeyRing);

/**
 * The keys an actor is carrying. A player is given one automatically the first time they pick up a key,
 * so there is nothing to set up. Use it to draw the keys on a HUD or to give and take keys from Blueprints.
 */
UCLASS(ClassGroup = "Maze", meta = (BlueprintSpawnableComponent))
class MAZEGENERATOR_API UMazeKeyRingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMazeKeyRingComponent();

	/** The Key Ring an actor is carrying. With Create If Missing, an actor without one is given one. */
	UFUNCTION(BlueprintCallable, Category = "Lock and Key", meta = (DefaultToSelf = "Actor"))
	static UMazeKeyRingComponent* GetKeyRing(AActor* Actor, bool bCreateIfMissing = false);

	/** Add a key. Key Actor is optional: it is the Maze Key that was picked up, if there was one. */
	UFUNCTION(BlueprintCallable, Category = "Lock and Key")
	void AddKey(FName KeyId, AMazeKey* KeyActor = nullptr);

	/** Take one key with this ID off the ring. Returns false if there was none. */
	UFUNCTION(BlueprintCallable, Category = "Lock and Key")
	bool RemoveKey(FName KeyId);

	UFUNCTION(BlueprintCallable, Category = "Lock and Key")
	void RemoveAllKeys();

	UFUNCTION(BlueprintPure, Category = "Lock and Key")
	bool HasKey(FName KeyId) const;

	/** The IDs of every key on the ring, in the order they were collected. */
	UFUNCTION(BlueprintPure, Category = "Lock and Key")
	TArray<FName> GetKeys() const;

	UFUNCTION(BlueprintPure, Category = "Lock and Key")
	int32 GetNumKeys() const { return KeyIds.Num(); }

	/** The Maze Key actor that was picked up for a key on the ring, if there was one. */
	UFUNCTION(BlueprintPure, Category = "Lock and Key")
	AMazeKey* GetKeyActor(FName KeyId) const;

	/** Fires whenever a key is added or removed. Handy for updating a HUD. */
	UPROPERTY(BlueprintAssignable, Category = "Lock and Key")
	FOnMazeKeysChanged OnKeysChanged;

private:
	// Two arrays kept in step: the ID of each key and the actor it came from (which may be empty).
	UPROPERTY()
	TArray<FName> KeyIds;

	UPROPERTY()
	TArray<TObjectPtr<AMazeKey>> KeyActors;
};
