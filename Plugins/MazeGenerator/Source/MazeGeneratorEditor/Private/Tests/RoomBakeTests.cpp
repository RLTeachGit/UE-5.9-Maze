/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TargetPoint.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Map/MazeMapData.h"
#include "MazeLevelBaker.h"
#include "Rooms/RoomLayout.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomBakeFloorsTest, "Maze.Rooms.BakeFloors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomBakeFloorsTest::RunTest(const FString& Parameters)
{
	// Two floors, four arrows of stairs between them, the end upstairs.
	const FString Text =
		TEXT("#,#,#,#,#,#,#,#,#\n")
		TEXT("#,S,.,.,.,.,.,.,#\n")
		TEXT("#,.,>,>,>,>,.,.,#\n")
		TEXT("#,.,.,.,.,.,.,P1,#\n")
		TEXT("#,#,#,#,#,#,#,#,#\n")
		TEXT("FLOOR\n")
		TEXT("#,#,#,#,#,#,#,#,#\n")
		TEXT("#,.,.,.,.,.,.,.,#\n")
		TEXT("#,.,.,.,.,.,.,.,#\n")
		TEXT("#,.,.,.,.,.,E1,X,#\n")
		TEXT("#,#,#,#,#,#,#,#,#\n");
	FString Error;
	URoomLayout* Layout = URoomLayout::CreateRoomLayout(nullptr, 1, 1);
	if (!TestTrue(TEXT("the plan loads"), Layout->FromFloorPlanText(Text, Error)) || !TestEqual(TEXT("with two floors"), Layout->GetNumFloors(), 2))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Editor);
	Context.SetCurrentWorld(World);

	FRoomBakeParams Params;
	Params.Layout = Layout;
	Params.WallThickness = 20.f;
	Params.bRoof = true;
	MazeLevelBaker::SpawnRoomsInWorld(World, Params);

	const double Step = 320.0;   // A wall of 300 and a slab of 20.
	int32 UpperWalls = 0, LowerWalls = 0, Steps = 0, SolidSteps = 0, Blockers = 0, HiddenBlockers = 0, Rails = 0, RailsUpstairs = 0, UpperFloors = 0, Roofs = 0, LowerRoofs = 0;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		const FString Label = It->GetActorLabel();
		const double Height = It->GetActorLocation().Z;
		const UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
		if (Label.StartsWith(TEXT("F2_Wall_"))) { ++UpperWalls; TestTrue(TEXT("upper walls are upstairs"), Height >= Step - 1.0); }
		else if (Label.StartsWith(TEXT("Wall_"))) { ++LowerWalls; TestTrue(TEXT("ground walls are downstairs"), Height < Step); }
		else if (Label.StartsWith(TEXT("F2_Floor_"))) { ++UpperFloors; }
		else if (Label.StartsWith(TEXT("F2_Roof_"))) { ++Roofs; }
		else if (Label.StartsWith(TEXT("Roof_"))) { ++LowerRoofs; }
		else if (Label.StartsWith(TEXT("Step_"))) { ++Steps; SolidSteps += Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? 1 : 0; }
		else if (Label.StartsWith(TEXT("StairBlocker_"))) { ++Blockers; HiddenBlockers += (!Mesh->IsVisible() && Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision) ? 1 : 0; }
		else if (Label.StartsWith(TEXT("StairRail_"))) { ++Rails; RailsUpstairs += Height >= Step - 1.0 ? 1 : 0; }
	}
	TestTrue(TEXT("both floors have walls"), LowerWalls > 0 && UpperWalls > 0);
	TestEqual(TEXT("the upper floor has a slab, with the stairs' opening cut out"), UpperFloors, Layout->GetFloor(1)->GetSlabRects().Num());
	TestTrue(TEXT("only the top floor has a roof"), Roofs > 0 && LowerRoofs == 0);
	TestEqual(TEXT("sixteen steps, to look at only"), Steps, 16);
	TestEqual(TEXT("none of them solid"), SolidSteps, 0);
	TestEqual(TEXT("a hidden slope and blocks to walk on"), Blockers, 16);
	TestEqual(TEXT("all hidden and solid"), HiddenBlockers, Blockers);
	TestEqual(TEXT("rails along both sides and the bottom end of the opening"), Rails, 9);
	TestEqual(TEXT("all upstairs"), RailsUpstairs, Rails);

	bool bEndUpstairs = false, bEnemyUpstairs = false, bPickupDownstairs = false;
	for (TActorIterator<ATargetPoint> It(World); It; ++It)
	{
		const double Height = It->GetActorLocation().Z;
		bEndUpstairs |= It->ActorHasTag(TEXT("MazeExit")) && FMath::IsNearlyEqual(Height, Step + 100.0, 1.0);
		bEnemyUpstairs |= It->ActorHasTag(TEXT("Enemy1")) && FMath::IsNearlyEqual(Height, Step + 100.0, 1.0);
		bPickupDownstairs |= It->ActorHasTag(TEXT("Pickup1")) && FMath::IsNearlyEqual(Height, 100.0, 1.0);
	}
	TestTrue(TEXT("the exit is upstairs"), bEndUpstairs);
	TestTrue(TEXT("so is the enemy drawn there"), bEnemyUpstairs);
	TestTrue(TEXT("the pickup is on the ground floor"), bPickupDownstairs);
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		TestTrue(TEXT("the player starts on the ground floor"), FMath::IsNearlyEqual(It->GetActorLocation().Z, 100.0, 1.0));
	}
	bool bMapData = false;
	for (TActorIterator<AMazeMapData> It(World); It; ++It)
	{
		bMapData = It->RoomLayout && It->RoomLayout->GetNumFloors() == 2 && FMath::IsNearlyEqual(It->FloorHeight, 320.f, 0.01f);
	}
	TestTrue(TEXT("the map is told about both floors and how far apart they are"), bMapData);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
