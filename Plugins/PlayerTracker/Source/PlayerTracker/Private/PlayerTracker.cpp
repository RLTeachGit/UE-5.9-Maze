/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTracker.h"
#include "PlayerTrackerStore.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTracker)

namespace
{
	/** The text after tracker_area: in one of the actor's tags, or nothing. */
	FString ReadAreaTag(const AActor& Actor)
	{
		for (const FName& Tag : Actor.Tags)
		{
			const FString Text = Tag.ToString();
			if (Text.StartsWith(UPlayerTracker::AreaTagPrefix, ESearchCase::IgnoreCase))
			{
				return Text.RightChop(FCString::Strlen(UPlayerTracker::AreaTagPrefix));
			}
		}
		return FString();
	}

	/**
	 * The actor that says which area the world is showing. It is remembered, so asking many times a
	 * second costs next to nothing; a world with no such actor is only searched once a second.
	 */
	const AActor* FindAreaActorIn(const UWorld& World)
	{
		static TWeakObjectPtr<const UWorld> KnownWorld;
		static TWeakObjectPtr<const AActor> KnownActor;
		static double NextSearch = 0.0;

		const double Now = FPlatformTime::Seconds();
		if (KnownWorld.Get() != &World)
		{
			KnownWorld = &World;
			KnownActor.Reset();
			NextSearch = 0.0;
		}
		if (const AActor* Actor = KnownActor.Get())
		{
			if (!ReadAreaTag(*Actor).IsEmpty())
			{
				return Actor;
			}
			KnownActor.Reset();
			NextSearch = 0.0;
		}
		if (Now < NextSearch)
		{
			return nullptr;
		}
		NextSearch = Now + 1.0;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->Tags.Num() > 0 && !ReadAreaTag(**It).IsEmpty())
			{
				KnownActor = *It;
				return *It;
			}
		}
		return nullptr;
	}

	FString FindArea(const UWorld& World)
	{
		const AActor* Actor = FindAreaActorIn(World);
		return Actor ? ReadAreaTag(*Actor) : FString();
	}
}

const TCHAR* const UPlayerTracker::AreaTagPrefix = TEXT("tracker_area:");
const TCHAR* const UPlayerTracker::ShowAreaFunctionName = TEXT("ShowTrackerArea");

AActor* UPlayerTracker::FindAreaActor(const UWorld* World)
{
	return World ? const_cast<AActor*>(FindAreaActorIn(*World)) : nullptr;
}

void UPlayerTracker::SplitMapName(FName MapName, FString& OutLevel, FString& OutArea)
{
	const FString Whole = MapName.IsNone() ? FString() : MapName.ToString();
	if (!Whole.Split(TEXT(":"), &OutLevel, &OutArea))
	{
		OutLevel = Whole;
		OutArea.Reset();
	}
}

bool UPlayerTracker::CanShowAreas(const AActor* AreaActor)
{
	return AreaActor && AreaActor->FindFunction(ShowAreaFunctionName) != nullptr;
}

bool UPlayerTracker::ShowArea(AActor* AreaActor, const FString& Area)
{
	UFunction* Function = AreaActor ? AreaActor->FindFunction(ShowAreaFunctionName) : nullptr;
	if (!Function)
	{
		return false;
	}
	// The function may be written in C++ or in a Blueprint, so it is called by name: one text input,
	// and if it gives back a true or false, that is whether it could show the area.
	FStrProperty* Input = nullptr;
	FBoolProperty* Output = nullptr;
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		const bool bOut = It->HasAnyPropertyFlags(CPF_ReturnParm)
			|| (It->HasAnyPropertyFlags(CPF_OutParm) && !It->HasAnyPropertyFlags(CPF_ReferenceParm | CPF_ConstParm));
		if (bOut)
		{
			Output = Output ? Output : CastField<FBoolProperty>(*It);
		}
		else
		{
			Input = Input ? Input : CastField<FStrProperty>(*It);
		}
	}
	if (!Input)
	{
		UE_LOG(LogPlayerTracker, Warning, TEXT("%s: %s needs one text input, the name of the area to show."), *AreaActor->GetName(), ShowAreaFunctionName);
		return false;
	}

	uint8* Params = static_cast<uint8*>(FMemory_Alloca(FMath::Max<int32>(Function->ParmsSize, 1)));
	FMemory::Memzero(Params, Function->ParmsSize);
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->InitializeValue_InContainer(Params);
	}
	Input->SetPropertyValue_InContainer(Params, Area);
	AreaActor->ProcessEvent(Function, Params);
	const bool bShown = Output ? Output->GetPropertyValue_InContainer(Params) : true;
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->DestroyValue_InContainer(Params);
	}
	return bShown;
}

