/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerSubsystem.h"
#include "PlayerTracker.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerSubsystem)

void UPlayerTrackerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Tracker = NewObject<UPlayerTracker>(this);
}

void UPlayerTrackerSubsystem::Deinitialize()
{
	// The game is closing. Finish the run so one being kept on disk is complete.
	if (Tracker)
	{
		Tracker->StopTracking();
	}
	Super::Deinitialize();
}

void UPlayerTrackerSubsystem::Tick(float DeltaTime)
{
	if (Tracker)
	{
		Tracker->Advance(DeltaTime, GetTickableGameObjectWorld());
	}
}

ETickableTickType UPlayerTrackerSubsystem::GetTickableTickType() const
{
	return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Conditional;
}

bool UPlayerTrackerSubsystem::IsTickable() const
{
	return Tracker && Tracker->IsTracking();
}

UWorld* UPlayerTrackerSubsystem::GetTickableGameObjectWorld() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetWorld() : nullptr;
}

TStatId UPlayerTrackerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlayerTrackerSubsystem, STATGROUP_Tickables);
}
