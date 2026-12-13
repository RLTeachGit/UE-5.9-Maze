/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LockAndKey/MazeLock.h"
#include "LockAndKey/MazeKey.h"
#include "LockAndKey/MazePickup.h"
#include "LockAndKey/MazeKeyRingComponent.h"
#include "LockAndKey/MazeLockSequence.h"
#include "Tests/MazeTestListener.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags LockTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A throwaway game world for a test. */
	struct FLockTestWorld
	{
		UWorld* World = nullptr;
		UMazeTestListener* Listener = nullptr;

		FLockTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			Listener = NewObject<UMazeTestListener>(World);
		}
		~FLockTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		AMazeLock* MakeLock(FName KeyId)
		{
			AMazeLock* Lock = World->SpawnActor<AMazeLock>();
			Lock->KeyId = KeyId;
			Lock->OnUnlocked.AddDynamic(Listener, &UMazeTestListener::Unlocked);
			Lock->OnLocked.AddDynamic(Listener, &UMazeTestListener::Locked);
			Lock->OnUnlockFailed.AddDynamic(Listener, &UMazeTestListener::Failed);
			return Lock;
		}

		AMazeKey* MakeKey(FName KeyId)
		{
			AMazeKey* Key = World->SpawnActor<AMazeKey>();
			Key->KeyId = KeyId;
			Key->OnUsed.AddDynamic(Listener, &UMazeTestListener::KeyUsed);
			Key->OnRejected.AddDynamic(Listener, &UMazeTestListener::KeyRejected);
			Key->OnPickedUp.AddDynamic(Listener, &UMazeTestListener::PickedUp);
			return Key;
		}

		AMazeLockSequence* MakeSequence(const TArray<AMazeLock*>& Locks)
		{
			AMazeLockSequence* Sequence = World->SpawnActor<AMazeLockSequence>();
			for (AMazeLock* Lock : Locks)
			{
				Sequence->Locks.Add(Lock);
			}
			Sequence->LinkLocks();
			Sequence->OnUnlocked.AddDynamic(Listener, &UMazeTestListener::Unlocked);
			Sequence->OnLocked.AddDynamic(Listener, &UMazeTestListener::Locked);
			Sequence->OnStepUnlocked.AddDynamic(Listener, &UMazeTestListener::Step);
			Sequence->OnWrongOrder.AddDynamic(Listener, &UMazeTestListener::WrongOrder);
			Sequence->OnSequenceReset.AddDynamic(Listener, &UMazeTestListener::SequenceReset);
			return Sequence;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeLockBasicsTest, "Maze.LockAndKey.LockBasics", LockTestFlags)
bool FMazeLockBasicsTest::RunTest(const FString& Parameters)
{
	FLockTestWorld T;
	AActor* Player = T.World->SpawnActor<AActor>();
	AMazeLock* Lock = T.MakeLock(TEXT("Red"));

	TestTrue(TEXT("starts locked"), Lock->IsLocked());
	TestEqual(TEXT("wrong key is refused"), Lock->TryUnlock(TEXT("Blue"), Player), EMazeUnlockResult::WrongKey);
	TestTrue(TEXT("still locked after wrong key"), Lock->IsLocked());
	TestEqual(TEXT("right key opens"), Lock->TryUnlock(TEXT("Red"), Player), EMazeUnlockResult::Success);
	TestFalse(TEXT("now unlocked"), Lock->IsLocked());
	TestEqual(TEXT("second try says already unlocked"), Lock->TryUnlock(TEXT("Red"), Player), EMazeUnlockResult::AlreadyUnlocked);
	TestEqual(TEXT("events in order"), T.Listener->TakeHeard(), FString(TEXT("failed:1 unlocked:Red failed:2")));

	TestTrue(TEXT("can be locked again"), Lock->Relock());
	TestTrue(TEXT("locked again"), Lock->IsLocked());
	TestFalse(TEXT("locking a locked lock does nothing"), Lock->Relock());
	TestEqual(TEXT("one locked event"), T.Listener->TakeHeard(), FString(TEXT("locked")));

	Lock->bCanBeRelocked = false;
	Lock->ForceUnlock(Player);
	TestFalse(TEXT("force unlock opens without a key"), Lock->IsLocked());
	TestFalse(TEXT("cannot relock when relocking is off"), Lock->Relock());

	AMazeLock* Open = T.MakeLock(TEXT("Red"));
	Open->bStartsLocked = false;
	Open->ResetToStartState();
	TestFalse(TEXT("a lock can start unlocked"), Open->IsLocked());

	AMazeLock* NoKeyNeeded = T.MakeLock(NAME_None);
	TestEqual(TEXT("a lock with no Key ID opens for anyone"), NoKeyNeeded->TryUnlockWithKeyRing(Player), EMazeUnlockResult::Success);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeKeysTest, "Maze.LockAndKey.KeysAndPickups", LockTestFlags)
