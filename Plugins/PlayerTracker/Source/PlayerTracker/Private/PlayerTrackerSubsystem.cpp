/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerSubsystem.h"
#include "PlayerTracker.h"
#include "PlayerTrackerStatusWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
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
	if (StatusWidget)
	{
		StatusWidget->RemoveFromParent();
		StatusWidget = nullptr;
	}
	Super::Deinitialize();
}

void UPlayerTrackerSubsystem::Tick(float DeltaTime)
{
	if (Tracker)
	{
		Tracker->Advance(DeltaTime, GetTickableGameObjectWorld());
	}
	UpdateStatus();
}

bool UPlayerTrackerSubsystem::WantsStatus() const
{
	return bShowStatus && Tracker && Tracker->IsTracking();
}

void UPlayerTrackerSubsystem::UpdateStatus()
{
	if (!WantsStatus())
	{
		if (StatusWidget)
		{
			StatusWidget->RemoveFromParent();
			StatusWidget = nullptr;
		}
		return;
	}
	// A widget belongs to one level's player, so after a change of level it is made again.
	const UWorld* World = GetTickableGameObjectWorld();
	if (StatusWidget && (StatusWidget->GetWorld() != World || !StatusWidget->IsInViewport()))
	{
		StatusWidget->RemoveFromParent();
		StatusWidget = nullptr;
	}
	if (StatusWidget || !World || !World->GetGameViewport())
	{
		return;   // Already showing, or there is no screen to show it on.
	}
	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (PlayerController && PlayerController->IsLocalController())
	{
		StatusWidget = CreateWidget<UPlayerTrackerStatusWidget>(PlayerController,
			StatusWidgetClass ? StatusWidgetClass.Get() : UPlayerTrackerStatusWidget::StaticClass());
		if (StatusWidget)
		{
			StatusWidget->ShowTracking();
			StatusWidget->AddToViewport(60);
		}
	}
}

ETickableTickType UPlayerTrackerSubsystem::GetTickableTickType() const
{
	return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Conditional;
}

bool UPlayerTrackerSubsystem::IsTickable() const
{
	// Also for one more frame after tracking stops, to take the pill down.
	return Tracker && (Tracker->IsTracking() || StatusWidget);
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
