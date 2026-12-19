/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PlayerTrackerTypes.h"
#include "PlayerTracker.generated.h"

class UPlayerTrackerStore;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPlayerTrackerEventRecorded, const FPlayerTrackEvent&, Event);

/**
 * Records where an actor goes and what happens to it.
 *
 * There is one for the whole game, so a recording carries on when a new level opens.
 * Most Blueprints never need this object: use the Start Tracking, Record Event and Play Back nodes instead.
 * Get it with Get Player Tracker to change its settings or to listen for Event Recorded.
 */
UCLASS(BlueprintType)
class PLAYERTRACKER_API UPlayerTracker : public UObject
{
	GENERATED_BODY()

public:
	/** How often the actor's position is written down, in seconds. Smaller is smoother and makes a bigger recording. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "0.01"))
	float SampleInterval = 0.1f;

	/** Add "Tracking started", "Tracking stopped" and "Entered level" events without being asked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	bool bRecordAutomaticEvents = true;

	/** While saving to disk, how often the file is written, in seconds. It is always written when tracking stops. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "1.0"))
	float AutoSaveInterval = 10.f;

	/** Who is playing. Kept in each recording so runs by different players can be told apart. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString PlayerName;

	/**
	 * A name for this session, kept in every run made from now on. Start Tracking can set it too.
	 * It goes with the session id: the id is always unique, the name is whatever helps you find the runs again.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString SessionName;

	/** Fires each time an event is recorded. */
	UPROPERTY(BlueprintAssignable, Category = "Player Tracker")
	FPlayerTrackerEventRecorded OnEventRecorded;

	/**
	 * Start recording.
	 * @param Actor            The actor to follow. Leave empty to follow the player.
	 * @param bClearRecording  Throw away what was recorded before. Untick to carry on the same recording.
	 * @param bSaveToDisk      Keep the run on disk as it is played, under the recording's name.
	 * @param NewSessionName   A name for the session, such as "Class 9B Tuesday". Empty keeps the name it already has.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void StartTracking(AActor* Actor = nullptr, bool bClearRecording = true, bool bSaveToDisk = false, const FString& NewSessionName = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void StopTracking();

	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	bool IsTracking() const { return bTracking; }

	/**
	 * Write down that something happened, stamped with the time and place.
	 * @param Name     A short name, such as "Opened door".
	 * @param Details  Anything else worth saying. May be empty.
	 * @param Where    The actor it happened at, such as the door. Leave empty to use where the tracked actor is.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	FPlayerTrackEvent RecordEvent(const FString& Name, const FString& Details = TEXT(""), AActor* Where = nullptr);

	/** The same as Record Event, at a place you give. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	FPlayerTrackEvent RecordEventAtLocation(const FString& Name, const FString& Details, FVector Location);

	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void ClearRecording();

	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	const FPlayerTrackRecording& GetRecording() const { return Recording; }

	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void SetRecording(const FPlayerTrackRecording& NewRecording);

	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	const TArray<FPlayerTrackEvent>& GetEvents() const { return Recording.Events; }

	/** Seconds since tracking started. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	float GetElapsedTime() const { return Elapsed; }

	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	AActor* GetTrackedActor() const { return Tracked.Get(); }

	/**
	 * Save the recording. By default it goes to a file in the project's Saved/PlayerTracker folder.
	 * @param FileName  A name without a folder or ending, such as "Run1". Empty uses the recording's own name.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	bool SaveToFile(const FString& FileName);

	/**
	 * Load a saved recording. It replaces the current one.
	 * @param FileName  Empty loads the newest one saved.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	bool LoadFromFile(const FString& FileName);

	/** The names of every saved recording, newest first. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	TArray<FString> GetSavedRecordings();

	/** Search the saved recordings, newest first. An empty query gives them all. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	TArray<FPlayerTrackRunInfo> FindSavedRuns(const FPlayerTrackQuery& Query);

	/**
	 * This player's id. It is made the first time it is needed and kept in the game's user settings,
	 * so it is the same every time the game is played on this computer. It is a random id, not a name.
	 */
	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	static FString GetPlayerId();

	/** The id of this launch of the game. Every run made before the game is closed shares it. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	FString GetSessionId();

	/** True while the run is being kept on disk as it is played. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	bool IsSavingToDisk() const { return bTracking && bSaveWhileTracking; }

	/** Where recordings are kept. It is files on disk unless Set Store has been used. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	UPlayerTrackerStore* GetStore();

	/** Keep recordings somewhere else, such as a database. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void SetStore(UPlayerTrackerStore* NewStore);

	/**
	 * Moves time on. The game does this every frame while tracking; call it yourself only for testing.
	 * @param World  Used to find the player again after a new level opens.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void Advance(float DeltaSeconds, UWorld* World);

	/** The name of a level, without any play-in-editor prefix. */
	/**
	 * The name samples and events are filed under: the map's name, and after a colon the area it is showing,
	 * if an actor in the world carries a tag that starts with tracker_area: (see AreaTagPrefix).
	 */
	static FName GetMapName(const UWorld* World);

	/**
	 * Put a tag starting with this on one actor, followed by a name, to say which layout a map is showing:
	 * tracker_area:Floor2. Change the tag when the layout changes. Playback then shows only the path recorded
	 * in the layout that is showing, instead of every layout's path at once.
	 */
	static const TCHAR* const AreaTagPrefix;

	/** The actor carrying the tracker_area: tag, or nothing. */
	static AActor* FindAreaActor(const UWorld* World);

	/** Level_1:Floor2 gives Level_1 and Floor2. A name with no area gives the name and nothing. */
	static void SplitMapName(FName MapName, FString& OutLevel, FString& OutArea);

	/**
	 * Playback can follow a run through every layout of a map if the actor carrying the tag has a function
	 * with this name, ShowTrackerArea, in C++ or in a Blueprint. It is given the name of the area to show and
	 * must show that layout and change its tag to match. It may give back false if it does not know the area.
	 * When playback is over it is called once more with no name: put things back as they were.
	 */
	static const TCHAR* const ShowAreaFunctionName;

	/** True if the actor has a ShowTrackerArea function. */
	static bool CanShowAreas(const AActor* AreaActor);

	/** Calls the actor's ShowTrackerArea function. False if it has none, or it says it could not. */
	static bool ShowArea(AActor* AreaActor, const FString& Area);

private:
	void AddSample(const AActor& Actor);
	FPlayerTrackEvent AddEvent(const FString& Name, const FString& Details, const FVector& Location, FName MapName, bool bAutomatic);
	FVector GetCurrentLocation() const;

	UPROPERTY()
	FPlayerTrackRecording Recording;

	UPROPERTY()
	TObjectPtr<UPlayerTrackerStore> Store;

	FString SessionId;
	bool bSaveWhileTracking = false;
	float LastSaveTime = 0.f;

	TWeakObjectPtr<AActor> Tracked;

	/** Follow whichever pawn the player has, so tracking carries on in the next level. */
	bool bTrackPlayer = false;
	bool bTracking = false;
	float Elapsed = 0.f;
	float SinceSample = 0.f;
	FName CurrentMap;
};
