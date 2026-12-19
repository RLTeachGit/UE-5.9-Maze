/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PlayerTrackerPlayback.h"
#include "PlayerTrackerTypes.h"
#include "PlayerTrackerLibrary.generated.h"

class UPlayerTracker;

/**
 * The Player Tracker nodes. They work from any Blueprint, with nothing to place in the level.
 *
 *   Start Tracking   in the player's BeginPlay
 *   Record Event     wherever something happens, such as a door opening or a key being found
 *   Stop Tracking    when the run is over
 *   Play Back        to watch it again
 */
UCLASS()
class PLAYERTRACKER_API UPlayerTrackerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Start recording where an actor goes.
	 * @param Actor            The actor to follow. Leave empty to follow the player.
	 * @param bSaveToDisk      Keep the run on disk as it is played, so it can be replayed later with Play Back From Disk.
	 * @param SessionName      A name for the session, such as "Class 9B Tuesday". It is kept in the run, starts its file name, and can be searched for. Empty keeps the name the session already has.
	 * @param bClearRecording  Throw away what was recorded before. Untick to carry on the same recording, for example in the next level.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject", AdvancedDisplay = "bClearRecording"))
	static void StartTracking(UObject* WorldContextObject, AActor* Actor = nullptr, bool bSaveToDisk = false, const FString& SessionName = TEXT(""), bool bClearRecording = true);

	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static void StopTracking(UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static bool IsTracking(UObject* WorldContextObject);

	/**
	 * Write down that something happened, stamped with the time and place.
	 * @param Name     A short name, such as "Opened door".
	 * @param Details  Anything else worth saying, such as which door. May be empty.
	 * @param Where    The actor it happened at, such as the door. Leave empty to use where the player is.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject", AdvancedDisplay = "Where"))
	static void RecordEvent(UObject* WorldContextObject, const FString& Name, const FString& Details = TEXT(""), AActor* Where = nullptr);

	/**
	 * Replay what was recorded in this level: a ghost walks the path and a window lists the events. Tracking stops first.
	 * @param Speed  1 is the speed it was recorded at, 2 is twice as fast.
	 * @param View   What the player sees while it plays.
	 * @return The playback, to pause it, stop it or listen for its events.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static APlayerTrackerPlayback* PlayBack(UObject* WorldContextObject, float Speed = 1.f, EPlayerTrackerView View = EPlayerTrackerView::Follow);

	/** Play Back, using your own Blueprint child of Player Tracker Playback and any recording. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static APlayerTrackerPlayback* PlayBackWithClass(UObject* WorldContextObject, TSubclassOf<APlayerTrackerPlayback> PlaybackClass,
		const FPlayerTrackRecording& Recording, float Speed = 1.f, EPlayerTrackerView View = EPlayerTrackerView::Follow);

	/**
	 * Replay a run that was saved to disk. Only the part recorded in this level is shown.
	 * @param FileName  The name of the saved run. Leave empty for the newest one.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static APlayerTrackerPlayback* PlayBackFromDisk(UObject* WorldContextObject, const FString& FileName = TEXT(""), float Speed = 1.f,
		EPlayerTrackerView View = EPlayerTrackerView::Follow);

	/** The names of every run saved to disk, newest first. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static TArray<FString> GetSavedRecordings(UObject* WorldContextObject);

	/**
	 * Search the runs saved to disk, newest first. Fill in only the parts of the query you care about:
	 * a player id, a session id, a level, part of an event name. An empty query gives every run.
	 * Give a result's Name to Play Back From Disk to watch it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static TArray<FPlayerTrackRunInfo> FindSavedRuns(UObject* WorldContextObject, const FPlayerTrackQuery& Query);

	/** This player's id: a random id made once on this computer and kept, so all of a player's runs share it. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	static FString GetPlayerId();

	/** The id of this launch of the game. Every run made before the game is closed shares it. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static FString GetSessionId(UObject* WorldContextObject);

	/** Stop any playback that is running. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static void StopPlayback(UObject* WorldContextObject);

	/** The events recorded so far, oldest first. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static TArray<FPlayerTrackEvent> GetRecordedEvents(UObject* WorldContextObject);

	/** Save the recording to the project's Saved/PlayerTracker folder. FileName is a name such as "Run1"; empty uses the recording's own name. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static bool SaveRecording(UObject* WorldContextObject, const FString& FileName = TEXT(""));

	/** Load a saved recording in place of the current one, ready for Play Back. An empty FileName loads the newest. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static bool LoadRecording(UObject* WorldContextObject, const FString& FileName = TEXT(""));

	/** The tracker itself, for its settings and its Event Recorded event. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static UPlayerTracker* GetPlayerTracker(UObject* WorldContextObject);
};
