/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "HunterLibrary.h"
#include "HunterSensesComponent.h"
#include "HunterSensing.h"
#include "HunterTargetComponent.h"
#include "HunterTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHunterSensesTest, "Hunter.Senses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHunterSensesTest::RunTest(const FString& Parameters)
{
	using namespace HunterTestWorld;

	UWorld* World = MakeWorld();

	// Something with senses: a small box facing along +X (or another way), and its senses.
	const auto MakeHunter = [World](const FVector& Where, float Yaw) -> UHunterSensesComponent*
	{
		AActor* Body = Box(World, Where, FVector(10.0));
		Body->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		Body->SetActorEnableCollision(false);   // Several hunters stand in the same place; they must not block each other's view.
		UHunterSensesComponent* Senses = NewObject<UHunterSensesComponent>(Body);
		Senses->RegisterComponent();
		return Senses;
	};
	const auto Heard = [](const UHunterSensesComponent* Senses, const FVector& Where)
	{
		FHunterNoise Noise;
		return Senses->GetLastNoiseHeard(Noise) && Noise.Location.Equals(Where, 1.0);
	};

	// Things to sense. All are made before any looking, as tagged actors are gathered twice a second at most.
	AActor* Ahead = Box(World, FVector(500, 0, 100), FVector(40.0), 0.f, TEXT("hunt_target"));
	AActor* Behind = Box(World, FVector(-500, 0, 100), FVector(40.0), 0.f, TEXT("hunt_target"));
	AActor* Hidden = Box(World, FVector(500, 800, 100), FVector(40.0), 0.f, TEXT("hunt_target"));
	AActor* Bystander = Box(World, FVector(400, -100, 100), FVector(40.0));
	Block(World, FVector(240, 300, 0), FVector(260, 1300, 300));   // A wall between the hunter and Hidden.
	AActor* Sneaky = Box(World, FVector(5000, 300, 100), FVector(40.0));
	UHunterTargetComponent* SneakyTarget = NewObject<UHunterTargetComponent>(Sneaky);
	SneakyTarget->RegisterComponent();

	// ---- Sight
	UHunterSensesComponent* Senses = MakeHunter(FVector(0, 0, 100), 0.f);
	TestTrue(TEXT("tagged actors are targets"), Senses->IsTarget(Ahead) && Senses->IsTarget(Hidden));
	TestTrue(TEXT("actors with a Hunter Target are targets"), Senses->IsTarget(Sneaky));
	TestFalse(TEXT("other actors are not"), Senses->IsTarget(Bystander));
	Senses->UpdateSenses(0.1f);
	TestTrue(TEXT("a glimpse of a target makes the hunter a little aware of it"), Senses->GetAwareness(Ahead) > 0.f && Senses->GetAwareness(Ahead) < 1.f);
	TestFalse(TEXT("but not sure it has seen it"), Senses->IsSeeing(Ahead));
	Senses->UpdateSenses(0.5f);
	TestTrue(TEXT("looking for longer, it sees the target ahead"), Senses->IsSeeing(Ahead));
	TestFalse(TEXT("not the one behind it"), Senses->IsSeeing(Behind) || Senses->GetAwareness(Behind) > 0.f);
	TestFalse(TEXT("nor the one behind a wall"), Senses->IsSeeing(Hidden) || Senses->GetAwareness(Hidden) > 0.f);
	TestFalse(TEXT("nor one out of range"), Senses->IsSeeing(Sneaky));
	TestTrue(TEXT("Get Seen Targets lists only what it sees"), Senses->GetSeenTargets() == TArray<AActor*>({ Ahead }));
	FVector Known;
	float Ago = -1.f;
	TestTrue(TEXT("it knows where it saw it"), Senses->GetLastKnownLocation(Ahead, Known, Ago) && Known.Equals(FVector(500, 0, 100), 1.0) && Ago >= 0.f);

	// Far away takes longer to notice than close by.
	{
		UHunterSensesComponent* Near = MakeHunter(FVector(200, 2000, 100), 90.f);
		UHunterSensesComponent* Far = MakeHunter(FVector(300, 2000, 100), 90.f);
		AActor* Close = Box(World, FVector(200, 2300, 100), FVector(40.0), 0.f, TEXT("hunt_target"));
		AActor* Distant = Box(World, FVector(500, 3300, 100), FVector(40.0), 0.f, TEXT("hunt_target"));
		Near->TargetTags = { TEXT("near_target") };
		Far->TargetTags = { TEXT("far_target") };
		Close->Tags = { TEXT("near_target") };
		Distant->Tags = { TEXT("far_target") };
		Near->UpdateSenses(0.1f);
		Far->UpdateSenses(0.1f);
		TestTrue(TEXT("a close target is noticed faster than a distant one"), Near->GetAwareness(Close) > Far->GetAwareness(Distant) && Far->GetAwareness(Distant) > 0.f);
	}

	// Seeing through walls.
	{
		UHunterSensesComponent* Xray = MakeHunter(FVector(0, 0, 100), 0.f);
		Xray->bNeedsLineOfSight = false;
		Xray->UpdateSenses(2.f);
		TestTrue(TEXT("without Needs Line Of Sight, it sees through the wall"), Xray->IsSeeing(Hidden));
		UHunterSensesComponent* AllRound = MakeHunter(FVector(0, 0, 100), 0.f);
		AllRound->SightAngle = 360.f;
		AllRound->UpdateSenses(2.f);
		TestTrue(TEXT("with Sight Angle 360, it sees behind itself"), AllRound->IsSeeing(Behind));
		UHunterSensesComponent* Blind = MakeHunter(FVector(0, 0, 100), 0.f);
		Blind->bCanSee = false;
		Blind->UpdateSenses(2.f);
		TestFalse(TEXT("with Can See off, it sees nothing"), Blind->IsSeeing(Ahead));
	}

	// Losing sight.
	Ahead->SetActorLocation(FVector(3000, 0, 100));
	Senses->UpdateSenses(0.1f);
	TestTrue(TEXT("a moment out of view is not enough to lose it"), Senses->IsSeeing(Ahead));
	Senses->UpdateSenses(0.3f);
	TestFalse(TEXT("but longer is"), Senses->IsSeeing(Ahead));
	TestTrue(TEXT("and it remembers where it last saw it"), Senses->GetLastKnownLocation(Ahead, Known, Ago) && Known.Equals(FVector(500, 0, 100), 1.0));
	Ahead->SetActorLocation(FVector(500, 0, 100));

	// ---- Visibility, told by the target
	{
		UHunterSensesComponent* Watcher = MakeHunter(FVector(4500, 300, 100), 0.f);
		Watcher->UpdateSenses(2.f);
		TestTrue(TEXT("a Hunter Target in plain view is seen"), Watcher->IsSeeing(Sneaky));
		SneakyTarget->Visibility = 0.2f;
		Watcher->UpdateSenses(2.f);
		TestFalse(TEXT("one that turns its Visibility down is not, at the same distance"), Watcher->IsSeeing(Sneaky));
		SneakyTarget->Visibility = 1.f;
		SneakyTarget->bHunted = false;
		TestFalse(TEXT("one that is not Hunted is not a target"), Watcher->IsTarget(Sneaky));
		SneakyTarget->bHunted = true;
	}

	// ---- Touch
	{
		UHunterSensesComponent* Feeler = MakeHunter(FVector(-430, 0, 100), 0.f);
		Feeler->TargetTags = { TEXT("hunt_target") };
		Feeler->UpdateSenses(0.1f);
		TestTrue(TEXT("a target right behind is felt, and counts as seen at once"), Feeler->IsSeeing(Behind) && Feeler->GetAwareness(Behind) >= 1.f);
		UHunterSensesComponent* Numb = MakeHunter(FVector(-430, 0, 100), 0.f);
		Numb->bCanFeel = false;
		Numb->UpdateSenses(0.1f);
		TestFalse(TEXT("with Can Feel off, it is not"), Numb->IsSeeing(Behind));
	}

	// ---- Hearing
	{
		UHunterSensesComponent* Ears = MakeHunter(FVector(0, -2000, 100), 0.f);
		const FVector Near(1000, -2000, 100);
		UHunterLibrary::ReportNoise(World, Near, 1.f, TEXT("Coin"));
		TestTrue(TEXT("a noise in range is heard"), Heard(Ears, Near));
		FHunterNoise Noise;
		Ears->GetLastNoiseHeard(Noise);
		TestEqual(TEXT("with what it was"), Noise.Description, FString(TEXT("Coin")));
		const FVector Far(-2000, -2000, 100);
		UHunterLibrary::ReportNoise(World, Far, 1.f, TEXT("Far"));
		TestFalse(TEXT("a noise out of range is not, wherever the hunter faces"), Heard(Ears, Far));
		UHunterLibrary::ReportNoise(World, Far, 2.f, TEXT("Bang"));
		TestTrue(TEXT("a louder one from there is"), Heard(Ears, Far));
		UHunterLibrary::ReportNoise(World, FVector(0, -1500, 100), 1.f, TEXT("Own"), Ears->GetOwner());
		TestFalse(TEXT("a hunter does not hear its own noises"), Heard(Ears, FVector(0, -1500, 100)));

		// Walls muffle: the wall at x 250 is between (0, 800) and (500, 800).
		UHunterSensesComponent* Muffled = MakeHunter(FVector(0, 800, 100), 0.f);
		UHunterLibrary::ReportNoise(World, FVector(800, 800, 100), 1.f, TEXT("Through a wall"));
		TestFalse(TEXT("a noise through a wall is not heard as far"), Heard(Muffled, FVector(800, 800, 100)));
		UHunterLibrary::ReportNoise(World, FVector(400, 800, 100), 1.f, TEXT("Through a wall, close"));
		TestTrue(TEXT("but is close by"), Heard(Muffled, FVector(400, 800, 100)));
		Muffled->WallMuffling = 0.f;
		UHunterLibrary::ReportNoise(World, FVector(800, 800, 100), 1.f, TEXT("Through a thin wall"));
		TestTrue(TEXT("and with Wall Muffling 0, as far as in the open"), Heard(Muffled, FVector(800, 800, 100)));

		UHunterSensesComponent* Deaf = MakeHunter(FVector(0, -2000, 100), 0.f);
		Deaf->bCanHear = false;
		UHunterLibrary::ReportNoise(World, Near + FVector(0, 1, 0), 1.f);
		TestFalse(TEXT("with Can Hear off, nothing is heard"), Heard(Deaf, Near + FVector(0, 1, 0)));

		// Hearing a target tells where it is, without seeing it.
		UHunterLibrary::ReportNoise(World, FVector(500, 800, 100), 2.f, TEXT("Cough"), Hidden);   // Loud enough to carry through the wall.
		TestTrue(TEXT("hearing a target tells it where the target is"), Senses->GetLastKnownLocation(Hidden, Known, Ago) && Known.Equals(FVector(500, 800, 100), 1.0));
		TestFalse(TEXT("but it still has not seen it"), Senses->IsSeeing(Hidden));
	}

	// ---- Footsteps, made by the target
	{
		UHunterSensesComponent* Listener = MakeHunter(FVector(5000, 0, 100), 90.f);
		SneakyTarget->TickComponent(0.2f, LEVELTICK_All, nullptr);
		Sneaky->SetActorLocation(Sneaky->GetActorLocation() + FVector(40, 0, 0));   // 200 a second: sneaking.
		SneakyTarget->TickComponent(0.2f, LEVELTICK_All, nullptr);
		FHunterNoise Noise;
		TestFalse(TEXT("moving slowly makes no noise"), Listener->GetLastNoiseHeard(Noise));
		Sneaky->SetActorLocation(Sneaky->GetActorLocation() + FVector(120, 0, 0));   // 600 a second: running.
		SneakyTarget->TickComponent(0.2f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("running makes footsteps that are heard"), Listener->GetLastNoiseHeard(Noise) && Noise.Description == TEXT("Footsteps") && Noise.Maker == Sneaky);
		const FVector Where = Sneaky->GetActorLocation();
		SneakyTarget->MakeNoise(1.f, TEXT("Sneeze"));
		TestTrue(TEXT("Make Noise reports a noise where the target is"), Listener->GetLastNoiseHeard(Noise) && Noise.Description == TEXT("Sneeze") && Noise.Location.Equals(Where, 1.0));
	}

	TestTrue(TEXT("the world knows every hunter's senses"), World->GetSubsystem<UHunterSensing>()->GetAllSenses().Contains(Senses));
	RemoveWorld(World);
	return true;
}

#endif
