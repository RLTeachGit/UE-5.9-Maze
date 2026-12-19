/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PlayerTrackerStore.h"
#include "PlayerTrackerTypes.h"
#include "PlayerTrackerTestTypes.generated.h"

/** Used by the tests only: counts what the tracker's and the playback's events report. */
UCLASS(HideDropdown)
class UPlayerTrackerTestListener : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void HandleEvent(const FPlayerTrackEvent& Event) { Names.Add(Event.Name); }

	UFUNCTION()
	void HandleFinished() { ++Finished; }

	TArray<FString> Names;
	int32 Finished = 0;
};

/**
 * Used by the tests only: a store that keeps recordings in memory. It stands in for a database,
 * to show that the tracker works with any store and not only with files.
 */
UCLASS(HideDropdown)
class UPlayerTrackerMemoryStore : public UPlayerTrackerStore
{
	GENERATED_BODY()

public:
	virtual bool SaveRecording(const FString& Name, const FPlayerTrackRecording& Recording) override
	{
		++Saves;
		Order.Remove(Name);
		Order.Insert(Name, 0);
		Kept.Add(Name, Recording);
		return true;
	}

	virtual bool LoadRecording(const FString& Name, FPlayerTrackRecording& OutRecording) override
	{
		const FPlayerTrackRecording* Found = Kept.Find(Name);
		if (Found)
		{
			OutRecording = *Found;
		}
		return Found != nullptr;
	}

	virtual TArray<FString> ListRecordings() override { return Order; }

	TMap<FString, FPlayerTrackRecording> Kept;
	/** Newest first, as a store must list them. */
	TArray<FString> Order;
	int32 Saves = 0;
};

/**
 * Used by the tests only: stands in for a level that can show different layouts, as the Room Level does.
 * It carries the tracker_area: tag and has the ShowTrackerArea function playback looks for.
 */
UCLASS(NotBlueprintable, NotPlaceable, HideDropdown)
class APlayerTrackerTestAreaHost : public AActor
{
	GENERATED_BODY()

public:
	/** Every name it was asked to show, in order. An empty one means playback was over. */
	TArray<FString> Asked;
	FString Showing;
	FString ShowingBefore;

	void SetArea(const FString& Area)
	{
		Tags.RemoveAll([](const FName& Tag) { return Tag.ToString().StartsWith(TEXT("tracker_area:")); });
		Tags.Add(FName(*(TEXT("tracker_area:") + Area)));
		Showing = Area;
	}

	UFUNCTION()
	bool ShowTrackerArea(const FString& Area)
	{
		Asked.Add(Area);
		if (Area.IsEmpty())
		{
			SetArea(ShowingBefore);
			return true;
		}
		if (Area == TEXT("Unknown"))
		{
			return false;
		}
		if (Asked.Num() == 1)
		{
			ShowingBefore = Showing;
		}
		SetArea(Area);
		return true;
	}
};
