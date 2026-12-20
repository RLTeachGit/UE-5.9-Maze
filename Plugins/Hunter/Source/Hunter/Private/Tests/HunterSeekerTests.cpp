/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "HunterGrid.h"
#include "HunterLibrary.h"
#include "HunterProfile.h"
#include "HunterSeekerComponent.h"
#include "HunterSensesComponent.h"
#include "HunterTestTypes.h"
#include "HunterTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterSeekerTest, "Hunter.Seeker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHunterSeekerTest::RunTest(const FString& Parameters)
{
	using namespace HunterTestWorld;

	UWorld* World = MakeWorld();
	UHunterGrid* Grid = World->GetSubsystem<UHunterGrid>();
	FHunterGridSettings GridSettings = Grid->GetSettings();
	GridSettings.Origin = FVector2D::ZeroVector;
	Grid->SetSettings(GridSettings);
	Block(World, FVector(-1000, -1000, -20), FVector(3000, 3000, 0));   // The ground.
	Block(World, FVector(300, 200, 0), FVector(325, 1000, 300));        // A wall to hide behind.

	// The brain is tested here without the legs: the hunters are boxes, moved by the test, and Think is called
	// by hand. Walking is checked in a running level.
	const auto MakeHunter = [World](const FVector& Where, float Yaw, TFunction<void(UHunterSeekerComponent*)> Setup = nullptr)
	{
		AActor* Body = Box(World, Where, FVector(10.0));
		Body->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		Body->SetActorEnableCollision(false);
		UHunterSensesComponent* Senses = NewObject<UHunterSensesComponent>(Body);
		Senses->RegisterComponent();
		UHunterSeekerComponent* Seeker = NewObject<UHunterSeekerComponent>(Body);
		Seeker->RegisterComponent();
		if (Setup)
		{
			Setup(Seeker);
		}
		Seeker->BeginPlay();
		return Seeker;
	};
	const auto SensesOf = [](UHunterSeekerComponent* Seeker) { return Seeker->GetOwner()->FindComponentByClass<UHunterSensesComponent>(); };
	const auto MoveTo = [](UHunterSeekerComponent* Seeker, const FVector& Where) { Seeker->GetOwner()->SetActorLocation(Where); };

	AActor* Player = Box(World, FVector(600, 0, 90), FVector(40.0), 0.f, TEXT("hunt_target"));
	const FVector Home(0, 0, 90);

	// ---- Seeing, reacting, chasing, catching
	UHunterTestListener* Listener = NewObject<UHunterTestListener>();
	UHunterSeekerComponent* Hunter = MakeHunter(Home, 0.f);
	Hunter->OnStateChanged.AddDynamic(Listener, &UHunterTestListener::HandleState);
	Hunter->OnThoughtChanged.AddDynamic(Listener, &UHunterTestListener::HandleThought);
	Hunter->OnCaught.AddDynamic(Listener, &UHunterTestListener::HandleCaught);
	TestEqual(TEXT("a hunter with nothing to do stands idle"), Hunter->GetState(), EHunterState::Idle);
	TestEqual(TEXT("and says so"), Hunter->GetThought(), FString(TEXT("Nothing to do.")));
	SensesOf(Hunter)->UpdateSenses(1.f);
	TestEqual(TEXT("seeing a target, it takes it in first"), Hunter->GetThought(), FString(TEXT("What was that?")));
	Hunter->Think(0.1f);
	TestEqual(TEXT("for its Reaction Time"), Hunter->GetState(), EHunterState::Idle);
	Hunter->Think(0.3f);
	TestEqual(TEXT("then chases it"), Hunter->GetState(), EHunterState::Chasing);
	TestTrue(TEXT("thinking so"), Hunter->GetThought() == TEXT("I can see you!") && Hunter->GetTarget() == Player);
	FVector Goal;
	TestTrue(TEXT("heading for the target"), Hunter->GetGoal(Goal) && Goal.Equals(Player->GetActorLocation(), 1.0));
	MoveTo(Hunter, FVector(520, 0, 90));
	Hunter->Think(0.1f);
	TestTrue(TEXT("close enough, it has caught it"), Listener->Caught == 1 && Hunter->GetThought() == TEXT("Got you!"));
	Hunter->Think(0.1f);
	TestEqual(TEXT("once a second at most"), Listener->Caught, 1);
	MoveTo(Hunter, Home);

	// ---- Losing it, searching, giving up, going home
	Player->SetActorLocation(FVector(600, 600, 90));   // Behind the wall.
	SensesOf(Hunter)->UpdateSenses(0.5f);
	Hunter->Think(0.1f);
	TestEqual(TEXT("out of sight, it keeps after it while it remembers"), Hunter->GetState(), EHunterState::Chasing);
	TestEqual(TEXT("thinking"), Hunter->GetThought(), FString(TEXT("You were here a moment ago...")));
	TestTrue(TEXT("going to where it last saw it"), Hunter->GetGoal(Goal) && Goal.Equals(FVector(600, 0, 90), 1.0));
	MoveTo(Hunter, FVector(590, 0, 90));
	Hunter->Think(0.1f);
	TestEqual(TEXT("there, it searches"), Hunter->GetState(), EHunterState::Searching);
	Hunter->Think(0.1f);
	TestTrue(TEXT("going from place to place round where it lost it"), Hunter->GetGoal(Goal) && FVector::Dist2D(Goal, FVector(590, 0, 0)) <= Hunter->Behaviour.SearchRadius + 75.0);
	Hunter->Think(Hunter->Behaviour.SearchTime);
	TestEqual(TEXT("after Search Time, it gives up"), Hunter->GetState(), EHunterState::GivingUp);
	Hunter->Think(2.f);
	TestEqual(TEXT("then goes home"), Hunter->GetState(), EHunterState::GoingHome);
	TestTrue(TEXT("to where it started"), Hunter->GetGoal(Goal) && Goal.Equals(Home, 1.0));
	MoveTo(Hunter, Home);
	Hunter->Think(0.1f);
	TestEqual(TEXT("and once home, it is idle again"), Hunter->GetState(), EHunterState::Idle);
	TestTrue(TEXT("its events said all that"), Listener->States == TArray<EHunterState>({ EHunterState::Chasing, EHunterState::Searching, EHunterState::GivingUp, EHunterState::GoingHome, EHunterState::Idle }));
	TestTrue(TEXT("and every thought"), Listener->Thoughts.Contains(TEXT("What was that?")) && Listener->Thoughts.Contains(TEXT("Where are you hiding?")) && Listener->Thoughts.Contains(TEXT("Back to where I was.")));

	// ---- Memory
	Hunter->Chase(Player);
	Hunter->Think(0.1f);
	TestEqual(TEXT("told to chase a hidden target, it goes after it"), Hunter->GetState(), EHunterState::Chasing);
	Hunter->Think(Hunter->Behaviour.Memory + 1.f);
	TestTrue(TEXT("but forgets it after its Memory runs out"), Hunter->GetState() == EHunterState::GivingUp && Hunter->GetThought() == TEXT("I've forgotten what I was after."));

	// ---- Profiles
	UHunterProfile* Dim = NewObject<UHunterProfile>();
	UHunterProfile* Average = NewObject<UHunterProfile>();
	UHunterProfile* Cunning = NewObject<UHunterProfile>();
	Dim->MakeReadyMade(0);
	Average->MakeReadyMade(1);
	Cunning->MakeReadyMade(2);
	TestTrue(TEXT("a dim hunter forgets at once and plans little"), Dim->Behaviour.Memory == 0.f && Dim->Route.PlanningBudget > 0 && Dim->Route.PlanningBudget < Average->Route.PlanningBudget);
	TestTrue(TEXT("a cunning one remembers longest, plans fully and flanks"), Cunning->Behaviour.Memory > Average->Behaviour.Memory && Cunning->Route.PlanningBudget == 0 && Cunning->Route.Flanking > 0.f);
	TestTrue(TEXT("and sees and reacts best"), Cunning->SightRange > Average->SightRange && Average->SightRange > Dim->SightRange && Cunning->Behaviour.ReactionTime < Dim->Behaviour.ReactionTime);
	UHunterSeekerComponent* DimHunter = MakeHunter(Home, 0.f, [Dim](UHunterSeekerComponent* Seeker) { Seeker->Profile = Dim; });
	TestTrue(TEXT("a profile sets the hunter's behaviour"), DimHunter->Behaviour.Memory == 0.f && DimHunter->Route.PlanningBudget == Dim->Route.PlanningBudget);
	TestEqual(TEXT("and its senses"), SensesOf(DimHunter)->SightRange, Dim->SightRange);
	UHunterSeekerComponent* DimTwin = MakeHunter(Home, 0.f, [Dim](UHunterSeekerComponent* Seeker) { Seeker->Profile = Dim; });
	TestTrue(TEXT("hunters sharing a profile still have their own taste in routes"), DimHunter->Route.VarietySeed != 0 && DimHunter->Route.VarietySeed != DimTwin->Route.VarietySeed);
	DimHunter->Chase(Player);
	DimHunter->Think(0.1f);
	TestTrue(TEXT("out of sight is out of mind for a dim one"), DimHunter->GetState() == EHunterState::GivingUp && DimHunter->GetThought() == TEXT("Where did it go? Never mind."));

	// ---- Hearing
	UHunterSeekerComponent* Listening = MakeHunter(FVector(0, -600, 90), 0.f);
	UHunterLibrary::ReportNoise(World, FVector(300, -900, 90), 1.f, TEXT("Coin"));
	TestEqual(TEXT("hearing a noise, it goes to look"), Listening->GetState(), EHunterState::Investigating);
	TestEqual(TEXT("saying what it heard"), Listening->GetThought(), FString(TEXT("I heard coin over there.")));
	TestTrue(TEXT("heading for the noise"), Listening->GetGoal(Goal) && Goal.Equals(FVector(300, -900, 90), 1.0));
	MoveTo(Listening, FVector(300, -880, 90));
	Listening->Think(0.1f);
	TestTrue(TEXT("finding nothing, it looks round"), Listening->GetState() == EHunterState::Searching && Listening->GetThought() == TEXT("Nothing here... I'll look round."));
	UHunterSeekerComponent* Unbothered = MakeHunter(FVector(0, -600, 90), 0.f, [](UHunterSeekerComponent* Seeker) { Seeker->Behaviour.bInvestigateNoises = false; });
	UHunterLibrary::ReportNoise(World, FVector(300, -900, 90), 1.f, TEXT("Coin"));
	TestEqual(TEXT("without Investigate Noises, it does not"), Unbothered->GetState(), EHunterState::Idle);

	// ---- Touch
	Player->SetActorLocation(FVector(600, 0, 90));
	UHunterSeekerComponent* Touchy = MakeHunter(FVector(680, 0, 90), 0.f);
	SensesOf(Touchy)->UpdateSenses(0.1f);
	TestTrue(TEXT("touched from behind, it chases at once"), Touchy->GetState() == EHunterState::Chasing && Touchy->GetThought() == TEXT("Who's there?!"));

	// ---- Orders
	UHunterSeekerComponent* Sent = MakeHunter(FVector(0, 1200, 90), 0.f);
	Sent->GoTo(FVector(500, 1200, 90));
	TestTrue(TEXT("Go To sends it to look"), Sent->GetState() == EHunterState::Investigating && Sent->GetGoal(Goal) && Goal.Equals(FVector(500, 1200, 90), 1.0));
	Sent->GiveUp(TEXT("Not my job."));
	TestTrue(TEXT("Give Up stops it"), Sent->GetState() == EHunterState::GivingUp && Sent->GetThought() == TEXT("Not my job.") && !Sent->GetGoal(Goal));

	// ---- Idle: wander and patrol
	UHunterSeekerComponent* Wanderer = MakeHunter(FVector(0, 1500, 90), 0.f, [](UHunterSeekerComponent* Seeker) { Seeker->WhenIdle = EHunterIdle::Wander; });
	TestEqual(TEXT("a wanderer wanders"), Wanderer->GetState(), EHunterState::Wandering);
	Wanderer->Think(1.5f);
	TestTrue(TEXT("to places near home"), Wanderer->GetGoal(Goal) && FVector::Dist2D(Goal, FVector(0, 1500, 0)) <= Wanderer->WanderRadius + 75.0);
	AActor* PointA = Box(World, FVector(0, 2000, 90), FVector(1.0));
	AActor* PointB = Box(World, FVector(800, 2000, 90), FVector(1.0));
	UHunterSeekerComponent* Guard = MakeHunter(FVector(0, 1800, 90), 0.f, [PointA, PointB](UHunterSeekerComponent* Seeker)
	{
		Seeker->WhenIdle = EHunterIdle::Patrol;
		Seeker->PatrolPoints = { PointA, PointB };
	});
	Guard->Think(0.1f);
	TestTrue(TEXT("a guard goes to its first patrol point"), Guard->GetState() == EHunterState::Patrolling && Guard->GetGoal(Goal) && Goal.Equals(PointA->GetActorLocation(), 1.0));
	MoveTo(Guard, PointA->GetActorLocation());
	Guard->Think(0.1f);
	TestTrue(TEXT("then the next"), Guard->GetGoal(Goal) && Goal.Equals(PointB->GetActorLocation(), 1.0));
	MoveTo(Guard, PointB->GetActorLocation());
	Guard->Think(0.1f);
	TestTrue(TEXT("and round again"), Guard->GetGoal(Goal) && Goal.Equals(PointA->GetActorLocation(), 1.0));

	// ---- Doors
	{
		FEditorScriptExecutionGuard AllowFunctions;   // This test world has not started play, which would otherwise stop actor functions running.
		AHunterTestDoor* Door = World->SpawnActor<AHunterTestDoor>(FVector(2000, 0, 100), FRotator::ZeroRotator);
		bool bHasAnswer = false;
		TestTrue(TEXT("an unlocked door lets a hunter pass"), UHunterLibrary::AskHunterCanPass(Door, Hunter->GetOwner(), bHasAnswer) && bHasAnswer);
		TestTrue(TEXT("and is told who is asking"), Door->AskedBy == Hunter->GetOwner());
		Door->bUnlocked = false;
		TestFalse(TEXT("a locked one does not"), UHunterLibrary::AskHunterCanPass(Door, Hunter->GetOwner(), bHasAnswer));
		TestTrue(TEXT("which is still an answer"), bHasAnswer);
		UHunterLibrary::AskHunterCanPass(PointA, Hunter->GetOwner(), bHasAnswer);
		TestFalse(TEXT("something without HunterCanPass gives no answer"), bHasAnswer);
	}

	// ---- A way found shut is avoided, by that hunter only
	{
		const FVector From(-300, 2600, 90), To(700, 2600, 90);
		FHunterCell Middle;
		Grid->FindCell(FVector(200, 2600, 90), Middle);
		Grid->BlockColumnFor(Hunter->GetOwner(), Middle.Column, 15.f);
		FHunterPath Path;
		TestTrue(TEXT("a hunter that found a square shut goes round it"), Grid->FindPath(From, To, FHunterRouteSettings(), Path, Hunter->GetOwner())
			&& !Path.Cells.ContainsByPredicate([&Middle](const FHunterCell& Cell) { return Cell.Column == Middle.Column; }));
		Grid->FindPath(From, To, FHunterRouteSettings(), Path, Sent->GetOwner());
		TestTrue(TEXT("others still go through it"), Path.Cells.ContainsByPredicate([&Middle](const FHunterCell& Cell) { return Cell.Column == Middle.Column; }));
	}

	RemoveWorld(World);
	return true;
}

#endif
