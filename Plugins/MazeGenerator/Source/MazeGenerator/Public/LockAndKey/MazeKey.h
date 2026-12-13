/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "LockAndKey/MazePickup.h"
#include "LockAndKey/MazeLockTypes.h"
#include "MazeKey.generated.h"

class AMazeLock;
class AMazeKey;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMazeKeyUsed, AMazeKey*, Key, AMazeLock*, Lock, AActor*, ByWhom);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnMazeKeyRejected, AMazeKey*, Key, AMazeLock*, Lock, EMazeUnlockResult, Reason, AActor*, ByWhom);

/**
 * A key opens every Maze Lock that has the same Key ID.
 *
 *  - Carry mode: the player picks the key up and it joins their Key Ring. Walking into a lock uses it.
 *  - Trigger mode: the key stays put and acts as a switch or pressure plate. Touching it uses it at once.
 *
 * Make a Blueprint child (BP_KeyCard, BP_FloorButton...), give it a mesh, and use the
 * Picked Up, Used and Rejected events for sounds, effects and messages.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeKey : public AMazePickup
{
	GENERATED_BODY()

public:
	AMazeKey();

	/** Which locks this key opens: every lock with the same Key ID. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Key")
	FName KeyId = TEXT("Key");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Key")
	EMazeKeyMode Mode = EMazeKeyMode::Carry;

	/**
	 * Trigger mode: the locks this key is used on. Leave empty to use it on every lock in the level with a matching Key ID.
	 * Listing a lock with a different Key ID here is a deliberate "wrong key": the lock will reject it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Key", meta = (EditCondition = "Mode == EMazeKeyMode::Trigger"))
	TArray<TObjectPtr<AMazeLock>> TargetLocks;

	/** Trigger mode: stop working after the first time the key opens a lock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Key", meta = (EditCondition = "Mode == EMazeKeyMode::Trigger"))
	bool bTriggerOnce = true;

	/** Use this key on one lock. Fires Used or Rejected on the key, and the lock's own events. */
	UFUNCTION(BlueprintCallable, Category = "Key")
	EMazeUnlockResult UseOnLock(AMazeLock* Lock, AActor* ByWhom);

	/** Use this key the way a trigger does: on its Target Locks, or on every matching lock. Returns true if any lock opened. */
	UFUNCTION(BlueprintCallable, Category = "Key")
	bool UseKey(AActor* ByWhom);

	/** Fires when this key opens a lock. */
	UPROPERTY(BlueprintAssignable, Category = "Key")
	FOnMazeKeyUsed OnUsed;

	/** Fires when a lock refuses this key. Lock is empty if a trigger key found no lock to try. */
	UPROPERTY(BlueprintAssignable, Category = "Key")
	FOnMazeKeyRejected OnRejected;

	UFUNCTION(BlueprintImplementableEvent, Category = "Key", meta = (DisplayName = "Used"))
	void ReceiveUsed(AMazeLock* Lock, AActor* ByWhom);

	UFUNCTION(BlueprintImplementableEvent, Category = "Key", meta = (DisplayName = "Rejected"))
	void ReceiveRejected(AMazeLock* Lock, EMazeUnlockResult Reason, AActor* ByWhom);

	/** Called by a lock to report what happened to this key. */
	void NotifyUseResult(AMazeLock* Lock, EMazeUnlockResult Result, AActor* ByWhom);

protected:
	virtual void HandleTouched(AActor* ByWhom) override;
	virtual void HandlePickedUp(AActor* ByWhom) override;

private:
	bool bTriggerSpent = false;
};
