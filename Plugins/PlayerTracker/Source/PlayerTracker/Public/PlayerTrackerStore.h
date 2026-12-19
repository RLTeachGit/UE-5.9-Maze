/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PlayerTrackerTypes.h"
#include "PlayerTrackerStore.generated.h"

/**
 * Somewhere recordings are kept. The tracker saves and loads through one of these, so where recordings live
 * can change without changing anything else: files on disk today, a database or a server later.
 *
 * To add a new kind, make a child class, override Save, Load and List, and give it to the tracker with Set Store.
 * Find Recordings works without being overridden, by loading each recording in turn. A database should override it
 * with a real query on the player, session and run ids.
 */
UCLASS(Abstract, BlueprintType)
class PLAYERTRACKER_API UPlayerTrackerStore : public UObject
{
	GENERATED_BODY()

public:
	/** Keep a recording under a name, replacing any already there. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker|Store")
	virtual bool SaveRecording(const FString& Name, const FPlayerTrackRecording& Recording) { return false; }

	/** Fetch the recording kept under a name. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker|Store")
	virtual bool LoadRecording(const FString& Name, FPlayerTrackRecording& OutRecording) { return false; }

	/** The names of every recording kept, newest first. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker|Store")
	virtual TArray<FString> ListRecordings() { return TArray<FString>(); }

	/** The recordings that match a query, newest first. An empty query gives them all. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker|Store")
	virtual TArray<FPlayerTrackRunInfo> FindRecordings(const FPlayerTrackQuery& Query);
};

/** Keeps each recording as a .json text file in a folder on disk. */
UCLASS()
class PLAYERTRACKER_API UPlayerTrackerFileStore : public UPlayerTrackerStore
{
	GENERATED_BODY()

public:
	/** The folder to use. Empty means the project's Saved/PlayerTracker folder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker|Store")
	FString Directory;

	virtual bool SaveRecording(const FString& Name, const FPlayerTrackRecording& Recording) override;
	virtual bool LoadRecording(const FString& Name, FPlayerTrackRecording& OutRecording) override;
	virtual TArray<FString> ListRecordings() override;

	/** The folder in use. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker|Store")
	FString GetDirectory() const;

	/** The full path of the file for a name. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker|Store")
	FString GetFilePath(const FString& Name) const;
};
