/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "PlayerTrackerTestTypes.h"
#include "PlayerTracker.h"
#include "PlayerTrackerLibrary.h"
#include "PlayerTrackerPlayback.h"
#include "PlayerTrackerStore.h"
#include "PlayerTrackerSubsystem.h"
#include "PlayerTrackerTypes.h"
#include "PlayerTrackerWidget.h"
#include "PlayerTrackerStatusWidget.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerTestTypes)

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags MoreTrackerTestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;

	FPlayerTrackSample Sample(float Time, const FVector& Location, FName MapName)
	{
		FPlayerTrackSample Result;
		Result.Time = Time;
		Result.Location = Location;
		Result.MapName = MapName;
		return Result;
	}

	FPlayerTrackEvent Event(float Time, const FString& Name, FName MapName, bool bAutomatic = false, const FString& Details = FString())
	{
		FPlayerTrackEvent Result;
		Result.Time = Time;
		Result.Name = Name;
		Result.Details = Details;
		Result.MapName = MapName;
		Result.bAutomatic = bAutomatic;
		return Result;
	}

	AActor* SpawnWithRoot(UWorld* World)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		return Actor;
	}

	/** A small running game, for the parts that need one. */
	struct FTestGame
	{
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
		UPlayerTrackerSubsystem* Subsystem = nullptr;

		FTestGame()
		{
			GameInstance = NewObject<UGameInstance>(GEngine);
			GameInstance->InitializeStandalone();
			World = GameInstance->GetWorld();
			Subsystem = GameInstance->GetSubsystem<UPlayerTrackerSubsystem>();
		}

		~FTestGame()
		{
			GameInstance->Shutdown();
			if (World)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
			}
		}

		int32 CountPlaybacks() const
		{
			int32 Running = 0;
			for (TActorIterator<APlayerTrackerPlayback> It(World); It; ++It)
			{
				Running += IsValid(*It) && !It->IsActorBeingDestroyed() ? 1 : 0;
			}
			return Running;
		}
	};
}

