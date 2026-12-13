/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "MazeLevelBaker.h"
#include "Maze/MazeGrid.h"
#include "Maze/MazeLibrary.h"
#include "Player/MazeGameMode.h"
#include "Map/MazeMapData.h"
#include "Maze/MazeMarker.h"
#include "GameFramework/WorldSettings.h"

#include "Editor.h"
#include "LevelEditorSubsystem.h"
#include "Misc/ScopedSlowTask.h"
#include "Misc/PackageName.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/TargetPoint.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInterface.h"

#define LOCTEXT_NAMESPACE "MazeLevelBaker"

AStaticMeshActor* MazeLevelBaker::SpawnMeshActor(UWorld* World, const FTransform& Transform, UStaticMesh* Mesh, UMaterialInterface* Material, const FString& Label, const FName& Folder)
{
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, SpawnParameters);
	if (Actor)
	{
		UStaticMeshComponent* Component = Actor->GetStaticMeshComponent();
		Component->SetStaticMesh(Mesh);
		if (Material)
		{
			Component->SetMaterial(0, Material);
		}
		Actor->SetActorLabel(Label);
		Actor->SetFolderPath(Folder);
	}
	return Actor;
}

namespace
{
	float DirectionToYaw(EMazeDirection Direction)
	{
		switch (Direction)
		{
		case EMazeDirection::North: return 90.f;    // +Y
		case EMazeDirection::East:  return 0.f;     // +X
		case EMazeDirection::South: return -90.f;   // -Y
		default:                    return 180.f;   // -X
		}
	}
}

