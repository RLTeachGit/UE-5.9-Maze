/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerLibrary.h"
#include "PlayerTracker.h"
#include "PlayerTrackerStore.h"
#include "PlayerTrackerSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerLibrary)

namespace
{
	UWorld* FindWorld(const UObject* WorldContextObject)
	{
		return GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	}
}

// Console commands, for trying the tracker without any Blueprint: press ` in game and type one.
static FAutoConsoleCommandWithWorldAndArgs GTrackerStartCommand(TEXT("Tracker.Start"),
	TEXT("Start tracking the player. Add the word save to keep the run on disk, then a name for the session if you want one: Tracker.Start save Class 9B Tuesday"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		TArray<FString> NameWords = Args;
		const bool bSave = NameWords.Num() > 0 && NameWords[0].Equals(TEXT("save"), ESearchCase::IgnoreCase);
		if (bSave)
		{
			NameWords.RemoveAt(0);
		}
		UPlayerTrackerLibrary::StartTracking(World, nullptr, bSave, FString::Join(NameWords, TEXT(" ")));
	}));
static FAutoConsoleCommandWithWorld GTrackerStopCommand(TEXT("Tracker.Stop"), TEXT("Stop tracking."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		UPlayerTrackerLibrary::StopTracking(World);
	}));
static FAutoConsoleCommandWithWorld GTrackerPlayCommand(TEXT("Tracker.Play"), TEXT("Play back what has been recorded. Stops tracking first."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		UPlayerTrackerLibrary::PlayBack(World);
	}));
static FAutoConsoleCommandWithWorldAndArgs GTrackerEventCommand(TEXT("Tracker.Event"),
	TEXT("Record an event where the player is: Tracker.Event Found key"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.IsEmpty())
		{
			UE_LOG(LogPlayerTracker, Warning, TEXT("Tracker.Event needs a name, for example: Tracker.Event Found key"));
			return;
		}
		UPlayerTrackerLibrary::RecordEvent(World, FString::Join(Args, TEXT(" ")), FString(), nullptr);
	}));
static FAutoConsoleCommandWithWorldAndArgs GTrackerPlayFileCommand(TEXT("Tracker.PlayFile"),
	TEXT("Play back a run saved to disk. With no name it plays the newest: Tracker.PlayFile Level_1_2026-12-19_10-30-00"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UPlayerTrackerLibrary::PlayBackFromDisk(World, Args.IsEmpty() ? FString() : Args[0]);
	}));
static FAutoConsoleCommandWithWorldAndArgs GTrackerListCommand(TEXT("Tracker.List"),
	TEXT("List the runs saved to disk in the Output Log, newest first. Narrow it with player=, session=, name=, map= or event=, for example: Tracker.List event=key. In name= use _ for a space."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		FPlayerTrackQuery Query;
		for (const FString& Arg : Args)
		{
			FString Key, Value;
			if (Arg.Split(TEXT("="), &Key, &Value))
			{
				if (Key.Equals(TEXT("player"), ESearchCase::IgnoreCase)) { Query.PlayerId = Value; }
				else if (Key.Equals(TEXT("session"), ESearchCase::IgnoreCase)) { Query.SessionId = Value; }
				else if (Key.Equals(TEXT("name"), ESearchCase::IgnoreCase)) { Query.SessionName = Value.Replace(TEXT("_"), TEXT(" ")); }
				else if (Key.Equals(TEXT("map"), ESearchCase::IgnoreCase)) { Query.MapName = FName(*Value); }
				else if (Key.Equals(TEXT("event"), ESearchCase::IgnoreCase)) { Query.EventName = Value; }
			}
		}
		const TArray<FPlayerTrackRunInfo> Runs = UPlayerTrackerLibrary::FindSavedRuns(World, Query);
		UE_LOG(LogPlayerTracker, Display, TEXT("%d saved run(s)"), Runs.Num());
		for (const FPlayerTrackRunInfo& Run : Runs)
		{
			UE_LOG(LogPlayerTracker, Display, TEXT("  %s  %s  %d event(s)  player %s  session %s %s"), *Run.Name,
				*FPlayerTrackRecording::FormatTime(Run.Duration), Run.EventCount, *Run.PlayerId, *Run.SessionId, *Run.SessionName);
		}
	}));
static FAutoConsoleCommandWithWorld GTrackerIdCommand(TEXT("Tracker.Id"), TEXT("Show this player's id and this session's id in the Output Log."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		UE_LOG(LogPlayerTracker, Display, TEXT("Player id   %s"), *UPlayerTrackerLibrary::GetPlayerId());
		UE_LOG(LogPlayerTracker, Display, TEXT("Session id  %s"), *UPlayerTrackerLibrary::GetSessionId(World));
	}));

UPlayerTracker* UPlayerTrackerLibrary::GetPlayerTracker(UObject* WorldContextObject)
{
	const UWorld* World = FindWorld(WorldContextObject);
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UPlayerTrackerSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UPlayerTrackerSubsystem>() : nullptr;
	return Subsystem ? Subsystem->GetTracker() : nullptr;
}

