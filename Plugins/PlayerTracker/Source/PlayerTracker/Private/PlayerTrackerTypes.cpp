/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerTypes.h"
#include "Algo/BinarySearch.h"
#include "JsonObjectConverter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerTypes)

DEFINE_LOG_CATEGORY(LogPlayerTracker);

TArray<FName> FPlayerTrackRecording::GetMapNames() const
{
	TArray<FName> Names;
	FName Last;
	for (const FPlayerTrackSample& Sample : Samples)
	{
		// Samples from one level come in long runs, so checking against the last one keeps this quick.
		if (Sample.MapName != Last)
		{
			Last = Sample.MapName;
			Names.AddUnique(Last);
		}
	}
	return Names;
}

FPlayerTrackRunInfo FPlayerTrackRecording::GetInfo() const
{
	FPlayerTrackRunInfo Info;
	Info.Name = Name;
	Info.RunId = RunId;
	Info.SessionId = SessionId;
	Info.SessionName = SessionName;
	Info.PlayerId = PlayerId;
	Info.PlayerName = PlayerName;
	Info.StartedAt = StartedAt;
	Info.Duration = Duration;
	Info.MapNames = GetMapNames();
	for (const FPlayerTrackEvent& Event : Events)
	{
		Info.EventCount += Event.bAutomatic ? 0 : 1;
	}
	return Info;
}

bool FPlayerTrackQuery::Matches(const FPlayerTrackRecording& Recording) const
{
	// Ids are compared without regard to capitals, as they are sometimes typed or pasted.
	if (!PlayerId.IsEmpty() && !Recording.PlayerId.Equals(PlayerId, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (!SessionId.IsEmpty() && !Recording.SessionId.Equals(SessionId, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (!SessionName.IsEmpty() && !Recording.SessionName.Equals(SessionName, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (!RunId.IsEmpty() && !Recording.RunId.Equals(RunId, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (!PlayerName.IsEmpty() && !Recording.PlayerName.Equals(PlayerName, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (!MapName.IsNone())
	{
		// A level's name may have an area after a colon, as in Level_1:Floor2. Either the whole name or
		// just the level's part finds it.
		const bool bFound = Recording.GetMapNames().ContainsByPredicate([this](const FName& Name)
		{
			if (Name == MapName)
			{
				return true;
			}
			FString Level, Area;
			return Name.ToString().Split(TEXT(":"), &Level, &Area) && FName(*Level) == MapName;
		});
		if (!bFound)
		{
			return false;
		}
	}
	if (!EventName.IsEmpty())
	{
		const bool bFound = Recording.Events.ContainsByPredicate([this](const FPlayerTrackEvent& Event)
		{
			return Event.Name.Contains(EventName, ESearchCase::IgnoreCase);
		});
		if (!bFound)
		{
			return false;
		}
	}
	return true;
}

FPlayerTrackRecording FPlayerTrackRecording::ForMap(FName MapName) const
{
	// The part is still the same run by the same player, so it keeps the run's name and ids.
	FPlayerTrackRecording Result;
	Result.Name = Name;
	Result.RunId = RunId;
	Result.SessionId = SessionId;
	Result.SessionName = SessionName;
	Result.PlayerId = PlayerId;
	Result.PlayerName = PlayerName;
	Result.StartedAt = StartedAt;
	Result.Duration = Duration;
	for (const FPlayerTrackSample& Sample : Samples)
	{
		if (Sample.MapName == MapName)
		{
			Result.Samples.Add(Sample);
		}
	}
	for (const FPlayerTrackEvent& Event : Events)
	{
		if (Event.MapName == MapName)
		{
			Result.Events.Add(Event);
		}
	}
	return Result;
}

FString FPlayerTrackRecording::ToJson() const
{
	FString Json;
	FJsonObjectConverter::UStructToJsonObjectString(*this, Json);
	return Json;
}

bool FPlayerTrackRecording::FromJson(const FString& Json)
{
	FPlayerTrackRecording Loaded;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Loaded))
	{
		return false;
	}
	*this = MoveTemp(Loaded);
	return true;
}

bool FPlayerTrackRecording::GetTransformAtTime(const TArray<FPlayerTrackSample>& Samples, float Time, float MaxGap, FVector& OutLocation, FRotator& OutRotation)
{
	if (Samples.IsEmpty())
	{
		return false;
	}
	if (Time <= Samples[0].Time)
	{
		OutLocation = Samples[0].Location;
		OutRotation = Samples[0].Rotation;
		return true;
	}
	if (Time >= Samples.Last().Time)
	{
		OutLocation = Samples.Last().Location;
		OutRotation = Samples.Last().Rotation;
		return true;
	}

	// The first sample later than Time. There is always one before it and it is always in range here.
	const int32 Next = Algo::UpperBoundBy(Samples, Time, [](const FPlayerTrackSample& Sample) { return Sample.Time; });
	const FPlayerTrackSample& A = Samples[Next - 1];
	const FPlayerTrackSample& B = Samples[Next];
	const float Span = B.Time - A.Time;
	if (Span <= UE_KINDA_SMALL_NUMBER || Span > MaxGap)
	{
		OutLocation = A.Location;
		OutRotation = A.Rotation;
		return true;
	}
	const float Alpha = (Time - A.Time) / Span;
	OutLocation = FMath::Lerp(A.Location, B.Location, static_cast<double>(Alpha));
	OutRotation = FQuat::Slerp(A.Rotation.Quaternion(), B.Rotation.Quaternion(), Alpha).Rotator();
	return true;
}

FString FPlayerTrackRecording::FormatTime(float Seconds)
{
	const int32 Whole = FMath::Max(FMath::FloorToInt32(Seconds), 0);
	return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
}
