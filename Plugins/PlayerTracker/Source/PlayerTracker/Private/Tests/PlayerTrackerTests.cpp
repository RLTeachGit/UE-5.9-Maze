/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "PlayerTracker.h"
#include "PlayerTrackerLibrary.h"
#include "PlayerTrackerPlayback.h"
#include "PlayerTrackerStore.h"
#include "PlayerTrackerSubsystem.h"
#include "PlayerTrackerTypes.h"
#include "PlayerTrackerWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags TrackerTestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;

	FPlayerTrackSample MakeSample(float Time, const FVector& Location, FName MapName = TEXT("A"))
	{
		FPlayerTrackSample Sample;
		Sample.Time = Time;
		Sample.Location = Location;
		Sample.MapName = MapName;
		return Sample;
	}

	/** An actor that can be moved about. A plain actor has no root component, so it would stay at the origin. */
	AActor* SpawnMovable(UWorld* World)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		return Actor;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerPathTest, "PlayerTracker.Path", TrackerTestFlags)
bool FPlayerTrackerPathTest::RunTest(const FString&)
{
	TArray<FPlayerTrackSample> Samples;
	FVector Location;
	FRotator Rotation;
	TestFalse(TEXT("No samples gives no position"), FPlayerTrackRecording::GetTransformAtTime(Samples, 1.f, 1.f, Location, Rotation));

	Samples.Add(MakeSample(1.f, FVector(0, 0, 0)));
	Samples.Add(MakeSample(2.f, FVector(100, 0, 0)));
	Samples.Add(MakeSample(10.f, FVector(100, 500, 0)));   // A long gap: tracking was off.
	Samples.Add(MakeSample(11.f, FVector(100, 600, 0)));

	FPlayerTrackRecording::GetTransformAtTime(Samples, 0.f, 1.5f, Location, Rotation);
	TestTrue(TEXT("Before the start is the first sample"), Location.Equals(FVector(0, 0, 0)));
	FPlayerTrackRecording::GetTransformAtTime(Samples, 1.5f, 1.5f, Location, Rotation);
	TestTrue(TEXT("Half way between two samples"), Location.Equals(FVector(50, 0, 0), 0.01));
	FPlayerTrackRecording::GetTransformAtTime(Samples, 6.f, 1.5f, Location, Rotation);
	TestTrue(TEXT("Waits across a gap instead of sliding"), Location.Equals(FVector(100, 0, 0), 0.01));
	FPlayerTrackRecording::GetTransformAtTime(Samples, 10.5f, 1.5f, Location, Rotation);
	TestTrue(TEXT("Carries on after the gap"), Location.Equals(FVector(100, 550, 0), 0.01));
	FPlayerTrackRecording::GetTransformAtTime(Samples, 99.f, 1.5f, Location, Rotation);
	TestTrue(TEXT("After the end is the last sample"), Location.Equals(FVector(100, 600, 0)));

	TestEqual(TEXT("Time as text"), FPlayerTrackRecording::FormatTime(65.4f), FString(TEXT("1:05")));

	FPlayerTrackEvent Event;
	Event.Time = 3.f;
	Event.Name = TEXT("Opened door");
	Event.Details = TEXT("North door");
	TestEqual(TEXT("Event as a line"), UPlayerTrackerWidget::DescribeEvent(Event), FString(TEXT("0:03  Opened door: North door")));
	TestEqual(TEXT("Long lines are cut"), UPlayerTrackerWidget::DescribeEvent(Event, 12), FString(TEXT("0:03  Ope...")));

	// Saving as text and reading back keeps everything.
	FPlayerTrackRecording Recording;
	Recording.Samples = Samples;
	Recording.Events.Add(Event);
	Recording.Duration = 11.f;
	FPlayerTrackRecording Loaded;
	TestTrue(TEXT("Reads its own text"), Loaded.FromJson(Recording.ToJson()));
	TestEqual(TEXT("Samples kept"), Loaded.Samples.Num(), 4);
	TestTrue(TEXT("Sample place kept"), Loaded.Samples.Num() == 4 && Loaded.Samples[3].Location.Equals(FVector(100, 600, 0)));
	TestTrue(TEXT("Sample level kept"), Loaded.Samples.Num() == 4 && Loaded.Samples[0].MapName == FName(TEXT("A")));
	TestTrue(TEXT("Event kept"), Loaded.Events.Num() == 1 && Loaded.Events[0].Name == TEXT("Opened door") && Loaded.Events[0].Details == TEXT("North door"));
	TestFalse(TEXT("Rubbish is refused"), Loaded.FromJson(TEXT("not a recording")));
	TestEqual(TEXT("A failed read changes nothing"), Loaded.Samples.Num(), 4);

	Recording.Samples.Add(MakeSample(12.f, FVector(1, 2, 3), TEXT("B")));
	TestEqual(TEXT("Only one level's samples"), Recording.ForMap(TEXT("B")).Samples.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerRecordTest, "PlayerTracker.Record", TrackerTestFlags)
bool FPlayerTrackerRecordTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	AActor* Walker = SpawnMovable(World);
	AActor* Door = SpawnMovable(World);
	Door->SetActorLocation(FVector(500, 500, 0));

	// Keep this test's files in a folder of their own.
	UPlayerTrackerFileStore* Files = NewObject<UPlayerTrackerFileStore>();
	Files->Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PlayerTracker"), TEXT("AutomationTest"));
	IFileManager::Get().DeleteDirectory(*Files->Directory, false, true);

	UPlayerTracker* Tracker = NewObject<UPlayerTracker>();
	Tracker->SetStore(Files);
	Tracker->SampleInterval = 0.1f;
	TestFalse(TEXT("Not tracking to begin with"), Tracker->IsTracking());
	TestEqual(TEXT("Nothing saved to begin with"), Tracker->GetSavedRecordings().Num(), 0);

	Tracker->Advance(1.f, World);
	TestEqual(TEXT("Nothing is recorded before Start Tracking"), Tracker->GetRecording().Samples.Num(), 0);

	Tracker->StartTracking(Walker);
	TestTrue(TEXT("Tracking"), Tracker->IsTracking());
	TestEqual(TEXT("A sample is taken straight away"), Tracker->GetRecording().Samples.Num(), 1);
	TestEqual(TEXT("Tracking started is noted"), Tracker->GetEvents().Num(), 1);
	TestTrue(TEXT("and marked as automatic"), Tracker->GetEvents().Num() == 1 && Tracker->GetEvents()[0].bAutomatic);

	// Walk 100 units a second along X for two seconds, in steps of a twentieth of a second.
	for (int32 Step = 1; Step <= 40; ++Step)
	{
		Walker->SetActorLocation(FVector(Step * 5.0, 0, 0));
		Tracker->Advance(0.05f, World);
		if (Step == 20)
		{
			Tracker->RecordEvent(TEXT("Found key"), TEXT("Gold"));
		}
		if (Step == 30)
		{
			Tracker->RecordEvent(TEXT("Opened door"), TEXT(""), Door);
		}
	}

	const FPlayerTrackRecording& Recording = Tracker->GetRecording();
	TestTrue(TEXT("Two seconds have passed"), FMath::IsNearlyEqual(Tracker->GetElapsedTime(), 2.f, 0.001f));
	TestEqual(TEXT("A sample every tenth of a second"), Recording.Samples.Num(), 21);
	TestTrue(TEXT("Samples are in time order"), Recording.Samples.Num() == 21 && Recording.Samples[10].Time < Recording.Samples[11].Time);
	TestTrue(TEXT("The last sample is where the walker is"), Recording.Samples.Num() == 21 && Recording.Samples.Last().Location.Equals(FVector(200, 0, 0), 0.01));

	TestEqual(TEXT("Three events"), Recording.Events.Num(), 3);
	if (Recording.Events.Num() == 3)
	{
		const FPlayerTrackEvent& Key = Recording.Events[1];
		TestEqual(TEXT("Event name"), Key.Name, FString(TEXT("Found key")));
		TestEqual(TEXT("Event details"), Key.Details, FString(TEXT("Gold")));
		TestTrue(TEXT("Event is stamped with the time"), FMath::IsNearlyEqual(Key.Time, 1.f, 0.001f));
		TestTrue(TEXT("Event is stamped with where the walker was"), Key.Location.Equals(FVector(100, 0, 0), 0.01));
		TestFalse(TEXT("Your own events are not automatic"), Key.bAutomatic);
		TestTrue(TEXT("An event at an actor uses that actor's place"), Recording.Events[2].Location.Equals(FVector(500, 500, 0), 0.01));
		TestTrue(TEXT("and its time"), FMath::IsNearlyEqual(Recording.Events[2].Time, 1.5f, 0.001f));
	}

	Tracker->StopTracking();
	TestFalse(TEXT("Stopped"), Tracker->IsTracking());
	const int32 SamplesWhenStopped = Tracker->GetRecording().Samples.Num();
	TestEqual(TEXT("Tracking stopped is noted"), Tracker->GetEvents().Num(), 4);
	Walker->SetActorLocation(FVector(999, 0, 0));
	Tracker->Advance(1.f, World);
	TestEqual(TEXT("Nothing more is recorded after Stop Tracking"), Tracker->GetRecording().Samples.Num(), SamplesWhenStopped);

	// Save to a file and load it back.
	const FString FileName = TEXT("PlayerTrackerAutomationTest");
	TestTrue(TEXT("Saved"), Tracker->SaveToFile(FileName));
	UPlayerTracker* Other = NewObject<UPlayerTracker>();
	Other->SetStore(Files);
	TestTrue(TEXT("Loaded"), Other->LoadFromFile(FileName));
	TestEqual(TEXT("Loaded samples"), Other->GetRecording().Samples.Num(), SamplesWhenStopped);
	TestEqual(TEXT("Loaded events"), Other->GetEvents().Num(), 4);
	TestTrue(TEXT("The run has a name"), !Other->GetRecording().Name.IsEmpty());
	AddExpectedMessage(TEXT("Could not load a recording"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	TestFalse(TEXT("A missing file is reported"), Other->LoadFromFile(TEXT("PlayerTrackerNoSuchFile")));

	// Starting again clears the old recording unless told not to.
	Tracker->bRecordAutomaticEvents = false;
	Tracker->StartTracking(Walker, false);
	TestEqual(TEXT("Carrying on keeps the events"), Tracker->GetEvents().Num(), 4);
	Tracker->StartTracking(Walker);
	TestEqual(TEXT("Starting afresh clears the events"), Tracker->GetEvents().Num(), 0);
	TestEqual(TEXT("and the path"), Tracker->GetRecording().Samples.Num(), 1);

	// ---- Keeping a run on disk as it is played.
	IFileManager::Get().DeleteDirectory(*Files->Directory, false, true);
	Tracker->bRecordAutomaticEvents = true;
	Tracker->PlayerName = TEXT("Sam");
	Tracker->AutoSaveInterval = 1.f;
	Tracker->StartTracking(Walker, true, true);
	TestTrue(TEXT("Saving to disk"), Tracker->IsSavingToDisk());
	const FString RunName = Tracker->GetRecording().Name;
	TestTrue(TEXT("The run is named after the level and the time"), RunName.Contains(TEXT("_20")));
	TestEqual(TEXT("Nothing is written at once"), Tracker->GetSavedRecordings().Num(), 0);
	for (int32 Step = 1; Step <= 15; ++Step)
	{
		Walker->SetActorLocation(FVector(0, Step * 10.0, 0));
		Tracker->Advance(0.1f, World);
	}
	TestEqual(TEXT("Written while playing"), Tracker->GetSavedRecordings().Num(), 1);
	FPlayerTrackRecording Partial;
	TestTrue(TEXT("The part so far can be read"), Files->LoadRecording(RunName, Partial));
	TestTrue(TEXT("and holds about a second"), Partial.Samples.Num() >= 10 && Partial.Samples.Num() < 16);
	Tracker->RecordEvent(TEXT("Found key"), TEXT("Silver"));
	Tracker->StopTracking();
	TestFalse(TEXT("No longer saving"), Tracker->IsSavingToDisk());
	FPlayerTrackRecording Whole;
	TestTrue(TEXT("The whole run is written at Stop Tracking"), Files->LoadRecording(RunName, Whole));
	TestEqual(TEXT("with every sample"), Whole.Samples.Num(), Tracker->GetRecording().Samples.Num());
	TestEqual(TEXT("and every event"), Whole.Events.Num(), 3);
	TestEqual(TEXT("and who played"), Whole.PlayerName, FString(TEXT("Sam")));
	TestEqual(TEXT("and its name"), Whole.Name, RunName);
	TestTrue(TEXT("and when"), Whole.StartedAt == Tracker->GetRecording().StartedAt);
	TestEqual(TEXT("Still one file for the one run"), Tracker->GetSavedRecordings().Num(), 1);

	TestEqual(TEXT("A run id is a full id"), Whole.RunId.Len(), 36);
	TestTrue(TEXT("The file name ends with the start of the run id"), RunName.EndsWith(Whole.RunId.Left(8)));
	TestEqual(TEXT("The player id is kept"), Whole.PlayerId, UPlayerTracker::GetPlayerId());
	TestEqual(TEXT("The player id is a full id"), Whole.PlayerId.Len(), 36);
	TestEqual(TEXT("The session id is kept"), Whole.SessionId, Tracker->GetSessionId());

	// ---- Searching saved runs. Make a second run in the same session, and one from another session.
	Tracker->PlayerName = TEXT("Sam");
	Tracker->StartTracking(Walker, true, true);
	Tracker->Advance(0.5f, World);
	Tracker->RecordEvent(TEXT("Opened door"), TEXT(""));
	const FString SecondRunId = Tracker->GetRecording().RunId;
	Tracker->StopTracking();
	TestNotEqual(TEXT("Each run has its own id"), SecondRunId, Whole.RunId);
	TestEqual(TEXT("Runs in one session share its id"), Tracker->GetRecording().SessionId, Whole.SessionId);

	UPlayerTracker* Later = NewObject<UPlayerTracker>();
	Later->SetStore(Files);
	Later->PlayerName = TEXT("Alex");
	Later->StartTracking(Walker, true, true, TEXT("Class 9B: Tuesday"));
	Later->Advance(0.5f, World);
	Later->StopTracking();
	TestEqual(TEXT("Start Tracking names the session"), Later->SessionName, FString(TEXT("Class 9B: Tuesday")));
	TestEqual(TEXT("The name is kept in the run"), Later->GetRecording().SessionName, FString(TEXT("Class 9B: Tuesday")));
	TestTrue(TEXT("and starts its file name, made safe"), Later->GetRecording().Name.StartsWith(TEXT("Class_9B__Tuesday_")));
	FPlayerTrackRecording Named;
	TestTrue(TEXT("A named run reads back"), Files->LoadRecording(Later->GetRecording().Name, Named));
	TestEqual(TEXT("with its session name"), Named.SessionName, FString(TEXT("Class 9B: Tuesday")));
	TestTrue(TEXT("Runs before the name was given have none"), Whole.SessionName.IsEmpty());
	TestNotEqual(TEXT("Another launch has another session id"), Later->GetSessionId(), Tracker->GetSessionId());
	TestEqual(TEXT("but the same player id"), Later->GetRecording().PlayerId, Whole.PlayerId);

	FPlayerTrackQuery Query;
	TestEqual(TEXT("An empty query finds every run"), Tracker->FindSavedRuns(Query).Num(), 3);
	Query.SessionId = Tracker->GetSessionId();
	TestEqual(TEXT("Search by session"), Tracker->FindSavedRuns(Query).Num(), 2);
	Query.EventName = TEXT("KEY");
	const TArray<FPlayerTrackRunInfo> WithKey = Tracker->FindSavedRuns(Query);
	TestEqual(TEXT("Search by session and part of an event name"), WithKey.Num(), 1);
	if (WithKey.Num() == 1)
	{
		TestEqual(TEXT("The result names the run"), WithKey[0].Name, RunName);
		TestEqual(TEXT("and counts your events only"), WithKey[0].EventCount, 1);
		TestTrue(TEXT("and gives its length"), WithKey[0].Duration > 1.f);
		TestEqual(TEXT("and its level"), WithKey[0].MapNames.Num(), 1);
	}
	Query = FPlayerTrackQuery();
	Query.PlayerId = UPlayerTracker::GetPlayerId().ToUpper();
	TestEqual(TEXT("Search by player, capitals or not"), Tracker->FindSavedRuns(Query).Num(), 3);
	Query.PlayerName = TEXT("alex");
	TestEqual(TEXT("Search by player name"), Tracker->FindSavedRuns(Query).Num(), 1);
	Query = FPlayerTrackQuery();
	Query.SessionName = TEXT("class 9b: tuesday");
	const TArray<FPlayerTrackRunInfo> ByName = Tracker->FindSavedRuns(Query);
	TestEqual(TEXT("Search by session name, capitals or not"), ByName.Num(), 1);
	TestTrue(TEXT("The result gives the session name"), ByName.Num() == 1 && ByName[0].SessionName == TEXT("Class 9B: Tuesday"));
	Query = FPlayerTrackQuery();
	Query.RunId = SecondRunId;
	TestEqual(TEXT("Search by run"), Tracker->FindSavedRuns(Query).Num(), 1);
	Query = FPlayerTrackQuery();
	Query.MapName = TEXT("NoSuchLevel");
	TestEqual(TEXT("A level no run went through finds nothing"), Tracker->FindSavedRuns(Query).Num(), 0);
	Query.MapName = Whole.Samples.IsEmpty() ? NAME_None : Whole.Samples[0].MapName;
	TestEqual(TEXT("Search by level"), Tracker->FindSavedRuns(Query).Num(), 3);
	Query = FPlayerTrackQuery();
	Query.PlayerId = TEXT("00000000-0000-0000-0000-000000000000");
	TestEqual(TEXT("Another player's id finds nothing"), Tracker->FindSavedRuns(Query).Num(), 0);

	// Back to one saved run for the checks below.
	IFileManager::Get().Delete(*Files->GetFilePath(Tracker->GetRecording().Name));
	IFileManager::Get().Delete(*Files->GetFilePath(Later->GetRecording().Name));

	// A second run without the flag writes nothing.
	Tracker->StartTracking(Walker);
	Tracker->Advance(3.f, World);
	Tracker->StopTracking();
	TestEqual(TEXT("Without the flag nothing is written"), Tracker->GetSavedRecordings().Num(), 1);

	// Loading with no name gets the newest; a name outside the folder is kept inside it.
	UPlayerTracker* Reader = NewObject<UPlayerTracker>();
	Reader->SetStore(Files);
	TestTrue(TEXT("Load the newest"), Reader->LoadFromFile(FString()));
	TestEqual(TEXT("The newest is the saved run"), Reader->GetRecording().Name, RunName);
	TestTrue(TEXT("A name cannot leave the folder"), Files->GetFilePath(TEXT("../../Outside")).StartsWith(Files->Directory));
	IFileManager::Get().DeleteDirectory(*Files->Directory, false, true);
	TestFalse(TEXT("Nothing saved means nothing to load"), Reader->LoadFromFile(FString()));

	Tracker->bRecordAutomaticEvents = false;
	Tracker->StartTracking(Walker);

	// ---- Play it back.
	APlayerTrackerPlayback* Playback = World->SpawnActor<APlayerTrackerPlayback>();
	TestNotNull(TEXT("Playback spawned"), Playback);
	if (Playback)
	{
		Playback->Recording = Other->GetRecording();
		Playback->bCloseWhenFinished = false;
		Playback->View = EPlayerTrackerView::PlayerView;
		Playback->Play();
		TestTrue(TEXT("Playback covers the two seconds"), FMath::IsNearlyEqual(Playback->GetEndTime() - Playback->GetStartTime(), 2.f, 0.01f));
		TestEqual(TEXT("Tracking started is reached at once"), Playback->GetEventsReached().Num(), 1);

		Playback->AdvancePlayback(1.25f);
		TestTrue(TEXT("The ghost is where the walker was"), Playback->GetGhostLocation().Equals(FVector(125, 0, 0), 1.0));
		TestEqual(TEXT("The key has been reached, the door has not"), Playback->GetEventsReached().Num(), 2);

		Playback->PlaybackSpeed = 2.f;
		Playback->AdvancePlayback(0.2f);
		TestTrue(TEXT("Twice the speed covers twice the time"), FMath::IsNearlyEqual(Playback->GetPlaybackTime(), 1.65f, 0.001f));
		TestEqual(TEXT("The door has been reached"), Playback->GetEventsReached().Num(), 3);

		Playback->SetPaused(true);
		Playback->AdvancePlayback(5.f);
		TestTrue(TEXT("Paused playback stays put"), FMath::IsNearlyEqual(Playback->GetPlaybackTime(), 1.65f, 0.001f));
		Playback->SetPaused(false);

		Playback->SetPlaybackTime(0.5f);
		TestTrue(TEXT("Jumping back moves the ghost"), Playback->GetGhostLocation().Equals(FVector(50, 0, 0), 1.0));
		TestEqual(TEXT("and un-reaches later events"), Playback->GetEventsReached().Num(), 1);

		Playback->AdvancePlayback(10.f);
		TestTrue(TEXT("Finished at the end"), Playback->IsFinished());
		TestTrue(TEXT("The ghost stops at the last place"), Playback->GetGhostLocation().Equals(FVector(200, 0, 0), 1.0));
		TestEqual(TEXT("Every event has been reached"), Playback->GetEventsReached().Num(), 4);

		Playback->bShowAutomaticEvents = false;
		Playback->Play();
		Playback->AdvancePlayback(10.f);
		TestEqual(TEXT("Automatic events can be left out"), Playback->GetEventsReached().Num(), 2);

		Playback->bCloseWhenFinished = true;
		Playback->CloseDelay = 1.f;
		Playback->AdvancePlayback(2.f);
		TestTrue(TEXT("Closes itself after the delay"), !IsValid(Playback) || Playback->IsActorBeingDestroyed());
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerCommandsTest, "PlayerTracker.Commands", TrackerTestFlags)
bool FPlayerTrackerCommandsTest::RunTest(const FString&)
{
	// Every command the README and the guide tell students to type must exist.
	for (const TCHAR* Name : { TEXT("Tracker.Start"), TEXT("Tracker.Stop"), TEXT("Tracker.Play"), TEXT("Tracker.Event"),
		TEXT("Tracker.PlayFile"), TEXT("Tracker.List"), TEXT("Tracker.Id") })
	{
		TestNotNull(*FString::Printf(TEXT("The console command %s exists"), Name), IConsoleManager::Get().FindConsoleObject(Name));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerNodesTest, "PlayerTracker.Nodes", TrackerTestFlags)
bool FPlayerTrackerNodesTest::RunTest(const FString&)
{
	// The nodes need a running game, so make a small one.
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	GameInstance->InitializeStandalone();
	UWorld* World = GameInstance->GetWorld();
	TestNotNull(TEXT("Game world"), World);
	UPlayerTrackerSubsystem* Subsystem = GameInstance->GetSubsystem<UPlayerTrackerSubsystem>();
	TestNotNull(TEXT("The game has a tracker"), Subsystem);
	if (World && Subsystem)
	{
		AActor* Walker = SpawnMovable(World);
		TestNotNull(TEXT("Get Player Tracker"), UPlayerTrackerLibrary::GetPlayerTracker(Walker));
		TestFalse(TEXT("Is Tracking before starting"), UPlayerTrackerLibrary::IsTracking(Walker));
		TestFalse(TEXT("The game leaves an idle tracker alone"), Subsystem->IsTickable());

		UPlayerTrackerLibrary::StartTracking(Walker, Walker);
		TestTrue(TEXT("Start Tracking"), UPlayerTrackerLibrary::IsTracking(Walker));
		TestTrue(TEXT("The game moves a working tracker on"), Subsystem->IsTickable());
		for (int32 Step = 1; Step <= 20; ++Step)
		{
			Walker->SetActorLocation(FVector(Step * 10.0, 0, 0));
			Subsystem->Tick(0.1f);
		}
		UPlayerTrackerLibrary::RecordEvent(Walker, TEXT("Found key"), TEXT("Gold"));
		UPlayerTrackerLibrary::StopTracking(Walker);
		TestFalse(TEXT("Stop Tracking"), UPlayerTrackerLibrary::IsTracking(Walker));

		const TArray<FPlayerTrackEvent> Events = UPlayerTrackerLibrary::GetRecordedEvents(Walker);
		TestEqual(TEXT("Started, key, stopped"), Events.Num(), 3);
		TestTrue(TEXT("Record Event stamps time and place"), Events.Num() == 3 && FMath::IsNearlyEqual(Events[1].Time, 2.f, 0.01f)
			&& Events[1].Location.Equals(FVector(200, 0, 0), 0.01));

		APlayerTrackerPlayback* Playback = UPlayerTrackerLibrary::PlayBack(Walker, 2.f, EPlayerTrackerView::TopDown);
		TestNotNull(TEXT("Play Back"), Playback);
		if (Playback)
		{
			TestTrue(TEXT("Play Back uses the speed given"), FMath::IsNearlyEqual(Playback->PlaybackSpeed, 2.f));
			Playback->AdvancePlayback(0.5f);
			TestTrue(TEXT("The ghost follows the recorded path"), Playback->GetGhostLocation().Equals(FVector(100, 0, 0), 1.0));
		}
		APlayerTrackerPlayback* Second = UPlayerTrackerLibrary::PlayBack(Walker);
		int32 Running = 0;
		for (TActorIterator<APlayerTrackerPlayback> It(World); It; ++It)
		{
			Running += IsValid(*It) && !It->IsActorBeingDestroyed() ? 1 : 0;
		}
		TestEqual(TEXT("A new Play Back replaces the old one"), Running, 1);
		TestNotNull(TEXT("Second playback"), Second);
		UPlayerTrackerLibrary::StopPlayback(Walker);
		Running = 0;
		for (TActorIterator<APlayerTrackerPlayback> It(World); It; ++It)
		{
			Running += IsValid(*It) && !It->IsActorBeingDestroyed() ? 1 : 0;
		}
		TestEqual(TEXT("Stop Playback"), Running, 0);
	}

	GameInstance->Shutdown();
	if (World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	return true;
}

#endif