// ---------------------------------------------------------------------------------------------------------
// The plain data: times, levels, descriptions, searching and the JSON form.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerTypesTest, "PlayerTracker.Types", MoreTrackerTestFlags)
bool FPlayerTrackerTypesTest::RunTest(const FString&)
{
	TestEqual(TEXT("Zero"), FPlayerTrackRecording::FormatTime(0.f), FString(TEXT("0:00")));
	TestEqual(TEXT("Seconds are not rounded up"), FPlayerTrackRecording::FormatTime(59.9f), FString(TEXT("0:59")));
	TestEqual(TEXT("Minutes"), FPlayerTrackRecording::FormatTime(75.f), FString(TEXT("1:15")));
	TestEqual(TEXT("Over an hour stays in minutes"), FPlayerTrackRecording::FormatTime(3725.f), FString(TEXT("62:05")));
	TestEqual(TEXT("A negative time shows as zero"), FPlayerTrackRecording::FormatTime(-5.f), FString(TEXT("0:00")));

	FPlayerTrackRecording Run;
	Run.Name = TEXT("Run");
	Run.RunId = TEXT("run-1");
	Run.SessionId = TEXT("session-1");
	Run.SessionName = TEXT("Playtest 3");
	Run.PlayerId = TEXT("player-1");
	Run.PlayerName = TEXT("Sam");
	Run.StartedAt = FDateTime(2026, 12, 19, 10, 30, 0);
	Run.Duration = 12.5f;
	Run.Samples = { Sample(0.f, FVector(0, 0, 0), TEXT("A")), Sample(1.f, FVector(10, 0, 0), TEXT("A")),
		Sample(2.f, FVector(0, 0, 0), TEXT("B")), Sample(3.f, FVector(20, 0, 0), TEXT("A")) };
	Run.Samples[1].Rotation = FRotator(0.0, 90.0, 0.0);
	Run.Events = { Event(0.f, TEXT("Tracking started"), TEXT("A"), true), Event(1.f, TEXT("Found key"), TEXT("A"), false, TEXT("Gold")),
		Event(2.f, TEXT("Entered level"), TEXT("B"), true), Event(2.5f, TEXT("Opened door"), TEXT("B")) };

	// ---- Levels.
	const TArray<FName> Maps = Run.GetMapNames();
	TestEqual(TEXT("Each level is listed once"), Maps.Num(), 2);
	TestTrue(TEXT("in the order first entered"), Maps.Num() == 2 && Maps[0] == TEXT("A") && Maps[1] == TEXT("B"));
	TestEqual(TEXT("A run with no path has no levels"), FPlayerTrackRecording().GetMapNames().Num(), 0);

	const FPlayerTrackRecording InA = Run.ForMap(TEXT("A"));
	TestEqual(TEXT("For Map keeps that level's path"), InA.Samples.Num(), 3);
	TestEqual(TEXT("and that level's events"), InA.Events.Num(), 2);
	TestEqual(TEXT("and the run's details"), InA.RunId, Run.RunId);
	TestEqual(TEXT("A level never visited has no path"), Run.ForMap(TEXT("C")).Samples.Num(), 0);

	// ---- The short description.
	const FPlayerTrackRunInfo Info = Run.GetInfo();
	TestEqual(TEXT("Info name"), Info.Name, Run.Name);
	TestEqual(TEXT("Info run id"), Info.RunId, Run.RunId);
	TestEqual(TEXT("Info session id"), Info.SessionId, Run.SessionId);
	TestEqual(TEXT("Info session name"), Info.SessionName, Run.SessionName);
	TestEqual(TEXT("Info player id"), Info.PlayerId, Run.PlayerId);
	TestEqual(TEXT("Info player name"), Info.PlayerName, Run.PlayerName);
	TestEqual(TEXT("Info start"), Info.StartedAt, Run.StartedAt);
	TestEqual(TEXT("Info duration"), Info.Duration, Run.Duration);
	TestEqual(TEXT("Info levels"), Info.MapNames.Num(), 2);
	TestEqual(TEXT("Info counts only the events the game recorded itself"), Info.EventCount, 2);

	// ---- Searching.
	FPlayerTrackQuery Query;
	TestTrue(TEXT("An empty query matches"), Query.Matches(Run));
	Query.PlayerId = TEXT("PLAYER-1");
	TestTrue(TEXT("Player id, capitals or not"), Query.Matches(Run));
	Query.SessionId = TEXT("Session-1");
	Query.RunId = TEXT("RUN-1");
	Query.SessionName = TEXT("playtest 3");
	Query.PlayerName = TEXT("SAM");
	Query.MapName = TEXT("B");
	Query.EventName = TEXT("DOOR");
	TestTrue(TEXT("Every field at once"), Query.Matches(Run));
	Query.EventName = TEXT("lever");
	TestFalse(TEXT("One field that does not match is enough to miss"), Query.Matches(Run));
	Query = FPlayerTrackQuery();
	Query.PlayerId = TEXT("player-10");
	TestFalse(TEXT("An id must match in full"), Query.Matches(Run));
	Query = FPlayerTrackQuery();
	Query.SessionName = TEXT("Playtest");
	TestFalse(TEXT("A session name must match in full"), Query.Matches(Run));
	Query = FPlayerTrackQuery();
	Query.MapName = TEXT("C");
	TestFalse(TEXT("A level not visited"), Query.Matches(Run));
	Query = FPlayerTrackQuery();
	Query.EventName = TEXT("started");
	TestTrue(TEXT("Automatic events can be searched for too"), Query.Matches(Run));

	// ---- The JSON form, which is what is kept on disk and will be sent to a database.
	const FString Json = Run.ToJson();
	TestTrue(TEXT("The JSON holds the run id"), Json.Contains(TEXT("run-1")));
	TestTrue(TEXT("The JSON holds the session name"), Json.Contains(TEXT("Playtest 3")));
	FPlayerTrackRecording Back;
	TestTrue(TEXT("JSON reads back"), Back.FromJson(Json));
	TestEqual(TEXT("Run id survives"), Back.RunId, Run.RunId);
	TestEqual(TEXT("Session id survives"), Back.SessionId, Run.SessionId);
	TestEqual(TEXT("Session name survives"), Back.SessionName, Run.SessionName);
	TestEqual(TEXT("Player id survives"), Back.PlayerId, Run.PlayerId);
	TestEqual(TEXT("Player name survives"), Back.PlayerName, Run.PlayerName);
	TestEqual(TEXT("Start survives"), Back.StartedAt, Run.StartedAt);
	TestEqual(TEXT("Duration survives"), Back.Duration, Run.Duration);
	TestEqual(TEXT("Path survives"), Back.Samples.Num(), 4);
	TestEqual(TEXT("Events survive"), Back.Events.Num(), 4);
	if (Back.Samples.Num() == 4 && Back.Events.Num() == 4)
	{
		TestTrue(TEXT("Places survive"), Back.Samples[3].Location.Equals(FVector(20, 0, 0)));
		TestTrue(TEXT("Facing survives"), Back.Samples[1].Rotation.Equals(FRotator(0.0, 90.0, 0.0), 0.01));
		TestEqual(TEXT("Levels survive"), Back.Samples[2].MapName, FName(TEXT("B")));
		TestEqual(TEXT("Event names survive"), Back.Events[1].Name, FString(TEXT("Found key")));
		TestEqual(TEXT("Event details survive"), Back.Events[1].Details, FString(TEXT("Gold")));
		TestTrue(TEXT("Automatic stays automatic"), Back.Events[0].bAutomatic && !Back.Events[1].bAutomatic);
		TestEqual(TEXT("Event times survive"), Back.Events[3].Time, 2.5f);
	}
	TestEqual(TEXT("Saving twice gives the same text"), Back.ToJson(), Json);

	FPlayerTrackRecording Kept = Run;
	AddExpectedMessage(TEXT("JsonObjectStringToUStruct"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	TestFalse(TEXT("Text that is not JSON is refused"), Kept.FromJson(TEXT("this is not json")));
	TestEqual(TEXT("and leaves the recording as it was"), Kept.Samples.Num(), 4);
	TestFalse(TEXT("Empty text is refused"), Kept.FromJson(FString()));

	// ---- The line shown in the playback window.
	TestEqual(TEXT("Name only"), UPlayerTrackerWidget::DescribeEvent(Event(75.f, TEXT("Opened door"), TEXT("A"))), FString(TEXT("1:15  Opened door")));
	TestEqual(TEXT("Name and details"), UPlayerTrackerWidget::DescribeEvent(Run.Events[1]), FString(TEXT("0:01  Found key: Gold")));
	const FString Long = UPlayerTrackerWidget::DescribeEvent(Event(0.f, TEXT("A very long name indeed that goes on and on"), TEXT("A")), 20);
	TestEqual(TEXT("A long line is cut to fit"), Long.Len(), 20);
	TestTrue(TEXT("and ends with dots"), Long.EndsWith(TEXT("...")));
	TestFalse(TEXT("A length too short to cut to is ignored"),
		UPlayerTrackerWidget::DescribeEvent(Event(0.f, TEXT("Opened door"), TEXT("A")), 3).EndsWith(TEXT("...")));
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// The tracker's own functions that the first test does not reach.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerTrackerTest, "PlayerTracker.Tracker", MoreTrackerTestFlags)
bool FPlayerTrackerTrackerTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	AActor* Walker = SpawnWithRoot(World);
	UPlayerTrackerMemoryStore* Memory = NewObject<UPlayerTrackerMemoryStore>();
	UPlayerTracker* Tracker = NewObject<UPlayerTracker>();
	TestNotNull(TEXT("A tracker makes itself a store"), Tracker->GetStore());
	TestTrue(TEXT("which keeps files"), Tracker->GetStore() && Tracker->GetStore()->IsA<UPlayerTrackerFileStore>());
	Tracker->SetStore(Memory);
	TestTrue(TEXT("Set Store replaces it"), Tracker->GetStore() == Memory);

	UPlayerTrackerTestListener* Listener = NewObject<UPlayerTrackerTestListener>();
	Tracker->OnEventRecorded.AddDynamic(Listener, &UPlayerTrackerTestListener::HandleEvent);

	TestEqual(TEXT("The map name of no world is None"), UPlayerTracker::GetMapName(nullptr), FName(NAME_None));
	TestNull(TEXT("Nothing is tracked to begin with"), Tracker->GetTrackedActor());
	TestFalse(TEXT("Not saving to begin with"), Tracker->IsSavingToDisk());

	// ---- Events before tracking starts are still kept: a door can open before the player is ready.
	Tracker->RecordEventAtLocation(TEXT("Early"), TEXT(""), FVector(1, 2, 3));
	TestEqual(TEXT("An event before Start Tracking is kept"), Tracker->GetEvents().Num(), 1);
	TestEqual(TEXT("and reported"), Listener->Names.Num(), 1);

	// ---- Starting clears, tracks the actor given, and notes the start.
	Tracker->bRecordAutomaticEvents = false;
	Tracker->StartTracking(Walker);
	TestTrue(TEXT("Get Tracked Actor"), Tracker->GetTrackedActor() == Walker);
	TestEqual(TEXT("Start Tracking clears what was there"), Tracker->GetEvents().Num(), 0);
	TestEqual(TEXT("With automatic events off, nothing is noted"), Listener->Names.Num(), 1);
	TestFalse(TEXT("Not saving unless asked"), Tracker->IsSavingToDisk());

	Walker->SetActorLocation(FVector(100, 0, 0));
	Tracker->Advance(1.f, World);
	const FPlayerTrackEvent AtPlace = Tracker->RecordEventAtLocation(TEXT("Lever"), TEXT("Red"), FVector(7, 8, 9));
	TestTrue(TEXT("Record Event At Location uses the place given"), AtPlace.Location.Equals(FVector(7, 8, 9)));
	TestEqual(TEXT("and the time now"), AtPlace.Time, 1.f);
	TestFalse(TEXT("and is not automatic"), AtPlace.bAutomatic);
	TestEqual(TEXT("and keeps the details"), AtPlace.Details, FString(TEXT("Red")));
	const FPlayerTrackEvent AtWalker = Tracker->RecordEvent(TEXT("Here"));
	TestTrue(TEXT("Record Event with nowhere given uses where the tracked actor is"), AtWalker.Location.Equals(FVector(100, 0, 0)));
	TestEqual(TEXT("Every event is reported"), Listener->Names.Num(), 3);
	TestEqual(TEXT("by name"), Listener->Names.Last(), FString(TEXT("Here")));

	// ---- The sample interval.
	const int32 Before = Tracker->GetRecording().Samples.Num();
	Tracker->SampleInterval = 0.5f;
	Tracker->Advance(0.2f, World);
	Tracker->Advance(0.2f, World);
	TestEqual(TEXT("No sample before the interval is up"), Tracker->GetRecording().Samples.Num(), Before);
	Tracker->Advance(0.2f, World);
	TestEqual(TEXT("One sample once it is"), Tracker->GetRecording().Samples.Num(), Before + 1);
	Tracker->Advance(-5.f, World);
	TestEqual(TEXT("Time never runs backwards"), Tracker->GetElapsedTime(), 1.6f);

	Tracker->StopTracking();
	TestEqual(TEXT("With automatic events off, stopping notes nothing"), Tracker->GetEvents().Num(), 2);
	const int32 AfterStop = Tracker->GetRecording().Samples.Num();
	Tracker->StopTracking();
	TestEqual(TEXT("Stopping twice does nothing more"), Tracker->GetRecording().Samples.Num(), AfterStop);
	Tracker->Advance(1.f, World);
	TestEqual(TEXT("Nothing is recorded once stopped"), Tracker->GetRecording().Samples.Num(), AfterStop);
	TestEqual(TEXT("and the clock stops"), Tracker->GetElapsedTime(), 1.6f);

	// ---- Carrying on the same recording, as when the next level starts tracking again.
	const FString FirstRunId = Tracker->GetRecording().RunId;
	Tracker->bRecordAutomaticEvents = true;
	Tracker->StartTracking(Walker, false);
	TestEqual(TEXT("Carrying on keeps the run id"), Tracker->GetRecording().RunId, FirstRunId);
	TestEqual(TEXT("and the events, plus the new start"), Tracker->GetEvents().Num(), 3);
	TestEqual(TEXT("and the clock"), Tracker->GetElapsedTime(), 1.6f);
	Tracker->StopTracking();
	Tracker->StartTracking(Walker, true);
	TestNotEqual(TEXT("A fresh start gets a new run id"), Tracker->GetRecording().RunId, FirstRunId);
	TestEqual(TEXT("and a clock at zero"), Tracker->GetElapsedTime(), 0.f);
	Tracker->StopTracking();

	// ---- Set Recording and Clear Recording.
	FPlayerTrackRecording Given;
	Given.Name = TEXT("Given");
	Given.Duration = 42.f;
	Given.Samples = { Sample(0.f, FVector(5, 5, 5), TEXT("A")) };
	Given.Events = { Event(1.f, TEXT("One"), TEXT("A")) };
	Tracker->SetRecording(Given);
	TestEqual(TEXT("Set Recording replaces the recording"), Tracker->GetRecording().Name, FString(TEXT("Given")));
	TestEqual(TEXT("and the clock carries on from its end"), Tracker->GetElapsedTime(), 42.f);
	TestEqual(TEXT("Get Events gives its events"), Tracker->GetEvents().Num(), 1);
	const FPlayerTrackEvent StillThere = Tracker->RecordEvent(TEXT("After stopping"));
	TestTrue(TEXT("After stopping, an event still goes where the tracked actor is"), StillThere.Location.Equals(FVector(100, 0, 0)));
	// A tracker that has never tracked anything, given a recording, as after Load Recording in a new game.
	UPlayerTracker* Fresh = NewObject<UPlayerTracker>();
	Fresh->SetRecording(Given);
	const FPlayerTrackEvent Untracked = Fresh->RecordEvent(TEXT("Nobody tracked"));
	TestTrue(TEXT("With nothing tracked an event goes at the last place recorded"), Untracked.Location.Equals(FVector(5, 5, 5)));
	TestEqual(TEXT("and at the time the recording ended"), Untracked.Time, 42.f);
	TestTrue(TEXT("With nothing tracked and nothing recorded it goes at the origin"), NewObject<UPlayerTracker>()->RecordEvent(TEXT("Nowhere")).Location.IsZero());
	Tracker->ClearRecording();
	TestEqual(TEXT("Clear Recording empties the path"), Tracker->GetRecording().Samples.Num(), 0);
	TestEqual(TEXT("and the events"), Tracker->GetEvents().Num(), 0);
	TestEqual(TEXT("and the clock"), Tracker->GetElapsedTime(), 0.f);
	TestTrue(TEXT("and the name"), Tracker->GetRecording().Name.IsEmpty());

	// ---- The tracked actor going away must not break anything.
	Tracker->StartTracking(Walker);
	Walker->Destroy();
	Tracker->Advance(0.5f, World);
	const FPlayerTrackEvent Orphan = Tracker->RecordEvent(TEXT("After the actor went"));
	TestTrue(TEXT("An event after the tracked actor is destroyed uses the last place"), Orphan.Location.Equals(FVector(100, 0, 0)));
	Tracker->StopTracking();
	TestFalse(TEXT("Stops cleanly without its actor"), Tracker->IsTracking());

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// One map that shows different layouts at different times, as when a teleporter swaps the floor plan.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerAreasTest, "PlayerTracker.Areas", MoreTrackerTestFlags)
bool FPlayerTrackerAreasTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	const FString Level = UPlayerTracker::GetMapName(World).ToString();
	TestFalse(TEXT("With no area tag the name is just the level's"), Level.Contains(TEXT(":")));

	AActor* Rooms = SpawnWithRoot(World);
	Rooms->Tags.Add(TEXT("some_other_tag"));
	Rooms->Tags.Add(TEXT("tracker_area:Floor1"));
	AActor* Walker = SpawnWithRoot(World);
	// A world with no tag is only searched now and then, so this test's world is new to the tracker here.
	UWorld* Second = UWorld::CreateWorld(EWorldType::Game, false);
	UPlayerTracker::GetMapName(Second);
	Second->DestroyWorld(false);

	const FName Floor1(*(Level + TEXT(":Floor1")));
	const FName Floor2(*(Level + TEXT(":Floor2")));
	TestEqual(TEXT("An area tag is added to the level's name"), UPlayerTracker::GetMapName(World), Floor1);

	UPlayerTracker* Tracker = NewObject<UPlayerTracker>();
	Tracker->StartTracking(Walker);
	for (int32 Step = 1; Step <= 10; ++Step)
	{
		Walker->SetActorLocation(FVector(Step * 10.0, 0, 0));
		Tracker->Advance(0.1f, World);
	}
	Tracker->RecordEvent(TEXT("Found key"));

	// The teleporter: a new layout in the same map, and the player put at its start.
	Rooms->Tags.Remove(TEXT("tracker_area:Floor1"));
	Rooms->Tags.Add(TEXT("tracker_area:Floor2"));
	Walker->SetActorLocation(FVector(5000, 5000, 0));
	TestEqual(TEXT("Changing the tag changes the name"), UPlayerTracker::GetMapName(World), Floor2);
	for (int32 Step = 1; Step <= 10; ++Step)
	{
		Walker->SetActorLocation(FVector(5000.0 + Step * 10.0, 5000, 0));
		Tracker->Advance(0.1f, World);
	}
	Tracker->RecordEvent(TEXT("Opened door"));
	Tracker->StopTracking();

	const FPlayerTrackRecording& Run = Tracker->GetRecording();
	const TArray<FName> Maps = Run.GetMapNames();
	TestTrue(TEXT("The run went through both layouts, in order"), Maps.Num() == 2 && Maps[0] == Floor1 && Maps[1] == Floor2);
	const FPlayerTrackRecording First = Run.ForMap(Floor1);
	const FPlayerTrackRecording Last = Run.ForMap(Floor2);
	TestEqual(TEXT("Every sample is in one layout or the other"), First.Samples.Num() + Last.Samples.Num(), Run.Samples.Num());
	bool bFirstNear = true;
	for (const FPlayerTrackSample& Point : First.Samples)
	{
		bFirstNear &= Point.Location.X < 1000.0;
	}
	bool bLastFar = Last.Samples.Num() > 0;
	for (const FPlayerTrackSample& Point : Last.Samples)
	{
		bLastFar &= Point.Location.X > 4000.0;
	}
	TestTrue(TEXT("The first layout holds only what was walked there"), bFirstNear);
	TestTrue(TEXT("The second holds only what was walked after the change"), bLastFar);
	const bool bEntered = Run.Events.ContainsByPredicate([&](const FPlayerTrackEvent& Each)
	{
		return Each.bAutomatic && Each.Name == TEXT("Entered level") && Each.MapName == Floor2;
	});
	TestTrue(TEXT("Changing layout is noted like entering a level"), bEntered);
	TestTrue(TEXT("The key is filed under the first layout"), First.Events.ContainsByPredicate([](const FPlayerTrackEvent& Each) { return Each.Name == TEXT("Found key"); }));
	TestTrue(TEXT("The door under the second"), Last.Events.ContainsByPredicate([](const FPlayerTrackEvent& Each) { return Each.Name == TEXT("Opened door"); }));

	// Playback shows only the layout that is showing now, so no path is drawn through another layout's walls.
	APlayerTrackerPlayback* Playback = World->SpawnActor<APlayerTrackerPlayback>();
	if (Playback)
	{
		Playback->Recording = Run;
		Playback->bShowWindow = false;
		Playback->View = EPlayerTrackerView::PlayerView;
		Playback->bCloseWhenFinished = false;
		Playback->Play();
		TestTrue(TEXT("Playback starts where the second layout's path starts"), Playback->GetGhostLocation().X > 4000.0);
		TestTrue(TEXT("and at the time it was entered"), Playback->GetStartTime() >= 1.f - 0.01f);
		Playback->AdvancePlayback(100.f);
		const UInstancedStaticMeshComponent* Trail = Playback->FindComponentByClass<UInstancedStaticMeshComponent>();
		bool bTrailStaysIn = Trail && Trail->GetInstanceCount() > 0;
		for (int32 Index = 0; Trail && Index < Trail->GetInstanceCount(); ++Index)
		{
			FTransform Piece;
			Trail->GetInstanceTransform(Index, Piece, true);
			bTrailStaysIn &= Piece.GetLocation().X > 4000.0;
		}
		TestTrue(TEXT("The trail stays in the layout that is showing"), bTrailStaysIn);
		const bool bOnlyDoor = !Playback->GetEventsReached().ContainsByPredicate([](const FPlayerTrackEvent& Each) { return Each.Name == TEXT("Found key"); });
		TestTrue(TEXT("and only its events are shown"), bOnlyDoor);
		Playback->StopPlayback();
	}

	// A level that can show each of its layouts again: playback goes through the whole run, changing layout as it goes.
	// An actor only answers a call by name once the world's actors have been started, as in any running game.
	if (!World->AreActorsInitialized())
	{
		World->InitializeActorsForPlay(FURL());
	}
	Rooms->Tags.Remove(TEXT("tracker_area:Floor2"));
	APlayerTrackerTestAreaHost* Host = World->SpawnActor<APlayerTrackerTestAreaHost>();
	Host->SetArea(TEXT("Floor2"));
	TestTrue(TEXT("The actor with the tag is found"), UPlayerTracker::FindAreaActor(World) == Host);
	TestTrue(TEXT("and can show areas"), UPlayerTracker::CanShowAreas(Host) && !UPlayerTracker::CanShowAreas(Rooms) && !UPlayerTracker::CanShowAreas(nullptr));
	TestFalse(TEXT("An actor without the function cannot be asked"), UPlayerTracker::ShowArea(Rooms, TEXT("Floor1")));
	FString LevelPart, AreaPart;
	UPlayerTracker::SplitMapName(Floor2, LevelPart, AreaPart);
	TestTrue(TEXT("A name splits into its level and its area"), LevelPart == Level && AreaPart == TEXT("Floor2"));
	UPlayerTracker::SplitMapName(FName(*Level), LevelPart, AreaPart);
	TestTrue(TEXT("A name with no area is all level"), LevelPart == Level && AreaPart.IsEmpty());

	const auto TrailSide = [](const APlayerTrackerPlayback* Of, bool& bAnyNear, bool& bAnyFar)
	{
		bAnyNear = bAnyFar = false;
		const UInstancedStaticMeshComponent* Trail = Of->FindComponentByClass<UInstancedStaticMeshComponent>();
		for (int32 Index = 0; Trail && Index < Trail->GetInstanceCount(); ++Index)
		{
			FTransform Piece;
			Trail->GetInstanceTransform(Index, Piece, true);
			(Piece.GetLocation().X > 4000.0 ? bAnyFar : bAnyNear) = true;
		}
	};
	APlayerTrackerPlayback* Whole = World->SpawnActor<APlayerTrackerPlayback>();
	if (Whole)
	{
		Whole->Recording = Run;
		Whole->bShowWindow = false;
		Whole->View = EPlayerTrackerView::PlayerView;
		Whole->bCloseWhenFinished = false;
		Whole->Play();
		bool bNear = false, bFar = false;
		TestTrue(TEXT("The whole run is played, from its start"), Whole->GetStartTime() < 0.2f && Whole->GetEndTime() > 1.9f);
		TestTrue(TEXT("The level is asked for the first layout"), Host->Asked.Num() == 1 && Host->Asked[0] == TEXT("Floor1") && Whole->GetShownArea() == Floor1);
		TestTrue(TEXT("The ghost starts in it"), Whole->GetGhostLocation().X < 1000.0);
		Whole->AdvancePlayback(0.6f);
		TrailSide(Whole, bNear, bFar);
		TestTrue(TEXT("The trail is drawn in the first layout"), bNear && !bFar && Host->Asked.Num() == 1);
		Whole->AdvancePlayback(0.9f);
		TestTrue(TEXT("When the ghost changes layout so does the level"), Host->Asked.Num() == 2 && Host->Asked[1] == TEXT("Floor2") && Whole->GetShownArea() == Floor2);
		TestTrue(TEXT("and the ghost is in the second"), Whole->GetGhostLocation().X > 4000.0);
		TrailSide(Whole, bNear, bFar);
		TestTrue(TEXT("The first layout's trail is not drawn in the second"), bFar && !bNear);
		Whole->SetPlaybackTime(0.5f);
		TrailSide(Whole, bNear, bFar);
		TestTrue(TEXT("Going back in time goes back a layout"), Host->Asked.Num() == 3 && Host->Asked[2] == TEXT("Floor1") && bNear && !bFar);
		Whole->AdvancePlayback(100.f);
		TestTrue(TEXT("At the end every event of the run has been shown"), Whole->IsFinished()
			&& Whole->GetEventsReached().ContainsByPredicate([](const FPlayerTrackEvent& Each) { return Each.Name == TEXT("Found key"); })
			&& Whole->GetEventsReached().ContainsByPredicate([](const FPlayerTrackEvent& Each) { return Each.Name == TEXT("Opened door"); }));
		Host->SetArea(TEXT("Floor1"));   // As if playback had been stopped while the first layout was showing.
		Host->ShowingBefore = TEXT("Floor2");
		Whole->StopPlayback();
		TestTrue(TEXT("Stopping asks the level to put things back"), Host->Asked.Num() > 0 && Host->Asked.Last().IsEmpty() && Host->Showing == TEXT("Floor2"));
		TestEqual(TEXT("so the level is as it was"), UPlayerTracker::GetMapName(World), Floor2);
	}
	// Switched off, it is as before: only the layout that is showing.
	APlayerTrackerPlayback* OnlyHere = World->SpawnActor<APlayerTrackerPlayback>();
	if (OnlyHere)
	{
		const int32 AskedBefore = Host->Asked.Num();
		OnlyHere->Recording = Run;
		OnlyHere->bShowWindow = false;
		OnlyHere->bFollowAreas = false;
		OnlyHere->View = EPlayerTrackerView::PlayerView;
		OnlyHere->bCloseWhenFinished = false;
		OnlyHere->Play();
		OnlyHere->AdvancePlayback(100.f);
		TestTrue(TEXT("With Follow Areas off only this layout's part plays"), OnlyHere->GetStartTime() >= 1.f - 0.01f && Host->Asked.Num() == AskedBefore);
		OnlyHere->StopPlayback();
		TestEqual(TEXT("and the level is never asked to change"), Host->Asked.Num(), AskedBefore);
	}
	// A layout the level does not know is played anyway, with a warning.
	AddExpectedMessage(TEXT("could not show the layout"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	FPlayerTrackRecording Odd = Run;
	for (FPlayerTrackSample& Point : Odd.Samples)
	{
		if (Point.MapName == Floor1)
		{
			Point.MapName = FName(*(Level + TEXT(":Unknown")));
		}
	}
	APlayerTrackerPlayback* Lost = World->SpawnActor<APlayerTrackerPlayback>();
	if (Lost)
	{
		Lost->Recording = Odd;
		Lost->bShowWindow = false;
		Lost->View = EPlayerTrackerView::PlayerView;
		Lost->bCloseWhenFinished = false;
		Lost->Play();
		Lost->AdvancePlayback(100.f);
		TestTrue(TEXT("A layout the level cannot show does not stop playback"), Lost->IsFinished());
		Lost->StopPlayback();
	}
	Host->Destroy();
	Rooms->Tags.Add(TEXT("tracker_area:Floor2"));

	// The pill that says what the tracker is doing.
	UPlayerTrackerStatusWidget* Pill = NewObject<UPlayerTrackerStatusWidget>(World);
	TestEqual(TEXT("The pill says Tracking at first"), Pill->Label, FString(TEXT("Tracking")));
	Pill->ShowPlayback();
	TestTrue(TEXT("For playback it says Playback, with a steady dot"), Pill->Label == TEXT("Playback") && !Pill->bBlink);
	const FLinearColor PlaybackDot = Pill->DotColor;
	Pill->ShowTracking();
	TestTrue(TEXT("For tracking it says Tracking, with a blinking dot of another colour"), Pill->Label == TEXT("Tracking") && Pill->bBlink && !Pill->DotColor.Equals(PlaybackDot));

	// Searching by level finds the run by the level's own name or by the full one.
	FPlayerTrackQuery Query;
	Query.MapName = FName(*Level);
	TestTrue(TEXT("Search by the level's name"), Query.Matches(Run));
	Query.MapName = Floor2;
	TestTrue(TEXT("Search by level and area"), Query.Matches(Run));
	Query.MapName = FName(*(Level + TEXT(":Floor3")));
	TestFalse(TEXT("An area never entered"), Query.Matches(Run));

	// Taking the tag away goes back to the plain name.
	Rooms->Tags.Remove(TEXT("tracker_area:Floor2"));
	TestEqual(TEXT("With the tag gone the name is the level's again"), UPlayerTracker::GetMapName(World).ToString(), Level);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// Stores: the file store's own functions, and a store that is not files at all.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerStoreTest, "PlayerTracker.Store", MoreTrackerTestFlags)
bool FPlayerTrackerStoreTest::RunTest(const FString&)
{
	IFileManager& FileManager = IFileManager::Get();

	// ---- The file store.
	UPlayerTrackerFileStore* Files = NewObject<UPlayerTrackerFileStore>();
	TestEqual(TEXT("With no folder set, files go in Saved/PlayerTracker"), Files->GetDirectory(),
		FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PlayerTracker")));
	Files->Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PlayerTracker"), TEXT("AutomationStoreTest"));
	FileManager.DeleteDirectory(*Files->Directory, false, true);
	TestEqual(TEXT("Get Directory gives the folder set"), Files->GetDirectory(), Files->Directory);
	TestEqual(TEXT("A folder that does not exist lists nothing"), Files->ListRecordings().Num(), 0);
	TestTrue(TEXT("A name with no letters still gets a file name"), Files->GetFilePath(FString()).EndsWith(TEXT("Recording.json")));
	TestTrue(TEXT("A name keeps to the folder"), Files->GetFilePath(TEXT("../../Escape")).StartsWith(Files->Directory));

	FPlayerTrackRecording First;
	First.Name = TEXT("First");
	First.PlayerId = TEXT("p1");
	First.StartedAt = FDateTime(2026, 1, 1, 9, 0, 0);
	First.Events = { Event(1.f, TEXT("Found key"), TEXT("A")) };
	FPlayerTrackRecording Second = First;
	Second.Name = TEXT("Second");
	Second.PlayerId = TEXT("p2");
	Second.StartedAt = FDateTime(2026, 1, 2, 9, 0, 0);

	TestTrue(TEXT("Save makes the folder and the file"), Files->SaveRecording(TEXT("First"), First));
	TestTrue(TEXT("The file is there"), FileManager.FileExists(*Files->GetFilePath(TEXT("First"))));
	TestTrue(TEXT("Save a second"), Files->SaveRecording(TEXT("Second"), Second));
	// Make the order certain, whatever the clock's resolution.
	FileManager.SetTimeStamp(*Files->GetFilePath(TEXT("First")), FDateTime(2026, 1, 1, 9, 0, 0));
	FileManager.SetTimeStamp(*Files->GetFilePath(TEXT("Second")), FDateTime(2026, 1, 2, 9, 0, 0));
	TArray<FString> Listed = Files->ListRecordings();
	TestEqual(TEXT("Both are listed"), Listed.Num(), 2);
	TestTrue(TEXT("newest first"), Listed.Num() == 2 && Listed[0] == TEXT("Second") && Listed[1] == TEXT("First"));

	FPlayerTrackRecording Loaded;
	TestTrue(TEXT("Load reads one back"), Files->LoadRecording(TEXT("First"), Loaded));
	TestEqual(TEXT("with its contents"), Loaded.PlayerId, FString(TEXT("p1")));
	First.PlayerId = TEXT("p1-changed");
	TestTrue(TEXT("Saving under the same name replaces"), Files->SaveRecording(TEXT("First"), First));
	TestEqual(TEXT("without adding a file"), Files->ListRecordings().Num(), 2);
	Files->LoadRecording(TEXT("First"), Loaded);
	TestEqual(TEXT("and the new contents are read back"), Loaded.PlayerId, FString(TEXT("p1-changed")));

	AddExpectedMessage(TEXT("Could not load a recording"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	AddExpectedMessage(TEXT("JsonObjectStringToUStruct"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	TestFalse(TEXT("A name that is not there does not load"), Files->LoadRecording(TEXT("Missing"), Loaded));
	FFileHelper::SaveStringToFile(TEXT("not json at all"), *Files->GetFilePath(TEXT("Broken")));
	TestFalse(TEXT("A damaged file does not load"), Files->LoadRecording(TEXT("Broken"), Loaded));
	FFileHelper::SaveStringToFile(TEXT("notes"), *FPaths::Combine(Files->Directory, TEXT("Notes.txt")));
	TestEqual(TEXT("Only .json files are listed"), Files->ListRecordings().Num(), 3);

	FPlayerTrackQuery Query;
	TArray<FPlayerTrackRunInfo> Found = Files->FindRecordings(Query);
	TestEqual(TEXT("Find leaves out a damaged file"), Found.Num(), 2);
	TestTrue(TEXT("and gives the newest run first"), Found.Num() == 2 && Found[0].Name == TEXT("Second"));
	Query.PlayerId = TEXT("p2");
	Found = Files->FindRecordings(Query);
	TestTrue(TEXT("Find by player"), Found.Num() == 1 && Found[0].Name == TEXT("Second"));
	// A file can be renamed by hand. The name to load it by is the file's, not the one written inside it.
	FileManager.Move(*Files->GetFilePath(TEXT("Renamed")), *Files->GetFilePath(TEXT("Second")));
	Found = Files->FindRecordings(Query);
	TestTrue(TEXT("Find gives the name the run is kept under"), Found.Num() == 1 && Found[0].Name == TEXT("Renamed"));
	FileManager.DeleteDirectory(*Files->Directory, false, true);

	// ---- The base class does nothing by itself, and says so.
	UPlayerTrackerStore* Base = UPlayerTrackerStore::StaticClass()->GetDefaultObject<UPlayerTrackerStore>();
	TestTrue(TEXT("The base store cannot be made by mistake"), UPlayerTrackerStore::StaticClass()->HasAnyClassFlags(CLASS_Abstract));
	TestFalse(TEXT("The base store saves nothing"), Base->SaveRecording(TEXT("X"), First));
	TestFalse(TEXT("loads nothing"), Base->LoadRecording(TEXT("X"), Loaded));
	TestEqual(TEXT("lists nothing"), Base->ListRecordings().Num(), 0);
	TestEqual(TEXT("and finds nothing"), Base->FindRecordings(FPlayerTrackQuery()).Num(), 0);

	// ---- A store that is not files: what a database store will be. The tracker must not care.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	AActor* Walker = SpawnWithRoot(World);

	UPlayerTrackerMemoryStore* Memory = NewObject<UPlayerTrackerMemoryStore>();
	UPlayerTracker* Tracker = NewObject<UPlayerTracker>();
	Tracker->SetStore(Memory);
	Tracker->AutoSaveInterval = 1.f;
	TestFalse(TEXT("Loading the newest from an empty store fails"), Tracker->LoadFromFile(FString()));

	Tracker->StartTracking(Walker, true, true, TEXT("Lesson 4"));
	TestTrue(TEXT("Saving while tracking"), Tracker->IsSavingToDisk());
	TestEqual(TEXT("Nothing is written at the start"), Memory->Saves, 0);
	Tracker->Advance(0.5f, World);
	TestEqual(TEXT("Nothing is written before the interval"), Memory->Saves, 0);
	Tracker->Advance(0.6f, World);
	TestEqual(TEXT("The run is written once the interval is up"), Memory->Saves, 1);
	Tracker->Advance(0.5f, World);
	TestEqual(TEXT("and not again straight away"), Memory->Saves, 1);
	Tracker->RecordEvent(TEXT("Found key"));
	const FString RunName = Tracker->GetRecording().Name;
	const FString RunId = Tracker->GetRecording().RunId;
	Tracker->StopTracking();
	TestEqual(TEXT("Stopping writes the finished run"), Memory->Saves, 2);
	TestFalse(TEXT("Not saving once stopped"), Tracker->IsSavingToDisk());
	TestEqual(TEXT("All under one name"), Memory->Kept.Num(), 1);
	TestTrue(TEXT("The run's own name"), Memory->Kept.Contains(RunName));
	TestTrue(TEXT("The name starts with the session's"), RunName.StartsWith(TEXT("Lesson_4_")));
	TestEqual(TEXT("The store holds the finished run"), Memory->Kept.FindRef(RunName).Events.Num(), 3);

	TestTrue(TEXT("Save under a name of your own"), Tracker->SaveToFile(TEXT("MyCopy")));
	TestEqual(TEXT("Get Saved Recordings asks the store"), Tracker->GetSavedRecordings().Num(), 2);
	TestEqual(TEXT("newest first"), Tracker->GetSavedRecordings()[0], FString(TEXT("MyCopy")));

	Tracker->ClearRecording();
	TestTrue(TEXT("Load by name from the store"), Tracker->LoadFromFile(RunName));
	TestEqual(TEXT("gives the run back"), Tracker->GetRecording().RunId, RunId);
	Tracker->ClearRecording();
	TestTrue(TEXT("Load with no name takes the newest"), Tracker->LoadFromFile(FString()));
	TestEqual(TEXT("which is the copy of the same run"), Tracker->GetRecording().RunId, RunId);
	TestFalse(TEXT("A name the store does not have"), Tracker->LoadFromFile(TEXT("NoSuchRun")));

	FPlayerTrackQuery ByName;
	ByName.SessionName = TEXT("lesson 4");
	TestEqual(TEXT("Find Saved Runs searches the store"), Tracker->FindSavedRuns(ByName).Num(), 2);
	ByName.SessionName = TEXT("lesson 5");
	TestEqual(TEXT("and finds nothing for another session"), Tracker->FindSavedRuns(ByName).Num(), 0);

	// Loading while a run is being saved must not write the old run over the one loaded.
	Tracker->StartTracking(Walker, true, true);
	const int32 SavesBefore = Memory->Saves;
	TestTrue(TEXT("Load while tracking"), Tracker->LoadFromFile(RunName));
	TestFalse(TEXT("stops tracking"), Tracker->IsTracking());
	TestEqual(TEXT("and writes nothing"), Memory->Saves, SavesBefore);
	TestEqual(TEXT("and the run loaded is the one asked for"), Tracker->GetRecording().RunId, RunId);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// Playback: what is shown, what is hidden, looping, and the events it reports.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerPlaybackTest, "PlayerTracker.Playback", MoreTrackerTestFlags)
bool FPlayerTrackerPlaybackTest::RunTest(const FString&)
{
	FTestGame Game;
	UWorld* World = Game.World;
	TestNotNull(TEXT("Game world"), World);
	if (!World)
	{
		return true;
	}
	// A player controller only joins the world once the world's actors have been started.
	if (!World->AreActorsInitialized())
	{
		World->InitializeActorsForPlay(FURL());
	}
	const FName Map = UPlayerTracker::GetMapName(World);

	// A straight walk of four metres over four seconds, with a gap in the middle where tracking was off.
	FPlayerTrackRecording Run;
	for (int32 Step = 0; Step <= 20; ++Step)
	{
		Run.Samples.Add(Sample(Step * 0.1f, FVector(Step * 10.0, 0, 0), Map));
	}
	for (int32 Step = 0; Step <= 10; ++Step)
	{
		Run.Samples.Add(Sample(8.f + Step * 0.1f, FVector(1000.0 + Step * 10.0, 0, 0), Map));
	}
	Run.Samples.Add(Sample(0.5f, FVector(9999, 0, 0), TEXT("SomeOtherLevel")));
	Run.Duration = 9.f;
	Run.Events = { Event(0.f, TEXT("Tracking started"), Map, true), Event(1.f, TEXT("Found key"), Map),
		Event(8.5f, TEXT("Opened door"), Map), Event(9.f, TEXT("Elsewhere"), TEXT("SomeOtherLevel")) };
	Run.Events[1].Location = FVector(100, 0, 0);

	// Things for playback to hide: a tagged actor, a tagged part of an untagged actor, and some to leave alone.
	AActor* Roof = SpawnWithRoot(World);
	Roof->Tags.Add(TEXT("hide_in_playback"));
	AActor* AlreadyHidden = SpawnWithRoot(World);
	AlreadyHidden->Tags.Add(TEXT("hide_in_playback"));
	AlreadyHidden->SetActorHiddenInGame(true);
	AActor* House = SpawnWithRoot(World);
	USceneComponent* Ceiling = NewObject<USceneComponent>(House);
	Ceiling->ComponentTags.Add(TEXT("hide_in_playback"));
	Ceiling->SetupAttachment(House->GetRootComponent());
	Ceiling->RegisterComponent();
	// Parts of an upper floor: hidden only while they are higher than the ghost, which walks at height 0 here.
	const auto AddStorey = [House](double Height)
	{
		USceneComponent* Storey = NewObject<USceneComponent>(House);
		Storey->ComponentTags.Add(TEXT("hide_above_in_playback"));
		Storey->SetupAttachment(House->GetRootComponent());
		Storey->SetRelativeLocation(FVector(0.0, 0.0, Height));
		Storey->RegisterComponent();
		return Storey;
	};
	// Hidden for now by something else's own switch, as a Maze Character's view does with Hidden In Game:
	// playback must still hide it its own way, in case the other lets it show while playback runs.
	USceneComponent* HiddenByAView = NewObject<USceneComponent>(House);
	HiddenByAView->ComponentTags.Add(TEXT("hide_in_playback"));
	HiddenByAView->SetupAttachment(House->GetRootComponent());
	HiddenByAView->RegisterComponent();
	HiddenByAView->SetHiddenInGame(true);
	USceneComponent* Upstairs = AddStorey(300.0);
	USceneComponent* Basement = AddStorey(-300.0);
	AActor* Wall = SpawnWithRoot(World);
	AActor* Custom = SpawnWithRoot(World);
	Custom->Tags.Add(TEXT("my_own_tag"));

	APlayerController* PlayerController = World->SpawnActor<APlayerController>();
	TestNotNull(TEXT("A player to watch"), PlayerController);
	TestTrue(TEXT("The world knows the player"), World->GetFirstPlayerController() == PlayerController);
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		// A test has no screen or local player behind this controller, and the engine's own view code
		// needs one. Without a camera manager the controller simply has no view to change.
		PlayerController->PlayerCameraManager->Destroy();
		PlayerController->PlayerCameraManager = nullptr;
	}

	UPlayerTrackerTestListener* Listener = NewObject<UPlayerTrackerTestListener>();

	// ---- Follow view: takes the view and hides what is tagged.
	APlayerTrackerPlayback* Playback = World->SpawnActor<APlayerTrackerPlayback>();
	TestNotNull(TEXT("Playback actor"), Playback);
	if (Playback && PlayerController)
	{
		Playback->Recording = Run;
		Playback->bShowWindow = false;
		Playback->bCloseWhenFinished = false;
		Playback->View = EPlayerTrackerView::Follow;
		Playback->OnPlaybackEvent.AddDynamic(Listener, &UPlayerTrackerTestListener::HandleEvent);
		Playback->OnPlaybackFinished.AddDynamic(Listener, &UPlayerTrackerTestListener::HandleFinished);
		Playback->Play();

		TestEqual(TEXT("Playback starts at the first sample"), Playback->GetStartTime(), 0.f);
		TestEqual(TEXT("and ends at the last one in this level"), Playback->GetEndTime(), 9.f);
		TestFalse(TEXT("Not paused to begin with"), Playback->IsPaused());
		TestFalse(TEXT("Not finished to begin with"), Playback->IsFinished());

		TestTrue(TEXT("A tagged actor is hidden"), Roof->IsHidden());
		TestFalse(TEXT("A tagged part is hidden"), Ceiling->IsVisible());
		TestFalse(TEXT("A tagged part hidden another way is hidden by playback too"), HiddenByAView->GetVisibleFlag());
		TestFalse(TEXT("A floor above the ghost is hidden"), Upstairs->IsVisible());
		TestTrue(TEXT("A floor below the ghost is not"), Basement->IsVisible());
		TestFalse(TEXT("The actor it belongs to is not"), House->IsHidden());
		TestFalse(TEXT("An untagged actor is left alone"), Wall->IsHidden());
		TestFalse(TEXT("Another tag is left alone"), Custom->IsHidden());
		TestTrue(TEXT("The player cannot walk about meanwhile"), PlayerController->IsMoveInputIgnored());
		TestTrue(TEXT("or look about"), PlayerController->IsLookInputIgnored());

		// Event markers: one ball and one name for each event in this level, shown as each is reached.
		TArray<UTextRenderComponent*> Labels;
		Playback->GetComponents<UTextRenderComponent>(Labels);
		TestEqual(TEXT("One name for each event in this level"), Labels.Num(), 3);
		int32 Showing = 0;
		for (const UTextRenderComponent* Label : Labels)
		{
			Showing += Label->IsVisible() ? 1 : 0;
		}
		TestEqual(TEXT("Only the event reached so far is named"), Showing, 1);
		TestEqual(TEXT("The first event is reported straight away"), Listener->Names.Num(), 1);

		UInstancedStaticMeshComponent* Trail = Playback->FindComponentByClass<UInstancedStaticMeshComponent>();
		TestNotNull(TEXT("Trail"), Trail);
		Playback->AdvancePlayback(1.5f);
		TestTrue(TEXT("The ghost is on the path"), Playback->GetGhostLocation().Equals(FVector(150, 0, 0), 1.0));
		const int32 TrailAtOnePointFive = Trail ? Trail->GetInstanceCount() : 0;
		TestTrue(TEXT("The trail has grown behind it"), TrailAtOnePointFive > 0);
		TestEqual(TEXT("The key is reported when reached"), Listener->Names.Last(), FString(TEXT("Found key")));
		Showing = 0;
		for (const UTextRenderComponent* Label : Labels)
		{
			Showing += Label->IsVisible() ? 1 : 0;
		}
		TestEqual(TEXT("and named"), Showing, 2);

		// The gap: from 2 s to 8 s nothing was recorded, so the ghost waits where it was and no trail is drawn across.
		Playback->AdvancePlayback(3.5f);
		TestTrue(TEXT("Across a gap the ghost waits at the last place"), Playback->GetGhostLocation().Equals(FVector(200, 0, 0), 1.0));
		const int32 TrailBeforeGap = Trail ? Trail->GetInstanceCount() : 0;
		Playback->AdvancePlayback(3.2f);
		TestTrue(TEXT("After the gap it carries on from the new place"), Playback->GetGhostLocation().Equals(FVector(1020, 0, 0), 1.0));
		bool bBridged = false;
		if (Trail)
		{
			for (int32 Index = TrailBeforeGap; Index < Trail->GetInstanceCount(); ++Index)
			{
				FTransform Piece;
				Trail->GetInstanceTransform(Index, Piece, true);
				bBridged |= Piece.GetLocation().X > 250.0 && Piece.GetLocation().X < 950.0;
			}
		}
		TestFalse(TEXT("No trail is drawn across the gap"), bBridged);

		// Going back redraws the trail from the start.
		Playback->SetPlaybackTime(1.5f);
		TestEqual(TEXT("Going back shortens the trail"), Trail ? Trail->GetInstanceCount() : -1, TrailAtOnePointFive);
		TestEqual(TEXT("Jumping about reports nothing"), Listener->Names.Num(), 2);
		Playback->SetPlaybackTime(-50.f);
		TestEqual(TEXT("A time before the start is the start"), Playback->GetPlaybackTime(), 0.f);
		Playback->SetPlaybackTime(500.f);
		TestEqual(TEXT("A time after the end is the end"), Playback->GetPlaybackTime(), 9.f);
		TestFalse(TEXT("Jumping to the end is not finishing"), Playback->IsFinished());
		TestEqual(TEXT("Finished is not reported yet"), Listener->Finished, 0);
		Playback->AdvancePlayback(0.1f);
		TestTrue(TEXT("Playing past the end finishes"), Playback->IsFinished());
		TestEqual(TEXT("and reports it once"), Listener->Finished, 1);
		Playback->AdvancePlayback(60.f);
		TestTrue(TEXT("With Close When Finished off it stays"), IsValid(Playback) && !Playback->IsActorBeingDestroyed());
		TestEqual(TEXT("and does not report again"), Listener->Finished, 1);

		// ---- Stopping puts everything back.
		Playback->StopPlayback();
		TestFalse(TEXT("The tagged actor is shown again"), Roof->IsHidden());
		TestTrue(TEXT("The tagged part is shown again"), Ceiling->IsVisible());
		TestTrue(TEXT("The floor above is shown again"), Upstairs->IsVisible() && Basement->IsVisible());
		TestTrue(TEXT("What was hidden before stays hidden"), AlreadyHidden->IsHidden());
		TestFalse(TEXT("The player can walk again"), PlayerController->IsMoveInputIgnored());
		TestFalse(TEXT("and look again"), PlayerController->IsLookInputIgnored());
	}

	// ---- Player View: nothing is hidden and the player keeps control.
	APlayerTrackerPlayback* Beside = World->SpawnActor<APlayerTrackerPlayback>();
	if (Beside && PlayerController)
	{
		Beside->Recording = Run;
		Beside->bShowWindow = false;
		Beside->View = EPlayerTrackerView::PlayerView;
		Beside->bShowTrail = false;
		Beside->bShowEventMarkers = false;
		Beside->Play();
		TestFalse(TEXT("Player View hides nothing"), Roof->IsHidden());
		TestTrue(TEXT("Player View hides no parts"), Ceiling->IsVisible());
		TestTrue(TEXT("nor any floors"), Upstairs->IsVisible());
		TestFalse(TEXT("Player View leaves the player in control"), PlayerController->IsMoveInputIgnored());
		Beside->AdvancePlayback(1.5f);
		const UInstancedStaticMeshComponent* Trail = Beside->FindComponentByClass<UInstancedStaticMeshComponent>();
		TestEqual(TEXT("With Show Trail off there is no trail"), Trail ? Trail->GetInstanceCount() : -1, 0);
		TArray<UTextRenderComponent*> Labels;
		Beside->GetComponents<UTextRenderComponent>(Labels);
		TestEqual(TEXT("With Show Event Markers off there are no names"), Labels.Num(), 0);
		TestEqual(TEXT("but the events are still reached"), Beside->GetEventsReached().Num(), 2);
		Beside->StopPlayback();
	}

	// ---- Top Down with a tag of your own, and looping.
	APlayerTrackerPlayback* Above = World->SpawnActor<APlayerTrackerPlayback>();
	if (Above && PlayerController)
	{
		Above->Recording = Run;
		Above->bShowWindow = false;
		Above->View = EPlayerTrackerView::TopDown;
		Above->HideTag = TEXT("my_own_tag");
		Above->bLoop = true;
		Above->Play();
		TestTrue(TEXT("Top Down hides what carries the tag chosen"), Custom->IsHidden());
		TestFalse(TEXT("and not the usual tag"), Roof->IsHidden());
		Above->AdvancePlayback(8.9f);
		TestEqual(TEXT("Near the end, three events reached"), Above->GetEventsReached().Num(), 3);
		Above->AdvancePlayback(0.5f);
		TestFalse(TEXT("A looping playback never finishes"), Above->IsFinished());
		TestEqual(TEXT("It goes back to the start"), Above->GetPlaybackTime(), 0.f);
		TestEqual(TEXT("with only the first event reached"), Above->GetEventsReached().Num(), 1);
		// Destroying the actor, as a level change would, must also put things back. In a game every actor
		// has begun play; the test's world has not started, so start this one by hand.
		Above->DispatchBeginPlay();
		Above->Destroy();
		TestFalse(TEXT("Destroying the playback shows what it hid"), Custom->IsHidden());
		TestFalse(TEXT("and frees the player"), PlayerController->IsMoveInputIgnored());
	}

	// ---- No tag at all hides nothing.
	APlayerTrackerPlayback* Plain = World->SpawnActor<APlayerTrackerPlayback>();
	if (Plain && PlayerController)
	{
		Plain->Recording = Run;
		Plain->bShowWindow = false;
		Plain->HideTag = NAME_None;
		Plain->Play();
		TestFalse(TEXT("With no Hide Tag nothing is hidden"), Roof->IsHidden());
		Plain->StopPlayback();
	}

	// ---- A recording made somewhere else has nothing to show here, and says so.
	AddExpectedMessage(TEXT("nothing was recorded in this level"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	APlayerTrackerPlayback* Empty = World->SpawnActor<APlayerTrackerPlayback>();
	if (Empty)
	{
		Empty->Recording = Run.ForMap(TEXT("SomeOtherLevel"));
		Empty->bShowWindow = false;
		Empty->View = EPlayerTrackerView::PlayerView;
		Empty->bCloseWhenFinished = false;
		Empty->Play();
		Empty->AdvancePlayback(1.f);
		TestTrue(TEXT("Playback of another level's run finishes at once"), Empty->IsFinished());
		TestEqual(TEXT("with no events"), Empty->GetEventsReached().Num(), 0);
		Empty->StopPlayback();
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// The Blueprint nodes the first test does not reach, the console commands, and the game closing.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerGameTest, "PlayerTracker.NodesAndCommands", MoreTrackerTestFlags)
bool FPlayerTrackerGameTest::RunTest(const FString&)
{
	UPlayerTrackerMemoryStore* Memory = NewObject<UPlayerTrackerMemoryStore>();
	Memory->AddToRoot();
	UPlayerTracker* Tracker = nullptr;
	{
		FTestGame Game;
		UWorld* World = Game.World;
		TestNotNull(TEXT("Game world"), World);
		TestNotNull(TEXT("The game has a tracker"), Game.Subsystem);
		if (!World || !Game.Subsystem)
		{
			Memory->RemoveFromRoot();
			return true;
		}
		Tracker = Game.Subsystem->GetTracker();
		Tracker->SetStore(Memory);
		AActor* Walker = SpawnWithRoot(World);
		IConsoleManager& Console = IConsoleManager::Get();

		TestTrue(TEXT("The game only moves the tracker on when asked"), Game.Subsystem->GetTickableTickType() == ETickableTickType::Conditional);
		TestTrue(TEXT("The tracker's world is the game's"), Game.Subsystem->GetTickableGameObjectWorld() == World);
		TestNull(TEXT("No tracker without a world"), UPlayerTrackerLibrary::GetPlayerTracker(nullptr));
		TestFalse(TEXT("Is Tracking without a world"), UPlayerTrackerLibrary::IsTracking(nullptr));
		TestEqual(TEXT("No events without a world"), UPlayerTrackerLibrary::GetRecordedEvents(nullptr).Num(), 0);
		TestFalse(TEXT("Save without a world"), UPlayerTrackerLibrary::SaveRecording(nullptr, TEXT("X")));

		// ---- Ids.
		TestEqual(TEXT("Get Player Id is the tracker's"), UPlayerTrackerLibrary::GetPlayerId(), UPlayerTracker::GetPlayerId());
		TestEqual(TEXT("A player id is a full id"), UPlayerTrackerLibrary::GetPlayerId().Len(), 36);
		TestEqual(TEXT("and is the same each time"), UPlayerTrackerLibrary::GetPlayerId(), UPlayerTrackerLibrary::GetPlayerId());
		TestEqual(TEXT("Get Session Id is the tracker's"), UPlayerTrackerLibrary::GetSessionId(Walker), Tracker->GetSessionId());
		TestEqual(TEXT("A session id is a full id"), UPlayerTrackerLibrary::GetSessionId(Walker).Len(), 36);
		TestNotEqual(TEXT("The session is not the player"), UPlayerTrackerLibrary::GetSessionId(Walker), UPlayerTrackerLibrary::GetPlayerId());

		// ---- Start Tracking's pins, save, load and replay through the nodes.
		UPlayerTrackerLibrary::StartTracking(Walker, Walker, true, TEXT("Lesson 4"));
		TestTrue(TEXT("The Save To Disk pin"), Tracker->IsSavingToDisk());
		TestEqual(TEXT("The Session Name pin"), Tracker->SessionName, FString(TEXT("Lesson 4")));
		for (int32 Step = 1; Step <= 10; ++Step)
		{
			Walker->SetActorLocation(FVector(Step * 10.0, 0, 0));
			Game.Subsystem->Tick(0.1f);
		}
		UPlayerTrackerLibrary::RecordEvent(Walker, TEXT("Found key"));
		UPlayerTrackerLibrary::StopTracking(Walker);
		const FString RunName = Tracker->GetRecording().Name;
		TestEqual(TEXT("Get Saved Recordings"), UPlayerTrackerLibrary::GetSavedRecordings(Walker).Num(), 1);
		TestTrue(TEXT("Save Recording under a name"), UPlayerTrackerLibrary::SaveRecording(Walker, TEXT("Copy")));
		TestEqual(TEXT("makes a second"), UPlayerTrackerLibrary::GetSavedRecordings(Walker).Num(), 2);
		FPlayerTrackQuery Query;
		Query.EventName = TEXT("key");
		TestEqual(TEXT("Find Saved Runs"), UPlayerTrackerLibrary::FindSavedRuns(Walker, Query).Num(), 2);
		Query.EventName = TEXT("door");
		TestEqual(TEXT("Find Saved Runs with no match"), UPlayerTrackerLibrary::FindSavedRuns(Walker, Query).Num(), 0);

		// Carry on the same run without clearing it.
		UPlayerTrackerLibrary::StartTracking(Walker, Walker, false, FString(), false);
		TestEqual(TEXT("With Clear Recording unticked the run carries on"), Tracker->GetRecording().Name, RunName);
		TestEqual(TEXT("An empty Session Name keeps the one given before"), Tracker->SessionName, FString(TEXT("Lesson 4")));
		UPlayerTrackerLibrary::StopTracking(Walker);

		Tracker->ClearRecording();
		TestTrue(TEXT("Load Recording"), UPlayerTrackerLibrary::LoadRecording(Walker, RunName));
		TestEqual(TEXT("brings the events back"), UPlayerTrackerLibrary::GetRecordedEvents(Walker).Num(), 3);
		TestFalse(TEXT("Load Recording of a name not saved"), UPlayerTrackerLibrary::LoadRecording(Walker, TEXT("NoSuchRun")));

		Tracker->ClearRecording();
		APlayerTrackerPlayback* FromDisk = UPlayerTrackerLibrary::PlayBackFromDisk(Walker, RunName, 3.f, EPlayerTrackerView::PlayerView);
		TestNotNull(TEXT("Play Back From Disk by name"), FromDisk);
		if (FromDisk)
		{
			TestEqual(TEXT("uses the speed given"), FromDisk->PlaybackSpeed, 3.f);
			TestTrue(TEXT("and the view given"), FromDisk->View == EPlayerTrackerView::PlayerView);
			TestEqual(TEXT("and the saved run"), FromDisk->Recording.Name, RunName);
		}
		TestEqual(TEXT("Play Back From Disk leaves the current recording alone"), Tracker->GetRecording().Samples.Num(), 0);
		APlayerTrackerPlayback* Newest = UPlayerTrackerLibrary::PlayBackFromDisk(Walker);
		TestNotNull(TEXT("Play Back From Disk with no name plays the newest"), Newest);
		TestEqual(TEXT("and replaces the one before"), Game.CountPlaybacks(), 1);
		TestNull(TEXT("Play Back From Disk of a name not saved"), UPlayerTrackerLibrary::PlayBackFromDisk(Walker, TEXT("NoSuchRun")));

		FPlayerTrackRecording Given = Memory->Kept.FindRef(RunName);
		APlayerTrackerPlayback* WithClass = UPlayerTrackerLibrary::PlayBackWithClass(Walker, nullptr, Given, 0.f, EPlayerTrackerView::PlayerView);
		TestNotNull(TEXT("Play Back With Class, with no class given, uses the usual one"), WithClass);
		TestTrue(TEXT("A speed of nothing is made a slow one, not a stop"), WithClass && WithClass->PlaybackSpeed > 0.f);
		UPlayerTrackerLibrary::StopPlayback(Walker);
		TestEqual(TEXT("Stop Playback"), Game.CountPlaybacks(), 0);
		UPlayerTrackerLibrary::StopPlayback(Walker);
		TestEqual(TEXT("Stop Playback with none running does nothing"), Game.CountPlaybacks(), 0);

		// ---- The console commands, typed as a student would.
		Tracker->ClearRecording();
		Tracker->SessionName.Reset();
		Memory->Kept.Reset();
		Memory->Order.Reset();
		Tracker->StartTracking(Walker);
		Console.ProcessUserConsoleInput(TEXT("Tracker.Event Found the gold key"), *GLog, World);
		TestEqual(TEXT("Tracker.Event records an event"), Tracker->GetEvents().Num(), 2);
		TestEqual(TEXT("named with every word typed"), Tracker->GetEvents().Last().Name, FString(TEXT("Found the gold key")));
		AddExpectedMessage(TEXT("Tracker.Event needs a name"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Console.ProcessUserConsoleInput(TEXT("Tracker.Event"), *GLog, World);
		TestEqual(TEXT("Tracker.Event with no name records nothing"), Tracker->GetEvents().Num(), 2);
		Game.Subsystem->Tick(1.f);
		Console.ProcessUserConsoleInput(TEXT("Tracker.Stop"), *GLog, World);
		TestFalse(TEXT("Tracker.Stop stops tracking"), Tracker->IsTracking());
		TestEqual(TEXT("A run not started with save is not written"), Memory->Kept.Num(), 0);

		Tracker->StartTracking(Walker, false);
		Console.ProcessUserConsoleInput(TEXT("Tracker.Play"), *GLog, World);
		TestFalse(TEXT("Tracker.Play stops tracking first"), Tracker->IsTracking());
		TestEqual(TEXT("Tracker.Play starts playback"), Game.CountPlaybacks(), 1);
		UPlayerTrackerLibrary::StopPlayback(Walker);

		AddExpectedMessage(TEXT("no runs have been saved"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Console.ProcessUserConsoleInput(TEXT("Tracker.PlayFile"), *GLog, World);
		TestEqual(TEXT("Tracker.PlayFile with nothing saved plays nothing"), Game.CountPlaybacks(), 0);

		Console.ProcessUserConsoleInput(TEXT("Tracker.Start"), *GLog, World);
		TestTrue(TEXT("Tracker.Start starts tracking"), Tracker->IsTracking());
		TestFalse(TEXT("without saving"), Tracker->IsSavingToDisk());
		TestTrue(TEXT("and with no session name"), Tracker->SessionName.IsEmpty());
		Console.ProcessUserConsoleInput(TEXT("Tracker.Stop"), *GLog, World);

		Console.ProcessUserConsoleInput(TEXT("Tracker.Start SAVE Playtest 3"), *GLog, World);
		TestTrue(TEXT("Tracker.Start save keeps the run"), Tracker->IsSavingToDisk());
		TestEqual(TEXT("and the words after it name the session"), Tracker->SessionName, FString(TEXT("Playtest 3")));
		Console.ProcessUserConsoleInput(TEXT("Tracker.Event Opened door"), *GLog, World);
		Console.ProcessUserConsoleInput(TEXT("Tracker.Stop"), *GLog, World);
		TestEqual(TEXT("Stopping a saved run writes it"), Memory->Kept.Num(), 1);

		Console.ProcessUserConsoleInput(TEXT("Tracker.Start Just A Name"), *GLog, World);
		TestFalse(TEXT("Tracker.Start with a name but not the word save does not keep the run"), Tracker->IsSavingToDisk());
		TestEqual(TEXT("but still names the session"), Tracker->SessionName, FString(TEXT("Just A Name")));
		Console.ProcessUserConsoleInput(TEXT("Tracker.Stop"), *GLog, World);

		// The listing commands only write to the log. They must run without a warning, whatever is typed.
		Console.ProcessUserConsoleInput(TEXT("Tracker.List"), *GLog, World);
		Console.ProcessUserConsoleInput(TEXT("Tracker.List event=door name=Playtest_3 map=Nowhere player=x session=y nonsense"), *GLog, World);
		Console.ProcessUserConsoleInput(TEXT("Tracker.Id"), *GLog, World);

		// ---- The game closing finishes a run that is being kept.
		Tracker->StartTracking(Walker, true, true);
		TestTrue(TEXT("Tracking as the game closes"), Tracker->IsTracking());
		Tracker->AddToRoot();
		// Leaving this block shuts the game down.
	}
	TestFalse(TEXT("Closing the game stops tracking"), Tracker->IsTracking());
	TestEqual(TEXT("and writes the run"), Memory->Kept.Num(), 2);
	Tracker->RemoveFromRoot();
	Memory->RemoveFromRoot();
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// The Tracking pill: when the game wants it on screen.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerTrackerStatusTest, "PlayerTracker.Status", MoreTrackerTestFlags)
bool FPlayerTrackerStatusTest::RunTest(const FString&)
{
	FTestGame Game;
	if (!Game.Subsystem || !Game.World)
	{
		AddError(TEXT("The test game did not start"));
		return false;
	}
	AActor* Walker = SpawnWithRoot(Game.World);
	UPlayerTracker* Tracker = Game.Subsystem->GetTracker();
	TestTrue(TEXT("The pill is on unless switched off"), Game.Subsystem->bShowStatus);
	TestFalse(TEXT("With nothing being tracked there is no pill"), Game.Subsystem->WantsStatus());
	Tracker->StartTracking(Walker);
	TestTrue(TEXT("While tracking the pill is wanted"), Game.Subsystem->WantsStatus());
	TestTrue(TEXT("and the subsystem keeps ticking"), Game.Subsystem->IsTickable());
	Game.Subsystem->Tick(0.1f);
	TestNull(TEXT("A game with no screen shows none, and comes to no harm"), Game.Subsystem->GetStatusWidget());
	Game.Subsystem->bShowStatus = false;
	TestFalse(TEXT("Switched off, it is not wanted"), Game.Subsystem->WantsStatus());
	Game.Subsystem->bShowStatus = true;
	Tracker->StopTracking();
	TestFalse(TEXT("When tracking stops so does the pill"), Game.Subsystem->WantsStatus());
	Game.Subsystem->Tick(0.1f);
	TestFalse(TEXT("and the subsystem rests again"), Game.Subsystem->IsTickable());
	return true;
}

#endif
