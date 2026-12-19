/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LockAndKey/MazeLockTypes.h"
#include "MazeLock.generated.h"

class UBoxComponent;
class AMazeKey;
class AMazeLock;
class AMazeLockSequence;
class UMazeKeyRingComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMazeLockUnlocked, AMazeLock*, Lock, FName, KeyId, AActor*, ByWhom);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMazeLockLocked, AMazeLock*, Lock);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnMazeLockUnlockFailed, AMazeLock*, Lock, EMazeUnlockResult, Reason, FName, KeyId, AActor*, ByWhom);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeLockStateChanged, AMazeLock*, Lock, EMazeLockState, NewState);

/**
 * Something that is locked until the right key is used on it. The lock only keeps track of the rules:
 * what it LOOKS like and what opening it DOES is up to a Blueprint child.
 *
 * Example: make BP_Door from this class, add a door mesh, and on the Unlocked event rotate the mesh open.
 *
 * A key fits when its Key ID matches (override Accepts Key to change that). A player carrying the key
 * on their Key Ring opens the lock by walking into it; a trigger key opens it from anywhere.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeLock : public AActor
{
	GENERATED_BODY()

public:
	AMazeLock();

	// ------------------------------------------------------------ Settings

	/** The key that opens this lock. Set it to None for a lock that needs no key at all. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	FName KeyId = TEXT("Key");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	bool bStartsLocked = true;

	/** Opening the lock takes the key off the player's Key Ring. Turn off for a key that can be used again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	bool bConsumeKey = true;

	/** Allow the Lock node to lock this again after it has been opened. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	bool bCanBeRelocked = true;

	/** Try the keys of anything that touches the lock. Turn off to open it yourself with Try Unlock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	bool bUnlockOnTouch = true;

	/** Only react to pawns controlled by a player touching the lock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock", meta = (EditCondition = "bUnlockOnTouch"))
	bool bOnlyPlayers = true;

	/** Show this on the maze map (it is given the show_on_map tag). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	bool bShowOnMap = false;

	// --------------------------------------------------------------- Nodes

	/**
	 * Try to open the lock with a key ID. Fires Unlocked or Unlock Failed.
	 * @param ByWhom    Who is trying. If they carry the key and Consume Key is on, it is taken off their Key Ring.
	 * @param KeyActor  Optional: the Maze Key being used, so its Used / Rejected events fire too.
	 */
	UFUNCTION(BlueprintCallable, Category = "Lock")
	EMazeUnlockResult TryUnlock(FName Key, AActor* ByWhom, AMazeKey* KeyActor = nullptr);

	/** Try to open the lock with whatever keys an actor is carrying on its Key Ring. */
	UFUNCTION(BlueprintCallable, Category = "Lock")
	EMazeUnlockResult TryUnlockWithKeyRing(AActor* ByWhom);

	/** Open the lock without a key, ignoring any Lock Sequence order. For cheats, cutscenes and switches. */
	UFUNCTION(BlueprintCallable, Category = "Lock")
	void ForceUnlock(AActor* ByWhom = nullptr);

	/** Lock it again. Returns false if it was already locked or Can Be Relocked is off. */
	UFUNCTION(BlueprintCallable, Category = "Lock", meta = (DisplayName = "Lock"))
	bool Relock();

	UFUNCTION(BlueprintPure, Category = "Lock")
	bool IsLocked() const { return State == EMazeLockState::Locked; }

	UFUNCTION(BlueprintPure, Category = "Lock")
	EMazeLockState GetLockState() const { return State; }

	/** The Lock Sequence this lock is a step of, if any. */
	UFUNCTION(BlueprintPure, Category = "Lock")
	AMazeLockSequence* GetOwningSequence() const;

	/** Does this key fit? By default the key's ID must equal Key ID. Override for locks that take several keys. */
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "Lock")
	bool AcceptsKey(FName Key) const;
	virtual bool AcceptsKey_Implementation(FName Key) const { return Key == KeyId; }

	// -------------------------------------------------------------- Events

	UPROPERTY(BlueprintAssignable, Category = "Lock")
	FOnMazeLockUnlocked OnUnlocked;

	UPROPERTY(BlueprintAssignable, Category = "Lock")
	FOnMazeLockLocked OnLocked;

	UPROPERTY(BlueprintAssignable, Category = "Lock")
	FOnMazeLockUnlockFailed OnUnlockFailed;

	/** Fires after Unlocked and after Locked: use it when you only care that the state changed. */
	UPROPERTY(BlueprintAssignable, Category = "Lock")
	FOnMazeLockStateChanged OnStateChanged;

	/** The lock has just opened. This is where a door swings, a bridge lowers, a light turns green... */
	UFUNCTION(BlueprintImplementableEvent, Category = "Lock", meta = (DisplayName = "Unlocked"))
	void ReceiveUnlocked(FName Key, AActor* ByWhom);

	/** The lock has just been locked again. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Lock", meta = (DisplayName = "Locked"))
	void ReceiveLocked();

	/** Someone tried and failed. Reason says why: wrong key, already open, or not this lock's turn. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Lock", meta = (DisplayName = "Unlock Failed"))
	void ReceiveUnlockFailed(EMazeUnlockResult Reason, FName Key, AActor* ByWhom);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lock", meta = (DisplayName = "State Changed"))
	void ReceiveStateChanged(EMazeLockState NewState);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void NotifyActorBeginOverlap(AActor* OtherActor) override;

	/** Put the lock back to how it starts, without firing any events. Runs automatically when the game begins. */
	void ResetToStartState();

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lock")
	TObjectPtr<USceneComponent> SceneRoot;

	/**
	 * A movable point to hang your meshes, lights and effects on. The actor's own origin is where the level puts it
	 * (the middle of the tile, at floor level) and cannot be moved inside the Blueprint, but this can: select Visuals
	 * in a Blueprint child, add your mesh under it, then move, turn or scale Visuals to place everything at once,
	 * for example to lift a coin off the floor and stand it on its edge.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lock")
	TObjectPtr<USceneComponent> Visuals;

	/** The area a player walks into to try their keys. Resize it, or add your own collider in a Blueprint child. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lock")
	TObjectPtr<UBoxComponent> TouchArea;

private:
	friend class AMazeLockSequence;

	/** Open, fire the events, and tell the owning sequence. */
	void CompleteUnlock(FName Key, AActor* ByWhom, AMazeKey* KeyActor);
	/** Lock and fire the events. With Return Key, a key this lock used up goes back to whoever it came from. */
	void DoLock(bool bReturnKey);

	UPROPERTY(VisibleInstanceOnly, Category = "Lock")
	EMazeLockState State = EMazeLockState::Locked;

	TWeakObjectPtr<AMazeLockSequence> OwningSequence;

	// The key this lock used up, remembered so a sequence reset can hand it back.
	FName ConsumedKeyId;
	bool bHasConsumedKey = false;
	TWeakObjectPtr<UMazeKeyRingComponent> ConsumedFrom;
	TWeakObjectPtr<AMazeKey> ConsumedKeyActor;
};
