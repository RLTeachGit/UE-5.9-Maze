/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "Player/MazeInputSettings.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Templates/SubclassOf.h"
#include "Maze/MazeGrid.h"
#include "Maze/MazeAlgorithm.h"
#include "Maze/MazeLibrary.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags MazeTestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;

	TArray<TSubclassOf<UMazeAlgorithm>> BuiltInAlgorithms()
	{
		return {
			UMazeAlgorithm_RecursiveBacktracker::StaticClass(),
			UMazeAlgorithm_Prim::StaticClass(),
			UMazeAlgorithm_Kruskal::StaticClass()
		};
	}

	FString MaskString(const UMazeGrid* Grid)
	{
		FString Result;
		for (const FMazeCell& Cell : Grid->GetAllCells())
		{
			Result.AppendInt(Grid->GetCellOpenMask(Cell.Coord));
			Result.AppendChar(TEXT(','));
		}
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeStickTest, "Maze.Player.StickShaping", MazeTestFlags)
bool FMazeStickTest::RunTest(const FString&)
{
	FMazeLookSettings Look;
	Look.StickDeadZone = 0.2f;
	Look.StickCurve = 2.f;
	TestTrue(TEXT("A small push inside the dead zone does nothing"), Look.ShapeStick(FVector2D(0.1, -0.1)).IsZero());
	TestTrue(TEXT("A full push gives full speed"), Look.ShapeStick(FVector2D(1.0, 0.0)).Equals(FVector2D(1.0, 0.0), 1e-6));
	// Half way between the dead zone and the edge is 0.5, and 0.5 squared is 0.25.
	TestTrue(TEXT("A half push is gentle"), Look.ShapeStick(FVector2D(0.0, -0.6)).Equals(FVector2D(0.0, -0.25), 1e-6));
	TestTrue(TEXT("A corner push is no faster than full"), Look.ShapeStick(FVector2D(1.0, 1.0)).Size() <= 1.0 + 1e-6);
	Look.StickCurve = 1.f;
	TestTrue(TEXT("Curve 1 is even"), Look.ShapeStick(FVector2D(0.6, 0.0)).Equals(FVector2D(0.5, 0.0), 1e-6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazePerfectTest, "Maze.Algorithms.PerfectMaze", MazeTestFlags)
bool FMazePerfectTest::RunTest(const FString& Parameters)
{
	const FIntPoint Sizes[] = { FIntPoint(1, 1), FIntPoint(1, 7), FIntPoint(2, 2), FIntPoint(10, 10), FIntPoint(37, 23), FIntPoint(120, 120) };

	for (const TSubclassOf<UMazeAlgorithm>& Algorithm : BuiltInAlgorithms())
	{
		for (const FIntPoint& Size : Sizes)
		{
			UMazeGrid* Grid = UMazeGrid::CreateMazeGrid(nullptr, Size.X, Size.Y);
			const FString What = FString::Printf(TEXT("%s %dx%d"), *Algorithm->GetName(), Size.X, Size.Y);

			TestTrue(What + TEXT(": ran"), UMazeAlgorithm::GenerateMazeGrid(Grid, Algorithm, 42));
			TestTrue(What + TEXT(": every cell reachable"), Grid->IsFullyConnected());
			TestEqual(What + TEXT(": passages == cells - 1"), Grid->GetNumPassages(), Grid->GetNumCells() - 1);
			TestEqual(What + TEXT(": one step per passage"), Grid->GetSteps().Num(), Grid->GetNumPassages());

			const TArray<FIntPoint> Path = Grid->FindPath(Grid->StartCell, Grid->EndCell);
			TestTrue(What + TEXT(": start to end has a route"), Path.Num() > 0 && Path[0] == Grid->StartCell && Path.Last() == Grid->EndCell);

			// Each step of the route must be a real passage between neighbours.
			bool bRouteIsWalkable = true;
			for (int32 Index = 1; Index < Path.Num(); ++Index)
			{
				EMazeDirection Direction;
				bRouteIsWalkable &= UMazeGrid::GetDirectionBetween(Path[Index - 1], Path[Index], Direction) && !Grid->HasWall(Path[Index - 1], Direction);
			}
			TestTrue(What + TEXT(": route does not pass through walls"), bRouteIsWalkable);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeSeedTest, "Maze.Algorithms.SeedIsRepeatable", MazeTestFlags)
bool FMazeSeedTest::RunTest(const FString& Parameters)
{
	for (const TSubclassOf<UMazeAlgorithm>& Algorithm : BuiltInAlgorithms())
	{
		UMazeGrid* A = UMazeGrid::CreateMazeGrid(nullptr, 20, 15);
		UMazeGrid* B = UMazeGrid::CreateMazeGrid(nullptr, 20, 15);
		UMazeGrid* C = UMazeGrid::CreateMazeGrid(nullptr, 20, 15);
		UMazeAlgorithm::GenerateMazeGrid(A, Algorithm, 1234);
		UMazeAlgorithm::GenerateMazeGrid(B, Algorithm, 1234);
		UMazeAlgorithm::GenerateMazeGrid(C, Algorithm, 1235);

		TestEqual(Algorithm->GetName() + TEXT(": same seed, same maze"), MaskString(A), MaskString(B));
		TestNotEqual(Algorithm->GetName() + TEXT(": different seed, different maze"), MaskString(A), MaskString(C));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeGridTest, "Maze.Grid.CarveAndQuery", MazeTestFlags)
bool FMazeGridTest::RunTest(const FString& Parameters)
{
	UMazeGrid* Grid = UMazeGrid::CreateMazeGrid(nullptr, 3, 2);

	TestTrue(TEXT("new grid has walls"), Grid->HasWall(FIntPoint(0, 0), EMazeDirection::East));
	TestFalse(TEXT("cannot carve out of the grid"), Grid->CarvePassage(FIntPoint(0, 0), EMazeDirection::West));
	TestTrue(TEXT("carve east"), Grid->CarvePassage(FIntPoint(0, 0), EMazeDirection::East));
	TestFalse(TEXT("carving twice changes nothing"), Grid->CarvePassage(FIntPoint(0, 0), EMazeDirection::East));
	TestFalse(TEXT("wall gone from this side"), Grid->HasWall(FIntPoint(0, 0), EMazeDirection::East));
	TestFalse(TEXT("wall gone from the other side"), Grid->HasWall(FIntPoint(1, 0), EMazeDirection::West));
	TestEqual(TEXT("one step recorded"), Grid->GetSteps().Num(), 1);
	TestEqual(TEXT("no route to an unjoined cell"), Grid->FindPath(FIntPoint(0, 0), FIntPoint(2, 1)).Num(), 0);
	TestEqual(TEXT("route to the joined cell"), Grid->FindPath(FIntPoint(0, 0), FIntPoint(1, 0)).Num(), 2);

	// 3x2 with one passage: 7 inner walls minus 1, plus 10 outer walls.
	TestEqual(TEXT("wall count"), Grid->GetWallSegments(400.f, 40.f).Num(), 16);
	TestEqual(TEXT("post count"), Grid->GetPostLocations(400.f).Num(), 12);

	TestTrue(TEXT("add wall back"), Grid->AddWall(FIntPoint(1, 0), EMazeDirection::West));
	TestTrue(TEXT("wall is back"), Grid->HasWall(FIntPoint(0, 0), EMazeDirection::East));

	TestEqual(TEXT("cell to location and back"), UMazeGrid::LocalLocationToCell(UMazeGrid::CellToLocalLocation(FIntPoint(4, 7), 250.f), 250.f), FIntPoint(4, 7));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeFileTest, "Maze.File.RoundTrip", MazeTestFlags)
bool FMazeFileTest::RunTest(const FString& Parameters)
{
	UMazeGrid* Original = UMazeGrid::CreateMazeGrid(nullptr, 17, 9);
	UMazeAlgorithm::GenerateMazeGrid(Original, UMazeAlgorithm_Prim::StaticClass(), 99);
	Original->StartCell = FIntPoint(3, 4);
	Original->EndCell = FIntPoint(16, 0);

	FMazeBuildSettings Settings;
	Settings.CellSize = 250.f;
	Settings.WallHeight = 180.f;
	Settings.WallThickness = 25.f;
	Settings.Seed = 99;
	Settings.AlgorithmName = TEXT("MazeAlgorithm_Prim");

	// Text round trip.
	const FString Json = UMazeLibrary::MazeToJsonString(Original, Settings);
	UMazeGrid* Loaded = UMazeGrid::CreateMazeGrid(nullptr, 1, 1);
	FMazeBuildSettings LoadedSettings;
	FString Error;
	TestTrue(TEXT("json parses"), UMazeLibrary::MazeFromJsonString(Json, Loaded, LoadedSettings, Error));
	TestEqual(TEXT("walls survive"), MaskString(Loaded), MaskString(Original));
	TestEqual(TEXT("width survives"), Loaded->GetWidth(), 17);
	TestEqual(TEXT("height survives"), Loaded->GetHeight(), 9);
	TestEqual(TEXT("start survives"), Loaded->StartCell, Original->StartCell);
	TestEqual(TEXT("end survives"), Loaded->EndCell, Original->EndCell);
	TestEqual(TEXT("cell size survives"), LoadedSettings.CellSize, 250.f);
	TestEqual(TEXT("wall height survives"), LoadedSettings.WallHeight, 180.f);
	TestEqual(TEXT("wall thickness survives"), LoadedSettings.WallThickness, 25.f);
	TestEqual(TEXT("seed survives"), LoadedSettings.Seed, 99);
	TestEqual(TEXT("algorithm name survives"), LoadedSettings.AlgorithmName, FString(TEXT("MazeAlgorithm_Prim")));

	// File round trip.
	const FString FileName = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("MazeTests"), TEXT("RoundTrip.json"));
	FString FullPath;
	TestTrue(TEXT("file written"), UMazeLibrary::ExportMazeToFile(Original, Settings, FileName, FullPath));
	bool bSuccess = false;
	UMazeGrid* FromFile = UMazeLibrary::ImportMazeFromFile(nullptr, FileName, LoadedSettings, bSuccess);
	TestTrue(TEXT("file read"), bSuccess && FromFile != nullptr);
	if (FromFile)
	{
		TestEqual(TEXT("walls survive the file"), MaskString(FromFile), MaskString(Original));
	}
	IFileManager::Get().Delete(*FullPath);

	// Bad input is refused with a reason rather than crashing.
	TestFalse(TEXT("rejects non-json"), UMazeLibrary::MazeFromJsonString(TEXT("not json"), Loaded, LoadedSettings, Error));
	TestFalse(TEXT("rejects other json"), UMazeLibrary::MazeFromJsonString(TEXT("{\"hello\":1}"), Loaded, LoadedSettings, Error));
	TestFalse(TEXT("rejects wrong row count"),
		UMazeLibrary::MazeFromJsonString(TEXT("{\"format\":\"UEMaze\",\"version\":1,\"width\":2,\"height\":2,\"rows\":[\"00\"]}"), Loaded, LoadedSettings, Error));
	TestFalse(TEXT("rejects bad digit"),
		UMazeLibrary::MazeFromJsonString(TEXT("{\"format\":\"UEMaze\",\"version\":1,\"width\":2,\"height\":1,\"rows\":[\"0Z\"]}"), Loaded, LoadedSettings, Error));
	TestTrue(TEXT("error text is filled in"), !Error.IsEmpty());

	// A hand-edited file where only one side of a wall was opened is repaired, and edge openings are closed.
	TestTrue(TEXT("accepts one-sided edit"),
		UMazeLibrary::MazeFromJsonString(TEXT("{\"format\":\"UEMaze\",\"version\":1,\"width\":2,\"height\":1,\"rows\":[\"A0\"]}"), Loaded, LoadedSettings, Error));
	TestFalse(TEXT("passage opened from both sides"), Loaded->HasWall(FIntPoint(1, 0), EMazeDirection::West));
	TestTrue(TEXT("outer edge stays closed"), Loaded->HasWall(FIntPoint(0, 0), EMazeDirection::West));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#if WITH_DEV_AUTOMATION_TESTS

#include "Maze/MazeActor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeActorTest, "Maze.Actor.BuildAndPlayback", MazeTestFlags)
bool FMazeActorTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	AMazeActor* Maze = World->SpawnActor<AMazeActor>();
	TestNotNull(TEXT("actor spawned"), Maze);
	if (Maze)
	{
		auto CountInstances = [Maze](const TCHAR* ComponentName)
		{
			TInlineComponentArray<UInstancedStaticMeshComponent*> Components(Maze);
			for (const UInstancedStaticMeshComponent* Component : Components)
			{
				if (Component->GetName() == ComponentName)
				{
					return Component->GetInstanceCount();
				}
			}
			return -1;
		};

		// Default 10x10: 180 inner walls - 99 passages + 40 outer walls = 121 walls, plus 121 posts.
		TestNotNull(TEXT("grid made on spawn"), Maze->GetGrid());
		TestEqual(TEXT("wall and post instances"), CountInstances(TEXT("WallInstances")), 242);
		TestEqual(TEXT("floor instances"), CountInstances(TEXT("FloorInstances")), 100);
		TestEqual(TEXT("solution ends at the far corner"), Maze->GetSolutionPath().Last(), Maze->GetCellWorldLocation(FIntPoint(9, 9)));

		FIntPoint Cell;
		TestTrue(TEXT("world location maps to a cell"), Maze->GetCellAtWorldLocation(Maze->GetCellWorldLocation(FIntPoint(3, 6)) + FVector(150.0, -150.0, 0.0), Cell));
		TestEqual(TEXT("and to the right cell"), Cell, FIntPoint(3, 6));

		// Playback starts with every wall standing, carves in step, then ends on the finished maze.
		Maze->PlayGeneration(1000.f);
		TestTrue(TEXT("playing"), Maze->IsPlayingGeneration());
		TestEqual(TEXT("all walls standing at the start"), CountInstances(TEXT("WallInstances")), 220 + 121);
		Maze->Tick(0.0105f);
		TestTrue(TEXT("still playing after 10 steps"), Maze->IsPlayingGeneration());
		Maze->Tick(1.f);
		TestFalse(TEXT("finished after the rest"), Maze->IsPlayingGeneration());
		TestEqual(TEXT("finished maze shown"), CountInstances(TEXT("WallInstances")), 242);

		// The debug line can be switched on and off, including across a regenerate.
		Maze->SetShowSolutionPath(true);
		Maze->GenerateMaze();
		Maze->SetShowSolutionPath(false);

		// A different size and algorithm through the same path.
		Maze->Width = 4;
		Maze->Height = 3;
		Maze->Algorithm = UMazeAlgorithm_Kruskal::StaticClass();
		Maze->GenerateMaze();
		TestEqual(TEXT("4x3 walls and posts"), CountInstances(TEXT("WallInstances")), (17 - 11 + 14) + 20);
		TestEqual(TEXT("4x3 floor"), CountInstances(TEXT("FloorInstances")), 12);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#if WITH_DEV_AUTOMATION_TESTS

#include "Player/MazeCharacter.h"
#include "Player/MazeGameMode.h"
#include "Map/MazeMapData.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazePlayerTest, "Maze.Player.CharacterAndStart", MazeTestFlags)
bool FMazePlayerTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	// The game mode hands out the walking character, not the default flying pawn.
	TestTrue(TEXT("game mode uses Maze Character"), GetDefault<AMazeGameMode>()->DefaultPawnClass == AMazeCharacter::StaticClass());

	AMazeCharacter* Character = World->SpawnActor<AMazeCharacter>(FVector(0.0, 0.0, 500.0), FRotator::ZeroRotator);
	TestNotNull(TEXT("character spawned"), Character);
	if (Character)
	{
		TestTrue(TEXT("has a capsule that blocks"), Character->GetCapsuleComponent()->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
		TestTrue(TEXT("walks rather than flies"), Character->GetCharacterMovement()->DefaultLandMovementMode == MOVE_Walking);
		// The highest point of a jump is v^2 / 2g, which must stay well below the default 300 unit walls.
		const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		const float JumpHeight = FMath::Square(Movement->JumpZVelocity) / (2.f * FMath::Abs(Movement->GetGravityZ()));
		TestTrue(TEXT("cannot jump over a wall"), JumpHeight < 150.f);
	}

	// The player starts standing in the maze's start cell, wherever the maze has been placed.
	AMazeActor* Maze = World->SpawnActor<AMazeActor>(FVector(1000.0, 2000.0, 50.0), FRotator::ZeroRotator);
	if (Maze)
	{
		Maze->StartCell = FIntPoint(2, 3);
		const FVector Start = Maze->GetPlayerStartTransform().GetLocation();
		TestEqual(TEXT("start location"), Start, FVector(1000.0 + 2 * 400.0, 2000.0 + 3 * 400.0, 150.0));
		Maze->StartCell = FIntPoint(-5, 9999);
		TestEqual(TEXT("out of range start is moved into the maze"), Maze->GetPlayerStartTransform().GetLocation(), FVector(1000.0, 2000.0 + 9 * 400.0, 150.0));

		// The start and end markers sit on the floor of their cells, and can be switched off.
		Maze->StartCell = FIntPoint(2, 3);
		Maze->GenerateMaze();
		TArray<UStaticMeshComponent*> Parts;
		Maze->GetComponents<UStaticMeshComponent>(Parts);
		const auto FindPart = [&Parts](const TCHAR* Name) -> UStaticMeshComponent*
		{
			for (UStaticMeshComponent* Part : Parts)
			{
				if (Part->GetName() == Name) { return Part; }
			}
			return nullptr;
		};
		UStaticMeshComponent* StartPad = FindPart(TEXT("StartMarkerPad"));
		UStaticMeshComponent* EndPad = FindPart(TEXT("EndMarkerPad"));
		UStaticMeshComponent* EndBeacon = FindPart(TEXT("EndMarkerBeacon"));
		TestTrue(TEXT("marker parts exist"), StartPad && EndPad && EndBeacon);
		if (StartPad && EndPad && EndBeacon)
		{
			TestTrue(TEXT("start marker is in the start cell"), StartPad->GetComponentLocation().Equals(Maze->GetCellWorldLocation(FIntPoint(2, 3)), 5.0));
			TestTrue(TEXT("end marker is in the far corner"), EndPad->GetComponentLocation().Equals(Maze->GetCellWorldLocation(FIntPoint(9, 9)), 5.0));
			TestTrue(TEXT("markers are shown"), StartPad->IsVisible() && EndBeacon->IsVisible());
			TestTrue(TEXT("markers never block the player"), StartPad->GetCollisionEnabled() == ECollisionEnabled::NoCollision && EndBeacon->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
			TestTrue(TEXT("beacon stands taller than the walls"), EndBeacon->Bounds.GetBox().Max.Z > Maze->GetActorLocation().Z + Maze->WallHeight);
			Maze->MarkerBeaconHeight = 0.f;
			Maze->GenerateMaze();
			TestTrue(TEXT("zero height leaves only the pad"), EndPad->IsVisible() && !EndBeacon->IsVisible());
			Maze->SetShowStartAndEndMarkers(false);
			TestTrue(TEXT("markers can be hidden"), !StartPad->IsVisible() && !EndPad->IsVisible());
		}

		// A flying player is swapped for a walking character in the start cell; a walking one is left alone.
		Maze->StartCell = FIntPoint(1, 1);
		APlayerController* Player = World->SpawnActor<APlayerController>();
		APawn* Flyer = World->SpawnActor<ADefaultPawn>(FVector(0.0, 0.0, 5000.0), FRotator::ZeroRotator);
		Player->Possess(Flyer);
		ACharacter* Walker = Maze->GivePlayerMazeCharacter(Player);
		TestNotNull(TEXT("flying player given a character"), Walker);
		TestTrue(TEXT("player now controls the character"), Walker && Player->GetPawn() == Walker);
		TestTrue(TEXT("character is in the start cell"), Walker && Walker->GetActorLocation().Equals(Maze->GetPlayerStartTransform().GetLocation(), 60.0));
		TestNull(TEXT("walking player is left alone"), Maze->GivePlayerMazeCharacter(Player));

		// Baked levels keep the layout in a Maze Map Data actor, without the carving history.
		AMazeMapData* MapData = World->SpawnActor<AMazeMapData>();
		MapData->SetMaze(Maze->GetGrid(), 250.f);
		TestEqual(TEXT("map data keeps the walls"), MaskString(MapData->Grid), MaskString(Maze->GetGrid()));
		TestEqual(TEXT("map data drops the steps"), MapData->Grid->GetSteps().Num(), 0);
		TestEqual(TEXT("map data keeps the cell size"), MapData->CellSize, 250.f);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
