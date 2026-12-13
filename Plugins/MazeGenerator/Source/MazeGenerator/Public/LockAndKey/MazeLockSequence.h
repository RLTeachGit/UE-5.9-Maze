/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "LockAndKey/MazeLock.h"
#include "MazeLockSequence.generated.h"

class AMazeLockSequence;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnMazeSequenceStepUnlocked, AMazeLockSequence*, Sequence, int32, StepIndex, AMazeLock*, Lock, AActor*, ByWhom);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMazeSequenceWrongOrder, AMazeLockSequence*, Sequence, AMazeLock*, Lock, AActor*, ByWhom);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMazeSequenceReset, AMazeLockSequence*, Sequence);

/**
 * A combination of locks. Add locks to the Locks list in the order they must be opened;
 * when the last one opens, the sequence itself unlocks and fires the normal Lock events.
 *
 * Because a sequence IS a lock, a Blueprint child can be the thing that finally opens (a vault door),
 * and one sequence can be a step in another.
 *
 * No key opens a sequence directly: it opens only when its locks do (or with Force Unlock).
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeLockSequence : public AMazeLock
{
	GENERATED_BODY()

public:
	AMazeLockSequence();

	/** The locks to open, first to last. Pick them from the level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock Sequence")
	TArray<TObjectPtr<AMazeLock>> Locks;

	/** The locks must be opened in list order. Turn off to allow any order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock Sequence")
	bool bMustBeInOrder = true;

	/** What happens when the right key is used on a lock before its turn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock Sequence", meta = (EditCondition = "bMustBeInOrder"))
	EMazeWrongOrderAction OnWrongOrderAction = EMazeWrongOrderAction::ResetAll;

	/** Lock every lock in the sequence again (and the sequence itself), handing back any keys they used up. */
	UFUNCTION(BlueprintCallable, Category = "Lock Sequence")
	void ResetSequence();

	/** How many locks are open so far. In an ordered sequence this is also the index of the next lock. */
	UFUNCTION(BlueprintPure, Category = "Lock Sequence")
	int32 GetProgress() const;

	UFUNCTION(BlueprintPure, Category = "Lock Sequence")
	int32 GetNumLocks() const;

	/** The lock that must be opened next. Empty when the sequence is complete. */
	UFUNCTION(BlueprintPure, Category = "Lock Sequence")
	AMazeLock* GetNextLock() const;

	/** May this lock be opened now? */
	UFUNCTION(BlueprintPure, Category = "Lock Sequence")
	bool IsLocksTurn(const AMazeLock* Lock) const;

	/** Tell each lock in the list that it belongs to this sequence. Runs automatically when the game begins; call it again after changing Locks. */
	UFUNCTION(BlueprintCallable, Category = "Lock Sequence")
	void LinkLocks();

	/** A sequence is opened by its locks, not by a key. */
	virtual bool AcceptsKey_Implementation(FName Key) const override { return false; }

	// -------------------------------------------------------------- Events

	/** One of the locks opened. Step Index counts from 0. */
	UPROPERTY(BlueprintAssignable, Category = "Lock Sequence")
	FOnMazeSequenceStepUnlocked OnStepUnlocked;

	/** The right key was used on a lock before its turn. */
	UPROPERTY(BlueprintAssignable, Category = "Lock Sequence")
	FOnMazeSequenceWrongOrder OnWrongOrder;

	UPROPERTY(BlueprintAssignable, Category = "Lock Sequence")
	FOnMazeSequenceReset OnSequenceReset;

	UFUNCTION(BlueprintImplementableEvent, Category = "Lock Sequence", meta = (DisplayName = "Step Unlocked"))
	void ReceiveStepUnlocked(int32 StepIndex, AMazeLock* Lock, AActor* ByWhom);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lock Sequence", meta = (DisplayName = "Wrong Order"))
	void ReceiveWrongOrder(AMazeLock* Lock, AActor* ByWhom);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lock Sequence", meta = (DisplayName = "Sequence Reset"))
	void ReceiveSequenceReset();

	// Called by the member locks.
	void MemberUnlocked(AMazeLock* Lock, AActor* ByWhom);
	void MemberWrongOrder(AMazeLock* Lock, AActor* ByWhom);

protected:
	virtual void BeginPlay() override;
};