void UPlayerTrackerLibrary::StartTracking(UObject* WorldContextObject, AActor* Actor, bool bSaveToDisk, const FString& SessionName, bool bClearRecording)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	if (!Tracker)
	{
		return;
	}
	if (!Actor)
	{
		const UWorld* World = FindWorld(WorldContextObject);
		const APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		Actor = PlayerController ? PlayerController->GetPawn() : nullptr;
	}
	// With no pawn yet the tracker waits for the player to get one.
	Tracker->StartTracking(Actor, bClearRecording, bSaveToDisk, SessionName);
}

void UPlayerTrackerLibrary::StopTracking(UObject* WorldContextObject)
{
	if (UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject))
	{
		Tracker->StopTracking();
	}
}

bool UPlayerTrackerLibrary::IsTracking(UObject* WorldContextObject)
{
	const UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	return Tracker && Tracker->IsTracking();
}

void UPlayerTrackerLibrary::RecordEvent(UObject* WorldContextObject, const FString& Name, const FString& Details, AActor* Where)
{
	if (UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject))
	{
		Tracker->RecordEvent(Name, Details, Where);
	}
}

APlayerTrackerPlayback* UPlayerTrackerLibrary::PlayBack(UObject* WorldContextObject, float Speed, EPlayerTrackerView View)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	if (!Tracker)
	{
		return nullptr;
	}
	Tracker->StopTracking();
	return PlayBackWithClass(WorldContextObject, APlayerTrackerPlayback::StaticClass(), Tracker->GetRecording(), Speed, View);
}

APlayerTrackerPlayback* UPlayerTrackerLibrary::PlayBackWithClass(UObject* WorldContextObject, TSubclassOf<APlayerTrackerPlayback> PlaybackClass,
	const FPlayerTrackRecording& Recording, float Speed, EPlayerTrackerView View)
{
	UWorld* World = FindWorld(WorldContextObject);
	if (!World)
	{
		return nullptr;
	}
	StopPlayback(WorldContextObject);

	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APlayerTrackerPlayback* Playback = World->SpawnActor<APlayerTrackerPlayback>(
		PlaybackClass ? PlaybackClass.Get() : APlayerTrackerPlayback::StaticClass(), FTransform::Identity, Parameters);
	if (Playback)
	{
		Playback->Recording = Recording;
		Playback->PlaybackSpeed = FMath::Max(Speed, 0.05f);
		Playback->View = View;
		Playback->Play();
	}
	return Playback;
}

APlayerTrackerPlayback* UPlayerTrackerLibrary::PlayBackFromDisk(UObject* WorldContextObject, const FString& FileName, float Speed, EPlayerTrackerView View)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	if (!Tracker)
	{
		return nullptr;
	}
	// The run is read straight from disk, so whatever is being recorded now is left alone.
	FString Name = FileName;
	if (Name.IsEmpty())
	{
		const TArray<FString> Saved = Tracker->GetSavedRecordings();
		if (Saved.IsEmpty())
		{
			UE_LOG(LogPlayerTracker, Warning, TEXT("Play Back From Disk: no runs have been saved. Tick Save To Disk on Start Tracking."));
			return nullptr;
		}
		Name = Saved[0];
	}
	FPlayerTrackRecording Recording;
	if (!Tracker->GetStore()->LoadRecording(Name, Recording))
	{
		return nullptr;
	}
	return PlayBackWithClass(WorldContextObject, APlayerTrackerPlayback::StaticClass(), Recording, Speed, View);
}

TArray<FString> UPlayerTrackerLibrary::GetSavedRecordings(UObject* WorldContextObject)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	return Tracker ? Tracker->GetSavedRecordings() : TArray<FString>();
}

TArray<FPlayerTrackRunInfo> UPlayerTrackerLibrary::FindSavedRuns(UObject* WorldContextObject, const FPlayerTrackQuery& Query)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	return Tracker ? Tracker->FindSavedRuns(Query) : TArray<FPlayerTrackRunInfo>();
}

FString UPlayerTrackerLibrary::GetPlayerId()
{
	return UPlayerTracker::GetPlayerId();
}

FString UPlayerTrackerLibrary::GetSessionId(UObject* WorldContextObject)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	return Tracker ? Tracker->GetSessionId() : FString();
}

void UPlayerTrackerLibrary::StopPlayback(UObject* WorldContextObject)
{
	UWorld* World = FindWorld(WorldContextObject);
	if (!World)
	{
		return;
	}
	TArray<APlayerTrackerPlayback*> Running;
	for (TActorIterator<APlayerTrackerPlayback> It(World); It; ++It)
	{
		Running.Add(*It);
	}
	for (APlayerTrackerPlayback* Playback : Running)
	{
		Playback->StopPlayback();
	}
}

TArray<FPlayerTrackEvent> UPlayerTrackerLibrary::GetRecordedEvents(UObject* WorldContextObject)
{
	const UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	return Tracker ? Tracker->GetEvents() : TArray<FPlayerTrackEvent>();
}

bool UPlayerTrackerLibrary::SaveRecording(UObject* WorldContextObject, const FString& FileName)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	return Tracker && Tracker->SaveToFile(FileName);
}

bool UPlayerTrackerLibrary::LoadRecording(UObject* WorldContextObject, const FString& FileName)
{
	UPlayerTracker* Tracker = GetPlayerTracker(WorldContextObject);
	return Tracker && Tracker->LoadFromFile(FileName);
}
