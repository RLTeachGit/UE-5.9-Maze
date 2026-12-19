/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazeLock.h"
#include "LockAndKey/MazeKey.h"
#include "LockAndKey/MazeKeyRingComponent.h"
#include "LockAndKey/MazeLockSequence.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"

namespace
{
	const FName LockMapTagName(TEXT("show_on_map"));
}

AMazeLock::AMazeLock()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	// The root is the actor's origin and cannot be moved in a Blueprint child. This can.
	Visuals = CreateDefaultSubobject<USceneComponent>(TEXT("Visuals"));
	Visuals->SetupAttachment(SceneRoot);

	TouchArea = CreateDefaultSubobject<UBoxComponent>(TEXT("TouchArea"));
	TouchArea->SetupAttachment(SceneRoot);
	TouchArea->InitBoxExtent(FVector(150.f, 150.f, 100.f));
	TouchArea->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
	// Touch only: it never blocks. A door mesh added by a Blueprint child does the blocking.
	TouchArea->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	TouchArea->SetGenerateOverlapEvents(true);
	TouchArea->SetCanEverAffectNavigation(false);
}

void AMazeLock::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ResetToStartState();
	if (bShowOnMap)
	{
		Tags.AddUnique(LockMapTagName);
	}
	else
	{
		Tags.Remove(LockMapTagName);
	}
}

void AMazeLock::BeginPlay()
{
	// Before Super, so the state is already right when a Blueprint child's BeginPlay runs.
	ResetToStartState();
	Super::BeginPlay();
}

void AMazeLock::ResetToStartState()
{
	State = bStartsLocked ? EMazeLockState::Locked : EMazeLockState::Unlocked;
	bHasConsumedKey = false;
	ConsumedFrom.Reset();
	ConsumedKeyActor.Reset();
}

AMazeLockSequence* AMazeLock::GetOwningSequence() const
{
	return OwningSequence.Get();
}

void AMazeLock::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);
	if (!bUnlockOnTouch || !IsLocked() || !OtherActor || OtherActor == this)
	{
		return;
	}
	if (bOnlyPlayers)
	{
		const APawn* Pawn = Cast<APawn>(OtherActor);
		if (!Pawn || !Pawn->IsPlayerControlled())
		{
			return;
		}
	}
	else if (OtherActor->IsA<AMazeKey>() || OtherActor->IsA<AMazeLock>())
	{
		return;   // Keys and other locks lying nearby are not somebody trying the lock.
	}
	TryUnlockWithKeyRing(OtherActor);
}

EMazeUnlockResult AMazeLock::TryUnlockWithKeyRing(AActor* ByWhom)
{
	if (const UMazeKeyRingComponent* Ring = UMazeKeyRingComponent::GetKeyRing(ByWhom))
	{
		for (const FName& Key : Ring->GetKeys())
		{
			if (AcceptsKey(Key))
			{
				return TryUnlock(Key, ByWhom, Ring->GetKeyActor(Key));
			}
		}
	}
	// No key that fits. A lock whose Key ID is None still opens.
	return TryUnlock(NAME_None, ByWhom);
}

EMazeUnlockResult AMazeLock::TryUnlock(FName Key, AActor* ByWhom, AMazeKey* KeyActor)
{
	AMazeLockSequence* Sequence = OwningSequence.Get();

	// The order of these checks matters: using the wrong key never counts as a wrong-order attempt.
	EMazeUnlockResult Result = EMazeUnlockResult::Success;
	if (!IsLocked())
	{
		Result = EMazeUnlockResult::AlreadyUnlocked;
	}
	else if (!AcceptsKey(Key))
	{
		Result = EMazeUnlockResult::WrongKey;
	}
	else if (Sequence && !Sequence->IsLocksTurn(this))
	{
		Result = EMazeUnlockResult::NotYourTurn;
	}

	if (Result != EMazeUnlockResult::Success)
	{
		ReceiveUnlockFailed(Result, Key, ByWhom);
		OnUnlockFailed.Broadcast(this, Result, Key, ByWhom);
		if (KeyActor)
		{
			KeyActor->NotifyUseResult(this, Result, ByWhom);
		}
		if (Result == EMazeUnlockResult::NotYourTurn)
		{
			Sequence->MemberWrongOrder(this, ByWhom);
		}
		return Result;
	}

	// Take the key off the ring first, so a HUD drawn from the Unlocked event is already up to date.
	if (UMazeKeyRingComponent* Ring = UMazeKeyRingComponent::GetKeyRing(ByWhom))
	{
		if (Ring->HasKey(Key))
		{
			if (!KeyActor)
			{
				KeyActor = Ring->GetKeyActor(Key);
			}
			if (bConsumeKey)
			{
				ConsumedKeyId = Key;
				ConsumedFrom = Ring;
				ConsumedKeyActor = KeyActor;
				bHasConsumedKey = true;
				Ring->RemoveKey(Key);
			}
		}
	}

	CompleteUnlock(Key, ByWhom, KeyActor);
	return EMazeUnlockResult::Success;
}

void AMazeLock::ForceUnlock(AActor* ByWhom)
{
	if (IsLocked())
	{
		CompleteUnlock(NAME_None, ByWhom, nullptr);
	}
}

void AMazeLock::CompleteUnlock(FName Key, AActor* ByWhom, AMazeKey* KeyActor)
{
	State = EMazeLockState::Unlocked;

	ReceiveUnlocked(Key, ByWhom);
	OnUnlocked.Broadcast(this, Key, ByWhom);
	ReceiveStateChanged(State);
	OnStateChanged.Broadcast(this, State);

	if (KeyActor)
	{
		KeyActor->NotifyUseResult(this, EMazeUnlockResult::Success, ByWhom);
	}
	if (AMazeLockSequence* Sequence = OwningSequence.Get())
	{
		Sequence->MemberUnlocked(this, ByWhom);
	}
}

bool AMazeLock::Relock()
{
	if (IsLocked() || !bCanBeRelocked)
	{
		return false;
	}
	DoLock(false);
	return true;
}

void AMazeLock::DoLock(bool bReturnKey)
{
	State = EMazeLockState::Locked;

	if (bReturnKey && bHasConsumedKey)
	{
		if (UMazeKeyRingComponent* Ring = ConsumedFrom.Get())
		{
			Ring->AddKey(ConsumedKeyId, ConsumedKeyActor.Get());
		}
	}
	bHasConsumedKey = false;
	ConsumedFrom.Reset();
	ConsumedKeyActor.Reset();

	ReceiveLocked();
	OnLocked.Broadcast(this);
	ReceiveStateChanged(State);
	OnStateChanged.Broadcast(this, State);
}