FName UPlayerTracker::GetMapName(const UWorld* World)
{
	if (!World)
	{
		return NAME_None;
	}
	// One map can show different layouts at different times. An actor tagged tracker_area:<name> says which
	// one is showing, and that name is added on, so each layout's path is kept apart like a level of its own.
	FString Name = UWorld::RemovePIEPrefix(World->GetMapName());
	const FString Area = FindArea(*World);
	if (!Area.IsEmpty())
	{
		Name += TEXT(":") + Area;
	}
	return FName(*Name);
}

void UPlayerTracker::StartTracking(AActor* Actor, bool bClearRecording, bool bSaveToDisk, const FString& NewSessionName)
{
	if (!NewSessionName.IsEmpty())
	{
		SessionName = NewSessionName;
	}
	if (bClearRecording)
	{
		ClearRecording();
	}
	const APawn* Pawn = Cast<APawn>(Actor);
	Tracked = Actor;
	bTrackPlayer = !Actor || (Pawn && Pawn->IsPlayerControlled());
	bTracking = true;
	bSaveWhileTracking = bSaveToDisk;
	LastSaveTime = Elapsed;
	SinceSample = 0.f;
	CurrentMap = Actor ? GetMapName(Actor->GetWorld()) : NAME_None;
	if (Recording.Name.IsEmpty())
	{
		// Named after the level and the time, so every run gets its own file.
		// Whole seconds only, so the time reads back from a saved file exactly as it was.
		Recording.StartedAt = FDateTime::FromUnixTimestamp(FDateTime::Now().ToUnixTimestamp());
		Recording.RunId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
		// The first part of the run id is on the end, so runs started in the same second on two computers do not clash.
		// A session name goes first, so a session's files sit together in the folder.
		const FString Prefix = SessionName.IsEmpty() ? FString() : FPaths::MakeValidFileName(SessionName, TEXT('_')).Replace(TEXT(" "), TEXT("_")) + TEXT("_");
		Recording.Name = Prefix + (CurrentMap.IsNone() ? FString(TEXT("Run")) : CurrentMap.ToString()) + TEXT("_")
			+ Recording.StartedAt.ToString(TEXT("%Y-%m-%d_%H-%M-%S")) + TEXT("_") + Recording.RunId.Left(8);
		Recording.SessionId = GetSessionId();
		Recording.PlayerId = GetPlayerId();
	}
	Recording.PlayerName = PlayerName;
	Recording.SessionName = SessionName;
	if (Actor)
	{
		AddSample(*Actor);
	}
	if (bRecordAutomaticEvents)
	{
		AddEvent(TEXT("Tracking started"), FString(), GetCurrentLocation(), CurrentMap, true);
	}
}

void UPlayerTracker::StopTracking()
{
	if (!bTracking)
	{
		return;
	}
	if (const AActor* Actor = Tracked.Get())
	{
		AddSample(*Actor);
	}
	if (bRecordAutomaticEvents)
	{
		AddEvent(TEXT("Tracking stopped"), FString(), GetCurrentLocation(), CurrentMap, true);
	}
	bTracking = false;
	if (bSaveWhileTracking)
	{
		bSaveWhileTracking = false;
		SaveToFile(FString());
	}
}

void UPlayerTracker::ClearRecording()
{
	Recording = FPlayerTrackRecording();
	Elapsed = 0.f;
	SinceSample = 0.f;
}

void UPlayerTracker::SetRecording(const FPlayerTrackRecording& NewRecording)
{
	Recording = NewRecording;
	Elapsed = Recording.Duration;
}

FVector UPlayerTracker::GetCurrentLocation() const
{
	if (const AActor* Actor = Tracked.Get())
	{
		return Actor->GetActorLocation();
	}
	return Recording.Samples.IsEmpty() ? FVector::ZeroVector : Recording.Samples.Last().Location;
}

void UPlayerTracker::AddSample(const AActor& Actor)
{
	FPlayerTrackSample& Sample = Recording.Samples.AddDefaulted_GetRef();
	Sample.Time = Elapsed;
	Sample.Location = Actor.GetActorLocation();
	Sample.Rotation = Actor.GetActorRotation();
	Sample.MapName = GetMapName(Actor.GetWorld());
	Recording.Duration = FMath::Max(Recording.Duration, Elapsed);
}

FPlayerTrackEvent UPlayerTracker::AddEvent(const FString& Name, const FString& Details, const FVector& Location, FName MapName, bool bAutomatic)
{
	FPlayerTrackEvent Event;
	Event.Time = Elapsed;
	Event.Location = Location;
	Event.Name = Name;
	Event.Details = Details;
	Event.MapName = MapName;
	Event.bAutomatic = bAutomatic;
	Recording.Events.Add(Event);
	Recording.Duration = FMath::Max(Recording.Duration, Elapsed);
	UE_LOG(LogPlayerTracker, Log, TEXT("%s  %s%s%s"), *FPlayerTrackRecording::FormatTime(Event.Time), *Name,
		Details.IsEmpty() ? TEXT("") : TEXT(": "), *Details);
	OnEventRecorded.Broadcast(Event);
	return Event;
}

