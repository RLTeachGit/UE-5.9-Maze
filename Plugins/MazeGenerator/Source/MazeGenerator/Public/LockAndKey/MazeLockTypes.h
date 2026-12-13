/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "MazeLockTypes.generated.h"

UENUM(BlueprintType)
enum class EMazeLockState : uint8
{
	Locked,
	Unlocked
};

/** What happened when something tried to open a lock. */
UENUM(BlueprintType)
enum class EMazeUnlockResult : uint8
{
	/** The lock opened. */
	Success,
	/** The key does not fit this lock (or there was no key at all). */
	WrongKey,
	/** The lock was already open. */
	AlreadyUnlocked,
	/** The key fits, but this lock belongs to a Lock Sequence and it is not this lock's turn yet. */
	NotYourTurn
};

/** How a key is used. */
UENUM(BlueprintType)
enum class EMazeKeyMode : uint8
{
	/** The key is picked up and carried on the player's Key Ring until it meets a lock it fits. */
	Carry,
	/** The key stays where it is and works like a switch: touching it uses it on its locks straight away. */
	Trigger
};

/** What a Lock Sequence does when the right key is used on the wrong lock. */
UENUM(BlueprintType)
enum class EMazeWrongOrderAction : uint8
{
	/** Nothing changes. The player can simply try again. */
	Ignore,
	/** Every lock in the sequence is locked again, and any keys the locks used up are handed back. */
	ResetAll
};
