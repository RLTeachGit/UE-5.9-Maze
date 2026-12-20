/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

// Tests for the Maze Character's views: first person, third person, top down and isometric.

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/MazeCharacter.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/Material.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Rooms/RoomLevelActor.h"
#include "Maze/MazeActor.h"
#include "Tests/MazeCombatTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	UStaticMeshComponent* FindPart(AActor* Actor, const TCHAR* Name)
	{
		TArray<UStaticMeshComponent*> Parts;
		Actor->GetComponents(Parts);
		for (UStaticMeshComponent* Part : Parts)
		{
			if (Part->GetName() == Name)
			{
				return Part;
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeViewTest, "Maze.Views.Switching",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FMazeViewTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	UMazeCombatListener* Listener = NewObject<UMazeCombatListener>(World);

	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMazeCharacter* Player = World->SpawnActor<AMazeCharacter>(AMazeCharacter::StaticClass(), FVector(0, 0, 100), FRotator(0, 30, 0), Parameters);
	Player->OnViewChanged.AddDynamic(Listener, &UMazeCombatListener::ViewChanged);
	UCameraComponent* Camera = Player->FindComponentByClass<UCameraComponent>();
	USpringArmComponent* Boom = Player->FindComponentByClass<USpringArmComponent>();
	UStaticMeshComponent* Body = FindPart(Player, TEXT("Body"));
	UStaticMeshComponent* Visor = FindPart(Player, TEXT("Visor"));
	if (!TestTrue(TEXT("the character has a camera, a boom, a body and a visor"), Camera && Boom && Body && Visor))
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}

	// First person, as the project setting says by default: the camera at the eyes and no body.
	TestEqual(TEXT("first person to start"), Player->GetView(), EMazeView::FirstPerson);
	TestTrue(TEXT("first person: the camera hangs at the eyes"), Camera->GetAttachParent() == Player->GetCapsuleComponent());
	TestFalse(TEXT("first person: no body is drawn"), Body->IsVisible());
	TestTrue(TEXT("first person: the mouse turns the player"), Player->bUseControllerRotationYaw);
	TestTrue(TEXT("first person: forward is the way the player faces"), Player->GetWalkForward().Equals(Player->GetActorForwardVector(), 0.01));

	// Third person: the camera on the boom, the body showing, turning to the way it walks.
	Player->SetView(EMazeView::ThirdPerson);
	TestEqual(TEXT("Set View changes the view"), Player->GetView(), EMazeView::ThirdPerson);
	TestFalse(TEXT("Set View stops using the project's view"), Player->bUseProjectView);
	TestTrue(TEXT("third person: the camera is on the boom"), Camera->GetAttachParent() == Boom);
	TestTrue(TEXT("third person: the boom follows the mouse"), Boom->bUsePawnControlRotation);
	TestEqual(TEXT("third person: the boom is Third Person Distance long"), Boom->TargetArmLength, Player->ThirdPersonDistance);
	TestTrue(TEXT("third person: the body and visor are drawn"), Body->IsVisible() && Visor->IsVisible());
	TestTrue(TEXT("third person: the player turns to the way it walks"), !Player->bUseControllerRotationYaw && Player->GetCharacterMovement()->bOrientRotationToMovement);

	// Top down: straight down from Top Down Height, and W walks up the screen.
	Player->SetView(EMazeView::TopDown);
	TestEqual(TEXT("top down: the boom is Top Down Height long"), Boom->TargetArmLength, Player->TopDownHeight);
	TestTrue(TEXT("top down: the camera looks (nearly) straight down"), Boom->GetComponentRotation().Pitch < -85.0);
	TestFalse(TEXT("top down: the boom does not follow the mouse"), Boom->bUsePawnControlRotation);
	const FVector Up = FRotator(0.0, Boom->GetComponentRotation().Yaw, 0.0).Vector();
	TestTrue(TEXT("top down: forward is up the screen"), Player->GetWalkForward().Equals(Up, 0.01));
	TestTrue(TEXT("top down: square on to the level, at Top Down Turn"), FMath::IsNearlyEqual(Boom->GetComponentRotation().Yaw, Player->TopDownTurn, 0.1));
	Player->TurnViewAround(false);
	TestTrue(TEXT("top down: Q turns its own way by 90, leaving the isometric turn alone"),
		FMath::IsNearlyEqual(Player->TopDownTurn, 90.f, 0.01) && FMath::IsNearlyEqual(Player->IsometricTurn, 45.f, 0.01));

	// Isometric: at an angle, with a narrow lens, and Q and E turn it by 90.
	Player->SetView(EMazeView::Isometric);
	TestTrue(TEXT("isometric: looks down at Isometric Angle"), FMath::IsNearlyEqual(Boom->GetComponentRotation().Pitch, -Player->IsometricAngle, 0.1));
	TestEqual(TEXT("isometric: the narrow lens"), Camera->FieldOfView, Player->IsometricFieldOfView);
	const double Before = Player->IsometricTurn;
	Player->TurnViewAround(true);
	TestTrue(TEXT("E turns the view by 90"), FMath::IsNearlyEqual(FRotator::NormalizeAxis(Player->IsometricTurn - Before), -90.0, 0.01));
	TestTrue(TEXT("after a turn, forward is still up the screen"),
		Player->GetWalkForward().Equals(FRotator(0.0, Player->IsometricTurn, 0.0).Vector(), 0.01));

	// Next View goes round and back to first person.
	Player->NextView();
	TestEqual(TEXT("after isometric comes first person"), Player->GetView(), EMazeView::FirstPerson);
	TestTrue(TEXT("back in first person, the camera is at the eyes again"), Camera->GetAttachParent() == Player->GetCapsuleComponent() && Camera->bUsePawnControlRotation);
	TestFalse(TEXT("back in first person, no body"), Body->IsVisible());
	Player->NextView();
	TestEqual(TEXT("after first person comes third person"), Player->GetView(), EMazeView::ThirdPerson);

	// With Show Default Body off, the body stays hidden in every view.
	Player->bShowDefaultBody = false;
	Player->RefreshView();
	TestFalse(TEXT("Show Default Body off hides the body"), Body->IsVisible());

	TestEqual(TEXT("On View Changed fires once for each change, and not for a refresh"), Listener->Heard.Num(), 5);
	TestEqual(TEXT("On View Changed says the new view"), Listener->Heard.Num() > 0 ? Listener->Heard[0] : FString(), FString(TEXT("view:1")));

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeViewHideAboveTest, "Maze.Views.HideAbove",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FMazeViewHideAboveTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();

	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto Part = [&](double Height, const TCHAR* Tag, bool bTagActor = false)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FVector(1000, 0, Height), FRotator::ZeroRotator, Parameters);
		if (Tag)
		{
			if (bTagActor) { Actor->Tags.Add(Tag); }
			else { Actor->GetStaticMeshComponent()->ComponentTags.Add(Tag); }
		}
		return Actor->GetStaticMeshComponent();
	};
	UStaticMeshComponent* Roof = Part(700, TEXT("hide_in_playback"));
	UStaticMeshComponent* HandMadeCeiling = Part(650, TEXT("hide_in_playback"), true);
	UStaticMeshComponent* UpperFloor = Part(300, TEXT("hide_above_in_playback"));
	UStaticMeshComponent* GroundFloor = Part(0, TEXT("hide_above_in_playback"));
	UStaticMeshComponent* Plain = Part(400, nullptr);
	UStaticMeshComponent* HiddenAlready = Part(800, TEXT("hide_in_playback"));
	HiddenAlready->SetHiddenInGame(true);

	// The player stands on the ground: its head is at 100 + 88.
	AMazeCharacter* Player = World->SpawnActor<AMazeCharacter>(AMazeCharacter::StaticClass(), FVector(0, 0, 100), FRotator::ZeroRotator, Parameters);
	const auto Hidden = [](UStaticMeshComponent* C) { return C->bHiddenInGame != 0; };

	TestFalse(TEXT("first person: the roof is left alone"), Hidden(Roof) || Hidden(UpperFloor));

	Player->SetView(EMazeView::Isometric);
	TestTrue(TEXT("from outside: the roof is hidden"), Hidden(Roof));
	TestTrue(TEXT("from outside: an actor tagged as a roof is hidden"), Hidden(HandMadeCeiling));
	TestTrue(TEXT("from outside: the floor above the player's head is hidden"), Hidden(UpperFloor));
	TestFalse(TEXT("from outside: the floor the player stands on is not"), Hidden(GroundFloor));
	TestFalse(TEXT("from outside: untagged parts are left alone"), Hidden(Plain));
	TestEqual(TEXT("the Player Tracker's switch, Visible, is left alone"), UpperFloor->GetVisibleFlag(), true);

	// Climb up to the upper floor: it shows again.
	Player->SetActorLocation(FVector(0, 0, 400));
	Player->UpdateHiddenAbove();
	TestFalse(TEXT("upstairs: the floor under the player shows again"), Hidden(UpperFloor));
	TestTrue(TEXT("upstairs: the roof stays hidden"), Hidden(Roof));

	// Down again, then back to first person: everything this character hid is shown, and nothing else.
	Player->SetActorLocation(FVector(0, 0, 100));
	Player->UpdateHiddenAbove();
	TestTrue(TEXT("downstairs again: the floor above hides again"), Hidden(UpperFloor));
	Player->SetView(EMazeView::FirstPerson);
	TestFalse(TEXT("first person again: all shown"), Hidden(Roof) || Hidden(HandMadeCeiling) || Hidden(UpperFloor));
	TestTrue(TEXT("first person again: a part hidden by someone else stays hidden"), Hidden(HiddenAlready));

	// Untick Hide What Is Above and nothing is hidden.
	Player->bHideWhatIsAbove = false;
	Player->SetView(EMazeView::TopDown);
	TestFalse(TEXT("Hide What Is Above off: the roof stays"), Hidden(Roof));

	// Leaving the game shows everything again.
	Player->bHideWhatIsAbove = true;
	Player->RefreshView();
	TestTrue(TEXT("on again: hidden"), Hidden(Roof));
	Player->Destroy();
	TestFalse(TEXT("when the player goes, the roof comes back"), Hidden(Roof));

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeViewSeeThroughTest, "Maze.Views.SeeThrough",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FMazeViewSeeThroughTest::RunTest(const FString&)
{
	// The assets, and the walls that use them.
	UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/MazeGenerator/Materials/MPC_MazeView.MPC_MazeView"));
	UMaterial* Wall = LoadObject<UMaterial>(nullptr, TEXT("/MazeGenerator/Materials/M_MazeWall.M_MazeWall"));
	TestNotNull(TEXT("MPC_MazeView is in the plugin"), Collection);
	TestNotNull(TEXT("MF_MazeSeeThrough is in the plugin"), LoadObject<UObject>(nullptr, TEXT("/MazeGenerator/Materials/MF_MazeSeeThrough.MF_MazeSeeThrough")));
	if (!TestNotNull(TEXT("M_MazeWall is in the plugin"), Wall) || !Collection)
	{
		return false;
	}
	TestEqual(TEXT("M_MazeWall is masked, so it can have a hole"), Wall->BlendMode.GetValue(), BLEND_Masked);
	TestTrue(TEXT("M_MazeWall works on instanced walls"), Wall->bUsedWithInstancedStaticMeshes != 0);
	TestTrue(TEXT("a Room Level uses M_MazeWall when Wall Material is empty"), GetDefault<ARoomLevelActor>()->DefaultWallMaterial == Wall && !GetDefault<ARoomLevelActor>()->WallMaterial);
	TestTrue(TEXT("a Maze uses M_MazeWall when Wall Material is empty"), GetDefault<AMazeActor>()->DefaultWallMaterial == Wall);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	UMaterialParameterCollectionInstance* Values = World->GetParameterCollectionInstance(Collection);
	const auto Read = [Values](const TCHAR* Name)
	{
		FLinearColor Value = FLinearColor(-1, -1, -1, -1);
		Values->GetVectorParameterValue(FName(Name), Value);
		return Value;
	};

	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMazeCharacter* Player = World->SpawnActor<AMazeCharacter>(AMazeCharacter::StaticClass(), FVector(200, 300, 100), FRotator::ZeroRotator, Parameters);
	USpringArmComponent* Boom = Player->FindComponentByClass<USpringArmComponent>();

	TestEqual(TEXT("first person: the hole is off"), Read(TEXT("SeeThrough")).G, 0.f);
	TestFalse(TEXT("first person: no need to tick"), Player->IsActorTickEnabled());

	Player->SeeThroughSize = 180.f;
	Player->SetView(EMazeView::Isometric);
	Player->Tick(0.016f);
	const FLinearColor SeeThrough = Read(TEXT("SeeThrough"));
	TestTrue(TEXT("isometric: ticks to follow the camera"), Player->IsActorTickEnabled());
	TestEqual(TEXT("isometric: the hole is on"), SeeThrough.G, 1.f);
	TestEqual(TEXT("isometric: the hole is See Through Size"), SeeThrough.R, 180.f);
	TestTrue(TEXT("isometric: never below the player's feet"), FMath::IsNearlyEqual(SeeThrough.B, 100.f - 88.f - 5.f, 0.5f));
	TestTrue(TEXT("isometric: the material knows where the player is"), FVector(Read(TEXT("PlayerPosition"))).Equals(FVector(200, 300, 100), 0.5));

	Player->SetView(EMazeView::ThirdPerson);
	TestFalse(TEXT("third person with see-through walls: the camera is not pulled in by walls"), Boom->bDoCollisionTest);
	Player->bSeeThroughWalls = false;
	Player->RefreshView();
	TestTrue(TEXT("third person without see-through walls: the camera is pulled in front of walls"), Boom->bDoCollisionTest);
	TestEqual(TEXT("see-through walls off: the hole is off"), Read(TEXT("SeeThrough")).G, 0.f);
	Player->bSeeThroughWalls = true;
	Player->RefreshView();
	TestEqual(TEXT("on again"), Read(TEXT("SeeThrough")).G, 1.f);

	// A spare Maze Character in the level, that no one controls, must not move the player's hole.
	APlayerController* Controller = World->SpawnActor<APlayerController>(APlayerController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
	Controller->Possess(Player);
	AMazeCharacter* Spare = World->SpawnActor<AMazeCharacter>(AMazeCharacter::StaticClass(), FVector(900, 900, 100), FRotator::ZeroRotator, Parameters);
	Spare->SetView(EMazeView::ThirdPerson);
	Player->Tick(0.016f);
	Spare->Tick(0.016f);
	TestTrue(TEXT("a spare character does not move the hole"), FVector(Read(TEXT("PlayerPosition"))).Equals(FVector(200, 300, 100), 0.5));
	TestEqual(TEXT("a spare character does not turn the hole off"), Read(TEXT("SeeThrough")).G, 1.f);
	Spare->Destroy();
	TestEqual(TEXT("nor when it goes"), Read(TEXT("SeeThrough")).G, 1.f);

	Player->SetView(EMazeView::FirstPerson);
	TestEqual(TEXT("back in first person: the hole is off"), Read(TEXT("SeeThrough")).G, 0.f);
	Player->SetView(EMazeView::TopDown);
	Player->Destroy();
	TestEqual(TEXT("when the player goes: the hole is off"), Read(TEXT("SeeThrough")).G, 0.f);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