FPlayerTrackEvent UPlayerTracker::RecordEvent(const FString& Name, const FString& Details, AActor* Where)
{
	const FName MapName = Where ? GetMapName(Where->GetWorld()) : CurrentMap;
	return AddEvent(Name, Details, Where ? Where->GetActorLocation() : GetCurrentLocation(), MapName, false);
}

FPlayerTrackEvent UPlayerTracker::RecordEventAtLocation(const FString& Name, const FString& Details, FVector Location)
{
	return AddEvent(Name, Details, Location, CurrentMap, false);
}

void UPlayerTracker::Advance(float DeltaSeconds, UWorld* World)
{
	if (!bTracking)
	{
		return;
	}
	if (!Tracked.IsValid() && bTrackPlayer && World)
	{
		// A new level makes a new pawn. Pick the player up again.
		const APlayerController* PlayerController = World->GetFirstPlayerController();
		Tracked = PlayerController ? PlayerController->GetPawn() : nullptr;
	}

	Elapsed += FMath::Max(DeltaSeconds, 0.f);
	Recording.Duration = FMath::Max(Recording.Duration, Elapsed);
	SinceSample += FMath::Max(DeltaSeconds, 0.f);

	const AActor* Actor = Tracked.Get();
	if (!Actor)
	{
		return;
	}

	bool bSampleNow = Recording.Samples.IsEmpty() || SinceSample >= SampleInterval - UE_KINDA_SMALL_NUMBER;
	const FName MapName = GetMapName(Actor->GetWorld());
	if (MapName != CurrentMap)
	{
		const bool bCameFromAnother = !CurrentMap.IsNone();
		CurrentMap = MapName;
		bSampleNow = true;
		if (bCameFromAnother && bRecordAutomaticEvents)
		{
			AddEvent(TEXT("Entered level"), MapName.ToString(), Actor->GetActorLocation(), MapName, true);
		}
	}
	if (bSampleNow)
	{
		AddSample(*Actor);
		SinceSample = 0.f;
	}
	if (bSaveWhileTracking && Elapsed - LastSaveTime >= AutoSaveInterval)
	{
		// Written as the run goes on, so it is not lost if the game is closed without Stop Tracking.
		LastSaveTime = Elapsed;
		GetStore()->SaveRecording(Recording.Name, Recording);
	}
}

FString UPlayerTracker::GetPlayerId()
{
	static FString Cached;
	if (Cached.IsEmpty() && GConfig)
	{
		const TCHAR* Section = TEXT("PlayerTracker");
		const TCHAR* Key = TEXT("PlayerId");
		GConfig->GetString(Section, Key, Cached, GGameUserSettingsIni);
		if (Cached.IsEmpty())
		{
			Cached = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
			GConfig->SetString(Section, Key, *Cached, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
	return Cached;
}

FString UPlayerTracker::GetSessionId()
{
	if (SessionId.IsEmpty())
	{
		SessionId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
	}
	return SessionId;
}

TArray<FPlayerTrackRunInfo> UPlayerTracker::FindSavedRuns(const FPlayerTrackQuery& Query)
{
	return GetStore()->FindRecordings(Query);
}

UPlayerTrackerStore* UPlayerTracker::GetStore()
{
	if (!Store)
	{
		Store = NewObject<UPlayerTrackerFileStore>(this);
	}
	return Store;
}

void UPlayerTracker::SetStore(UPlayerTrackerStore* NewStore)
{
	Store = NewStore;
}

bool UPlayerTracker::SaveToFile(const FString& FileName)
{
	const FString Name = FileName.IsEmpty() ? (Recording.Name.IsEmpty() ? FString(TEXT("Recording")) : Recording.Name) : FileName;
	LastSaveTime = Elapsed;
	if (!GetStore()->SaveRecording(Name, Recording))
	{
		return false;
	}
	UE_LOG(LogPlayerTracker, Log, TEXT("Saved the recording as %s"), *Name);
	return true;
}

bool UPlayerTracker::LoadFromFile(const FString& FileName)
{
	FString Name = FileName;
	if (Name.IsEmpty())
	{
		const TArray<FString> Saved = GetStore()->ListRecordings();
		if (Saved.IsEmpty())
		{
			UE_LOG(LogPlayerTracker, Warning, TEXT("Could not load a recording: none have been saved."));
			return false;
		}
		Name = Saved[0];
	}
	FPlayerTrackRecording Loaded;
	if (!GetStore()->LoadRecording(Name, Loaded))
	{
		return false;
	}
	// Loading must not write the old run to disk under the new one's name.
	bSaveWhileTracking = false;
	StopTracking();
	SetRecording(Loaded);
	return true;
}

TArray<FString> UPlayerTracker::GetSavedRecordings()
{
	return GetStore()->ListRecordings();
}
