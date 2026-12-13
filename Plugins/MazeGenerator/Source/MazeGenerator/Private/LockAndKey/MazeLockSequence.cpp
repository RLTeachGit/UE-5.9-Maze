/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazeLockSequence.h"

AMazeLockSequence::AMazeLockSequence()
{
	// Touching a sequence does nothing by itself: its locks are what get opened.
	bUnlockOnTouch = false;
	KeyId = NAME_None;
}

void AMazeLockSequence::BeginPlay()
{
	LinkLocks();
	Super::BeginPlay();
}

void AMazeLockSequence::LinkLocks()
{
	for (AMazeLock* Lock : Locks)
	{
		if (Lock && Lock != this)
		{
			Lock->OwningSequence = this;
		}
	}
}

int32 AMazeLockSequence::GetNumLocks() const
{
	int32 Count = 0;
	for (const AMazeLock* Lock : Locks)
	{
		Count += (Lock && Lock != this) ? 1 : 0;
	}
	return Count;
}

int32 AMazeLockSequence::GetProgress() const
{
	int32 Open = 0;
	for (const AMazeLock* Lock : Locks)
	{
		if (!Lock || Lock == this)
		{
			continue;
		}
		if (!Lock->IsLocked())
		{
			++Open;
		}
		else if (bMustBeInOrder)
		{
			break;   // In an ordered sequence only the unbroken run from the start counts.
		}
	}
	return Open;
}

AMazeLock* AMazeLockSequence::GetNextLock() const
{
	for (AMazeLock* Lock : Locks)
	{
		if (Lock && Lock != this && Lock->IsLocked())
		{
			return Lock;
		}
	}
	return nullptr;
}

bool AMazeLockSequence::IsLocksTurn(const AMazeLock* Lock) const
{
	return !bMustBeInOrder || Lock == GetNextLock();
}

void AMazeLockSequence::MemberUnlocked(AMazeLock* Lock, AActor* ByWhom)
{
	const int32 StepIndex = Locks.IndexOfByKey(Lock);
	ReceiveStepUnlocked(StepIndex, Lock, ByWhom);
	OnStepUnlocked.Broadcast(this, StepIndex, Lock, ByWhom);

	if (IsLocked() && GetNumLocks() > 0 && GetNextLock() == nullptr)
	{
		CompleteUnlock(NAME_None, ByWhom, nullptr);
	}
}

void AMazeLockSequence::MemberWrongOrder(AMazeLock* Lock, AActor* ByWhom)
{
	ReceiveWrongOrder(Lock, ByWhom);
	OnWrongOrder.Broadcast(this, Lock, ByWhom);

	if (OnWrongOrderAction == EMazeWrongOrderAction::ResetAll)
	{
		ResetSequence();
	}
}

void AMazeLockSequence::ResetSequence()
{
	for (AMazeLock* Lock : Locks)
	{
		if (!Lock || Lock == this)
		{
			continue;
		}
		if (AMazeLockSequence* Inner = Cast<AMazeLockSequence>(Lock))
		{
			Inner->ResetSequence();
		}
		else if (!Lock->IsLocked())
		{
			// A reset always relocks, even locks with Can Be Relocked off, and hands back used keys
			// so the player is never left unable to finish.
			Lock->DoLock(true);
		}
	}
	if (!IsLocked())
	{
		DoLock(false);
	}

	ReceiveSequenceReset();
	OnSequenceReset.Broadcast(this);
}