bool FMazeKeysTest::RunTest(const FString& Parameters)
{
	FLockTestWorld T;
	AActor* Player = T.World->SpawnActor<AActor>();

	// A plain pickup is collected once and then removed.
	AMazePickup* Coin = T.World->SpawnActor<AMazePickup>();
	Coin->OnPickedUp.AddDynamic(T.Listener, &UMazeTestListener::PickedUp);
	TestTrue(TEXT("pickup collected"), Coin->PickUp(Player));
	TestTrue(TEXT("pickup removed from the level"), Coin->IsActorBeingDestroyed());
	TestEqual(TEXT("picked up event"), T.Listener->TakeHeard(), FString(TEXT("pickedup")));

	// Carried key: joins the Key Ring, is hidden, and opens a matching lock when the player reaches it.
	AMazeKey* RedKey = T.MakeKey(TEXT("Red"));
	AMazeLock* RedLock = T.MakeLock(TEXT("Red"));
	TestEqual(TEXT("no key yet"), RedLock->TryUnlockWithKeyRing(Player), EMazeUnlockResult::WrongKey);
	TestTrue(TEXT("key picked up"), RedKey->PickUp(Player));
	TestFalse(TEXT("key cannot be picked up twice"), RedKey->PickUp(Player));
	UMazeKeyRingComponent* Ring = UMazeKeyRingComponent::GetKeyRing(Player);
	TestNotNull(TEXT("player was given a key ring"), Ring);
	TestTrue(TEXT("key is on the ring"), Ring && Ring->HasKey(TEXT("Red")));
	TestTrue(TEXT("carried key is hidden, not destroyed"), RedKey->IsHidden() && !RedKey->IsActorBeingDestroyed());
	T.Listener->TakeHeard();

	TestEqual(TEXT("carried key opens the lock"), RedLock->TryUnlockWithKeyRing(Player), EMazeUnlockResult::Success);
	TestTrue(TEXT("key is used up"), Ring && Ring->GetNumKeys() == 0);
	TestEqual(TEXT("lock and key both report it"), T.Listener->TakeHeard(), FString(TEXT("unlocked:Red keyused")));

	// A lock that does not consume leaves the key on the ring.
	AMazeLock* Reusable = T.MakeLock(TEXT("Blue"));
	Reusable->bConsumeKey = false;
	if (Ring)
	{
		Ring->AddKey(TEXT("Blue"));
	}
	TestEqual(TEXT("reusable key opens"), Reusable->TryUnlockWithKeyRing(Player), EMazeUnlockResult::Success);
	TestTrue(TEXT("reusable key is kept"), Ring && Ring->HasKey(TEXT("Blue")));
	T.Listener->TakeHeard();

	// Trigger key: stays in the level and opens every matching lock when used.
	AMazeKey* Button = T.MakeKey(TEXT("Green"));
	Button->Mode = EMazeKeyMode::Trigger;
	AMazeLock* GreenA = T.MakeLock(TEXT("Green"));
	AMazeLock* GreenB = T.MakeLock(TEXT("Green"));
	AMazeLock* Other = T.MakeLock(TEXT("Yellow"));
	TestTrue(TEXT("trigger key opens locks"), Button->UseKey(Player));
	TestTrue(TEXT("both matching locks open"), !GreenA->IsLocked() && !GreenB->IsLocked());
	TestTrue(TEXT("other locks untouched"), Other->IsLocked());
	TestFalse(TEXT("trigger key stays in the level"), Button->IsPickedUp());
	TestFalse(TEXT("a once-only trigger does not fire twice"), Button->UseKey(Player));
	T.Listener->TakeHeard();

	// A trigger aimed at a lock it does not fit is rejected.
	AMazeKey* WrongButton = T.MakeKey(TEXT("Purple"));
	WrongButton->Mode = EMazeKeyMode::Trigger;
	WrongButton->TargetLocks.Add(Other);
	TestFalse(TEXT("wrong trigger opens nothing"), WrongButton->UseKey(Player));
	TestEqual(TEXT("lock and key both report the failure"), T.Listener->TakeHeard(), FString(TEXT("failed:1 keyrejected:1")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeLockSequenceTest, "Maze.LockAndKey.Sequence", LockTestFlags)
bool FMazeLockSequenceTest::RunTest(const FString& Parameters)
{
	FLockTestWorld T;
	AActor* Player = T.World->SpawnActor<AActor>();
	UMazeKeyRingComponent* Ring = UMazeKeyRingComponent::GetKeyRing(Player, true);

	AMazeLock* A = T.MakeLock(TEXT("A"));
	AMazeLock* B = T.MakeLock(TEXT("B"));
	AMazeLock* C = T.MakeLock(TEXT("C"));
	A->bCanBeRelocked = false;   // A reset must relock even this one.
	AMazeLockSequence* Sequence = T.MakeSequence({ A, B, C });

	TestTrue(TEXT("sequence starts locked"), Sequence->IsLocked());
	TestEqual(TEXT("locks know their sequence"), B->GetOwningSequence(), Sequence);
	TestEqual(TEXT("first lock is next"), Sequence->GetNextLock(), A);
	TestEqual(TEXT("no key opens the sequence itself"), Sequence->TryUnlock(TEXT("A"), Player), EMazeUnlockResult::WrongKey);
	T.Listener->TakeHeard();

	// Ignore: a wrong-order attempt changes nothing.
	Sequence->OnWrongOrderAction = EMazeWrongOrderAction::Ignore;
	TestEqual(TEXT("out of order is refused"), B->TryUnlock(TEXT("B"), Player), EMazeUnlockResult::NotYourTurn);
	TestEqual(TEXT("wrong order reported"), T.Listener->TakeHeard(), FString(TEXT("failed:3 wrongorder")));
	TestEqual(TEXT("wrong key on a later lock is not a wrong-order attempt"), C->TryUnlock(TEXT("Z"), Player), EMazeUnlockResult::WrongKey);
	TestEqual(TEXT("only a failure reported"), T.Listener->TakeHeard(), FString(TEXT("failed:1")));

	// Reset All: progress is lost and the used key comes back.
	Sequence->OnWrongOrderAction = EMazeWrongOrderAction::ResetAll;
	Ring->AddKey(TEXT("A"));
	TestEqual(TEXT("first lock opens with a carried key"), A->TryUnlockWithKeyRing(Player), EMazeUnlockResult::Success);
	TestEqual(TEXT("progress is 1"), Sequence->GetProgress(), 1);
	TestFalse(TEXT("key A was used up"), Ring->HasKey(TEXT("A")));
	TestEqual(TEXT("step event"), T.Listener->TakeHeard(), FString(TEXT("unlocked:A step:0")));
	TestEqual(TEXT("skipping ahead is refused"), C->TryUnlock(TEXT("C"), Player), EMazeUnlockResult::NotYourTurn);
	TestTrue(TEXT("reset relocks the first lock"), A->IsLocked());
	TestEqual(TEXT("progress back to 0"), Sequence->GetProgress(), 0);
	TestTrue(TEXT("reset hands the key back"), Ring->HasKey(TEXT("A")));
	TestEqual(TEXT("reset events"), T.Listener->TakeHeard(), FString(TEXT("failed:3 wrongorder locked reset")));

	// The right order opens the sequence.
	TestEqual(TEXT("A"), A->TryUnlock(TEXT("A"), Player), EMazeUnlockResult::Success);
	TestEqual(TEXT("B"), B->TryUnlock(TEXT("B"), Player), EMazeUnlockResult::Success);
	TestTrue(TEXT("not open until the last lock"), Sequence->IsLocked());
	TestEqual(TEXT("C"), C->TryUnlock(TEXT("C"), Player), EMazeUnlockResult::Success);
	TestFalse(TEXT("sequence opens after the last lock"), Sequence->IsLocked());
	TestEqual(TEXT("progress is 3"), Sequence->GetProgress(), 3);
	TestNull(TEXT("nothing left to open"), Sequence->GetNextLock());
	TestEqual(TEXT("steps then the sequence's own unlock"), T.Listener->TakeHeard(),
		FString(TEXT("unlocked:A step:0 unlocked:B step:1 unlocked:C step:2 unlocked:None")));

	Sequence->ResetSequence();
	TestTrue(TEXT("manual reset relocks everything"), Sequence->IsLocked() && A->IsLocked() && B->IsLocked() && C->IsLocked());
	T.Listener->TakeHeard();

	// Any order.
	Sequence->bMustBeInOrder = false;
	TestEqual(TEXT("any order: C first"), C->TryUnlock(TEXT("C"), Player), EMazeUnlockResult::Success);
	TestEqual(TEXT("any order: A"), A->TryUnlock(TEXT("A"), Player), EMazeUnlockResult::Success);
	TestEqual(TEXT("any order: progress counts open locks"), Sequence->GetProgress(), 2);
	TestEqual(TEXT("any order: B"), B->TryUnlock(TEXT("B"), Player), EMazeUnlockResult::Success);
	TestFalse(TEXT("any order: sequence opens"), Sequence->IsLocked());

	// A sequence can be a step in another sequence.
	AMazeLock* D = T.MakeLock(TEXT("D"));
	AMazeLock* E = T.MakeLock(TEXT("E"));
	AMazeLockSequence* Inner = T.MakeSequence({ D });
	AMazeLockSequence* Outer = T.MakeSequence({ Inner, E });
	TestEqual(TEXT("nested: E must wait"), E->TryUnlock(TEXT("E"), Player), EMazeUnlockResult::NotYourTurn);
	TestEqual(TEXT("nested: D opens the inner sequence"), D->TryUnlock(TEXT("D"), Player), EMazeUnlockResult::Success);
	TestFalse(TEXT("nested: inner sequence is open"), Inner->IsLocked());
	TestEqual(TEXT("nested: now E"), E->TryUnlock(TEXT("E"), Player), EMazeUnlockResult::Success);
	TestFalse(TEXT("nested: outer sequence is open"), Outer->IsLocked());
	return true;
}

#endif
