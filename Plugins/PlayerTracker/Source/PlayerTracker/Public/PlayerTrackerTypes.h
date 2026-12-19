/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "PlayerTrackerTypes.generated.h"

PLAYERTRACKER_API DECLARE_LOG_CATEGORY_EXTERN(LogPlayerTracker, Log, All);

/** Where the tracked actor was at one moment. */
USTRUCT(BlueprintType)
struct PLAYERTRACKER_API FPlayerTrackSample
{
	GENERATED_BODY()

	/** Seconds since tracking started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	float Time = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FRotator Rotation = FRotator::ZeroRotator;

	/** The level the actor was in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FName MapName;
};

/** Something that happened, stamped with when and where. */
USTRUCT(BlueprintType)
struct PLAYERTRACKER_API FPlayerTrackEvent
{
	GENERATED_BODY()

	/** Seconds since tracking started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	float Time = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FVector Location = FVector::ZeroVector;

	/** A short name, such as "Opened door". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString Name;

	/** Anything else worth saying, such as which door. May be empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString Details;

	/** The level it happened in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FName MapName;

	/** True for events the tracker adds itself, such as "Tracking started". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	bool bAutomatic = false;
};

struct FPlayerTrackRecording;

/** A short description of a saved run, without its path and events. Used for lists and searches. */
USTRUCT(BlueprintType)
struct PLAYERTRACKER_API FPlayerTrackRunInfo
{
	GENERATED_BODY()

	/** The name to give Play Back From Disk. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString RunId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString SessionId;

	/** The name given to the session on Start Tracking. May be empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString SessionName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString PlayerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString PlayerName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FDateTime StartedAt;

	/** How long the run lasted, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	float Duration = 0.f;

	/** The levels the run went through. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	TArray<FName> MapNames;

	/** How many events were recorded, not counting the automatic ones. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	int32 EventCount = 0;
};

/**
 * What to look for when searching saved runs. Leave a field empty to accept anything for it.
 * A run must match every field that is filled in.
 */
USTRUCT(BlueprintType)
struct PLAYERTRACKER_API FPlayerTrackQuery
{
	GENERATED_BODY()

	/** Only this player's runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString PlayerId;

	/** Only runs from this launch of the game. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString SessionId;

	/** Only runs from a session with this name, such as "Class 9B Tuesday". Capitals do not matter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString SessionName;

	/** Only the run with this id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString RunId;

	/** Only runs by a player with this name. Capitals do not matter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString PlayerName;

	/** Only runs that went through this level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FName MapName;

	/** Only runs with an event whose name contains this text, such as "key". Capitals do not matter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString EventName;

	bool Matches(const FPlayerTrackRecording& Recording) const;
};

/** Everything recorded in one tracking session: the path and the events. */
USTRUCT(BlueprintType)
struct PLAYERTRACKER_API FPlayerTrackRecording
{
	GENERATED_BODY()

	/** A name for this run, such as Level_1_2026-12-19_10-30-00. It is also its file name when saved. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString Name;

	/** A unique id for this run. No two runs share one, on any computer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString RunId;

	/** A unique id for one launch of the game. Every run made before the game is closed shares it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString SessionId;

	/** The name given to the session on Start Tracking, such as "Class 9B Tuesday". May be empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString SessionName;

	/** A unique id for the player. It is made once on each computer and kept, so all of a player's runs share it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString PlayerId;

	/** Who was playing. Empty unless you set Player Name on the tracker. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString PlayerName;

	/** The date and time tracking started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FDateTime StartedAt;

	/** The path, in time order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	TArray<FPlayerTrackSample> Samples;

	/** The events, in time order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	TArray<FPlayerTrackEvent> Events;

	/** How long tracking ran, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	float Duration = 0.f;

	/** The names of the levels this run went through, in the order they were first entered. */
	TArray<FName> GetMapNames() const;

	/** The short description of this run. */
	FPlayerTrackRunInfo GetInfo() const;

	/** Just the part recorded in one level. */
	FPlayerTrackRecording ForMap(FName MapName) const;

	/** The recording as text, and back again. */
	FString ToJson() const;
	bool FromJson(const FString& Json);

	/**
	 * Works out where the actor was at a time between two samples.
	 * Where two samples are more than MaxGap seconds apart (tracking was off, or the player was in another level)
	 * the actor waits at the earlier one instead of sliding between them.
	 * @return false if there are no samples.
	 */
	static bool GetTransformAtTime(const TArray<FPlayerTrackSample>& Samples, float Time, float MaxGap, FVector& OutLocation, FRotator& OutRotation);

	/** Seconds as minutes and seconds, for example 1:05. */
	static FString FormatTime(float Seconds);
};
