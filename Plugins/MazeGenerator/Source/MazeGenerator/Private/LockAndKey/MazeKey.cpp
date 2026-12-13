/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazeKey.h"
#include "LockAndKey/MazeLock.h"
#include "LockAndKey/MazeKeyRingComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AMazeKey::AMazeKey()
{
	// A carried key stays alive (hidden) so its Used and Rejected events can still fire,
	// and so a Lock Sequence can hand it back when the sequence resets.
	bDestroyWhenPickedUp = false;
}

void AMazeKey::HandleTouched(AActor* ByWhom)
{
	if (Mode == EMazeKeyMode::Trigger)
	{
		UseKey(ByWhom);
	}
	else
	{
		Super::HandleTouched(ByWhom);
	}
}

void AMazeKey::HandlePickedUp(AActor* ByWhom)
{
	if (UMazeKeyRingComponent* Ring = UMazeKeyRingComponent::GetKeyRing(ByWhom, true))
	{
		Ring->AddKey(KeyId, this);
	}
}

EMazeUnlockResult AMazeKey::UseOnLock(AMazeLock* Lock, AActor* ByWhom)
{
	if (!Lock)
	{
		NotifyUseResult(nullptr, EMazeUnlockResult::WrongKey, ByWhom);
		return EMazeUnlockResult::WrongKey;
	}
	return Lock->TryUnlock(KeyId, ByWhom, this);
}

bool AMazeKey::UseKey(AActor* ByWhom)
{
	if (bTriggerOnce && bTriggerSpent)
	{
		return false;
	}

	TArray<AMazeLock*> Locks;
	for (AMazeLock* Lock : TargetLocks)
	{
		if (Lock)
		{
			Locks.Add(Lock);
		}
	}
	if (TargetLocks.Num() == 0)
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AMazeLock> It(World); It; ++It)
			{
				if (It->AcceptsKey(KeyId))
				{
					Locks.Add(*It);
				}
			}
		}
	}

	if (Locks.Num() == 0)
	{
		NotifyUseResult(nullptr, EMazeUnlockResult::WrongKey, ByWhom);
		return false;
	}

	bool bOpenedAny = false;
	for (AMazeLock* Lock : Locks)
	{
		bOpenedAny |= UseOnLock(Lock, ByWhom) == EMazeUnlockResult::Success;
	}
	if (bOpenedAny)
	{
		bTriggerSpent = true;
	}
	return bOpenedAny;
}

void AMazeKey::NotifyUseResult(AMazeLock* Lock, EMazeUnlockResult Result, AActor* ByWhom)
{
	if (Result == EMazeUnlockResult::Success)
	{
		ReceiveUsed(Lock, ByWhom);
		OnUsed.Broadcast(this, Lock, ByWhom);
	}
	else
	{
		ReceiveRejected(Lock, Result, ByWhom);
		OnRejected.Broadcast(this, Lock, Result, ByWhom);
	}
}