bool MazeLevelBaker::BakeToNewLevel(const FMazeBakeParams& Params, const FString& LevelPath, FText& OutError)
{
	if (!Params.Grid || Params.Grid->GetNumCells() == 0)
	{
		OutError = LOCTEXT("NoGrid", "There is no maze to bake.");
		return false;
	}
	if (!GEditor)
	{
		OutError = LOCTEXT("NoEditor", "Baking a level only works in the editor.");
		return false;
	}
	if (GEditor->PlayWorld)
	{
		OutError = LOCTEXT("InPIE", "Stop Play In Editor before baking a maze to a level.");
		return false;
	}

	const FString PackageName = FPackageName::ObjectPathToPackageName(LevelPath);
	if (!FPackageName::IsValidLongPackageName(PackageName))
	{
		OutError = FText::Format(LOCTEXT("BadPath", "\"{0}\" is not a valid place for a level. Use a path such as /Game/Mazes/MyMaze."), FText::FromString(LevelPath));
		return false;
	}
	if (FPackageName::DoesPackageExist(PackageName))
	{
		OutError = FText::Format(LOCTEXT("Exists", "There is already an asset at {0}. Choose a different name."), FText::FromString(PackageName));
		return false;
	}

	// Creating the new level unloads the current one, which may own the grid we were given.
	// Work from a private copy and hold on to the meshes so nothing disappears underneath us.
	TStrongObjectPtr<UMazeGrid> Grid(NewObject<UMazeGrid>(GetTransientPackage()));
	Grid->CopyFrom(Params.Grid);

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	TStrongObjectPtr<UStaticMesh> WallMesh(Params.WallMesh ? Params.WallMesh : Cube);
	TStrongObjectPtr<UStaticMesh> FloorMesh(Params.FloorMesh ? Params.FloorMesh : Cube);
	TStrongObjectPtr<UMaterialInterface> WallMaterial(Params.WallMaterial);
	TStrongObjectPtr<UMaterialInterface> FloorMaterial(Params.FloorMaterial);
	TStrongObjectPtr<UMaterialInterface> MarkerMaterial(Params.MarkerMaterial);
	const FMazeBuildSettings Settings = Params.Settings;
	const bool bMarkers = Params.bMarkers;
	const FLinearColor StartMarkerColor = Params.StartMarkerColor;
	const FLinearColor EndMarkerColor = Params.EndMarkerColor;
	const float MarkerBeaconHeight = Params.MarkerBeaconHeight;

	ULevelEditorSubsystem* LevelEditor = GEditor->GetEditorSubsystem<ULevelEditorSubsystem>();
	if (!LevelEditor || !LevelEditor->NewLevel(PackageName))
	{
		OutError = FText::Format(LOCTEXT("NewLevelFailed", "Could not create a new level at {0}. The Output Log has the details."), FText::FromString(PackageName));
		return false;
	}

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		OutError = LOCTEXT("NoWorld", "The new level was created but could not be opened.");
		return false;
	}

	const TArray<FMazeWallSegment> Segments = Grid->GetWallSegments(Settings.CellSize, Settings.WallThickness);
	const TArray<FVector> Posts = Grid->GetPostLocations(Settings.CellSize);

	FScopedSlowTask Progress(Segments.Num() + Posts.Num() + 2, LOCTEXT("Baking", "Building maze level..."));
	Progress.MakeDialog();

	// Floor: one slab under the whole maze, with its top surface at Z = 0.
	Progress.EnterProgressFrame();
	if (FloorMesh.IsValid())
	{
		SpawnMeshActor(World, UMazeLibrary::GetFloorSlabTransform(Grid.Get(), FloorMesh.Get(), Settings.CellSize),
			FloorMesh.Get(), FloorMaterial.Get(), TEXT("Maze_Floor"), TEXT("Maze"));
	}

	// Walls: one actor each, so they can be moved, swapped or deleted by hand afterwards.
	if (WallMesh.IsValid())
	{
		static const TCHAR* SideNames[] = { TEXT("N"), TEXT("E"), TEXT("S"), TEXT("W") };
		for (const FMazeWallSegment& Segment : Segments)
		{
			Progress.EnterProgressFrame();
			const FString Label = FString::Printf(TEXT("Wall_%d_%d_%s"), Segment.Cell.X, Segment.Cell.Y, SideNames[(int32)Segment.Side]);
			SpawnMeshActor(World, UMazeLibrary::GetWallTransform(Segment, WallMesh.Get(), Settings.WallThickness, Settings.WallHeight),
				WallMesh.Get(), WallMaterial.Get(), Label, TEXT("Maze/Walls"));
		}

		int32 PostNumber = 0;
		for (const FVector& Post : Posts)
		{
			Progress.EnterProgressFrame();
			SpawnMeshActor(World, UMazeLibrary::GetPostTransform(Post, WallMesh.Get(), Settings.WallThickness, Settings.WallHeight),
				WallMesh.Get(), WallMaterial.Get(), FString::Printf(TEXT("Post_%d"), PostNumber++), TEXT("Maze/Posts"));
		}
	}

	Progress.EnterProgressFrame();

	// Player Start in the start cell, facing along the first open passage.
	{
		float Yaw = 0.f;
		const TArray<FIntPoint> Exits = Grid->GetOpenNeighbours(Grid->StartCell);
		EMazeDirection Facing;
		if (Exits.Num() > 0 && UMazeGrid::GetDirectionBetween(Grid->StartCell, Exits[0], Facing))
		{
			Yaw = DirectionToYaw(Facing);
		}
		const FVector Location = UMazeGrid::CellToLocalLocation(Grid->StartCell, Settings.CellSize) + FVector(0.0, 0.0, 100.0);
		if (APlayerStart* PlayerStart = World->SpawnActor<APlayerStart>(Location, FRotator(0.f, Yaw, 0.f)))
		{
			PlayerStart->SetActorLabel(TEXT("Maze_PlayerStart"));
			PlayerStart->SetFolderPath(TEXT("Maze"));
		}
	}

	// A marker at the goal, for students to attach their own win condition to.
	{
		const FVector Location = UMazeGrid::CellToLocalLocation(Grid->EndCell, Settings.CellSize) + FVector(0.0, 0.0, 100.0);
		if (ATargetPoint* Exit = World->SpawnActor<ATargetPoint>(Location, FRotator::ZeroRotator))
		{
			Exit->SetActorLabel(TEXT("Maze_Exit"));
			Exit->SetFolderPath(TEXT("Maze"));
			Exit->Tags.Add(TEXT("MazeExit"));
		}
	}

	// Coloured markers in the start and end cells, the same as the Maze actor shows.
	if (bMarkers)
	{
		const auto SpawnMarker = [&](FIntPoint Cell, const FLinearColor& Color, const TCHAR* Label)
		{
			if (AMazeMarker* Marker = World->SpawnActor<AMazeMarker>(UMazeGrid::CellToLocalLocation(Cell, Settings.CellSize), FRotator::ZeroRotator))
			{
				Marker->Color = Color;
				Marker->PadRadius = FMath::Max((Settings.CellSize - Settings.WallThickness) * 0.3f, 1.f);
				Marker->BeaconHeight = MarkerBeaconHeight;
				if (MarkerMaterial.IsValid())
				{
					Marker->MarkerMaterial = MarkerMaterial.Get();
				}
				Marker->UpdateMarker();
				Marker->SetActorLabel(Label);
				Marker->SetFolderPath(TEXT("Maze"));
			}
		};
		SpawnMarker(Grid->StartCell, StartMarkerColor, TEXT("Maze_StartMarker"));
		SpawnMarker(Grid->EndCell, EndMarkerColor, TEXT("Maze_EndMarker"));
	}

	// The maze layout, so the Maze Map widget still works in the baked level.
	if (AMazeMapData* MapData = World->SpawnActor<AMazeMapData>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		MapData->SetMaze(Grid.Get(), Settings.CellSize);
		MapData->SetActorLabel(TEXT("Maze_MapData"));
		MapData->SetFolderPath(TEXT("Maze"));
	}

	// Play as a walking Maze Character, so the player cannot fly over the walls.
	if (AWorldSettings* WorldSettings = World->GetWorldSettings())
	{
		WorldSettings->Modify();
		WorldSettings->DefaultGameMode = AMazeGameMode::StaticClass();
	}

	// Basic outdoor lighting so the level is playable straight away. All movable, so nothing needs building.
	{
		const FVector Above(0.0, 0.0, Settings.WallHeight + 500.0);
		if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(Above, FRotator(-50.f, 35.f, 0.f)))
		{
			Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
			Sun->SetActorLabel(TEXT("Sun"));
			Sun->SetFolderPath(TEXT("Lighting"));
		}
		if (ASkyLight* Sky = World->SpawnActor<ASkyLight>(Above, FRotator::ZeroRotator))
		{
			Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
			Sky->GetLightComponent()->bRealTimeCapture = true;
			Sky->SetActorLabel(TEXT("SkyLight"));
			Sky->SetFolderPath(TEXT("Lighting"));
		}
		if (ASkyAtmosphere* Atmosphere = World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator))
		{
			Atmosphere->SetActorLabel(TEXT("SkyAtmosphere"));
			Atmosphere->SetFolderPath(TEXT("Lighting"));
		}
		if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector::ZeroVector, FRotator::ZeroRotator))
		{
			Fog->SetActorLabel(TEXT("HeightFog"));
			Fog->SetFolderPath(TEXT("Lighting"));
		}
	}

	if (!LevelEditor->SaveCurrentLevel())
	{
		OutError = FText::Format(LOCTEXT("SaveFailed", "The maze level was built but could not be saved to {0}. Save it by hand with File > Save Current Level."), FText::FromString(PackageName));
		return false;
	}

	UE_LOG(LogMaze, Log, TEXT("Maze baked to level %s (%d walls, %d posts)."), *PackageName, Segments.Num(), Posts.Num());
	return true;
}

#undef LOCTEXT_NAMESPACE
