/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "MazeLevelBaker.h"
#include "Rooms/RoomTeleporter.h"
#include "Rooms/RoomLayout.h"
#include "Rooms/RoomLevelActor.h"
#include "Rooms/RoomDoorwayMarker.h"
#include "Maze/MazeLibrary.h"
#include "Maze/MazeTypes.h"
#include "Maze/MazeMarker.h"
#include "Player/MazeGameMode.h"
#include "Map/MazeMapData.h"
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
#include "Engine/PointLight.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInterface.h"

#define LOCTEXT_NAMESPACE "RoomLevelBaker"

UWorld* MazeLevelBaker::CreateEmptyLevel(const FString& LevelPath, FString& OutPackageName, FText& OutError)
{
	if (!GEditor)
	{
		OutError = LOCTEXT("NoEditor", "Baking a level only works in the editor.");
		return nullptr;
	}
	if (GEditor->PlayWorld)
	{
		OutError = LOCTEXT("InPIE", "Stop Play In Editor before baking a level.");
		return nullptr;
	}

	OutPackageName = FPackageName::ObjectPathToPackageName(LevelPath);
	if (!FPackageName::IsValidLongPackageName(OutPackageName))
	{
		OutError = FText::Format(LOCTEXT("BadPath", "\"{0}\" is not a valid place for a level. Use a path such as /Game/Rooms/MyLevel."), FText::FromString(LevelPath));
		return nullptr;
	}
	if (FPackageName::DoesPackageExist(OutPackageName))
	{
		OutError = FText::Format(LOCTEXT("Exists", "There is already an asset at {0}. Choose a different name."), FText::FromString(OutPackageName));
		return nullptr;
	}

	ULevelEditorSubsystem* LevelEditor = GEditor->GetEditorSubsystem<ULevelEditorSubsystem>();
	if (!LevelEditor || !LevelEditor->NewLevel(OutPackageName))
	{
		OutError = FText::Format(LOCTEXT("NewLevelFailed", "Could not create a new level at {0}. The Output Log has the details."), FText::FromString(OutPackageName));
		return nullptr;
	}

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		OutError = LOCTEXT("NoWorld", "The new level was created but could not be opened.");
	}
	return World;
}

void MazeLevelBaker::SpawnMarker(UWorld* World, const FVector& Location, const FLinearColor& Color, float PadRadius, float BeaconHeight, UMaterialInterface* Material, const TCHAR* Label)
{
	if (AMazeMarker* Marker = World->SpawnActor<AMazeMarker>(Location, FRotator::ZeroRotator))
	{
		Marker->Color = Color;
		Marker->PadRadius = PadRadius;
		Marker->BeaconHeight = BeaconHeight;
		if (Material)
		{
			Marker->MarkerMaterial = Material;
		}
		Marker->UpdateMarker();
		Marker->SetActorLabel(Label);
		Marker->SetFolderPath(TEXT("Rooms"));
	}
}

void MazeLevelBaker::UseMazeGameMode(UWorld* World)
{
	if (AWorldSettings* WorldSettings = World->GetWorldSettings())
	{
		WorldSettings->Modify();
		WorldSettings->DefaultGameMode = AMazeGameMode::StaticClass();
	}
}

void MazeLevelBaker::SpawnOutdoorLighting(UWorld* World, float Height)
{
	const FVector Above(0.0, 0.0, Height);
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

bool MazeLevelBaker::SaveLevel(const FString& PackageName, FText& OutError)
{
	ULevelEditorSubsystem* LevelEditor = GEditor ? GEditor->GetEditorSubsystem<ULevelEditorSubsystem>() : nullptr;
	if (!LevelEditor || !LevelEditor->SaveCurrentLevel())
	{
		OutError = FText::Format(LOCTEXT("SaveFailed", "The level was built but could not be saved to {0}. Save it by hand with File > Save Current Level."), FText::FromString(PackageName));
		return false;
	}
	return true;
}

void MazeLevelBaker::SpawnRoomsInWorld(UWorld* World, const FRoomBakeParams& Params)
{
	if (!World || !Params.Layout)
	{
		return;
	}
	TStrongObjectPtr<const URoomLayout> WholeLayout(Params.Layout);

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	TStrongObjectPtr<UStaticMesh> WallMesh(Params.WallMesh ? Params.WallMesh : Cube);
	TStrongObjectPtr<UStaticMesh> FloorMesh(Params.FloorMesh ? Params.FloorMesh : Cube);
	TStrongObjectPtr<UMaterialInterface> WallMaterial(Params.WallMaterial);
	TStrongObjectPtr<UMaterialInterface> FloorMaterial(Params.FloorMaterial);
	TStrongObjectPtr<UMaterialInterface> RoofMaterial(Params.RoofMaterial ? Params.RoofMaterial : Params.FloorMaterial);
	TStrongObjectPtr<UMaterialInterface> MarkerMaterial(Params.MarkerMaterial);
	TStrongObjectPtr<UClass> DoorClass(Params.DoorClass);
	TStrongObjectPtr<UClass> TeleporterClassKeptAlive(Params.TeleporterClass);
	TArray<TStrongObjectPtr<UClass>> PickupClasses;
	TArray<TStrongObjectPtr<UClass>> EnemyClasses;
	for (UClass* Class : Params.PickupClasses)
	{
		PickupClasses.Emplace(Class);
	}
	for (UClass* Class : Params.EnemyClasses)
	{
		EnemyClasses.Emplace(Class);
	}
	const FRoomBakeParams P = Params;   // Plain values only from here on: the pointers inside may go stale.
	const float TileSize = P.TileSize;
	const float OpeningHeight = (P.DoorHeight > 0.f && P.DoorHeight < P.WallHeight) ? P.DoorHeight : P.WallHeight;


	// Thin walls run through the middle of the wall tiles, and the floor carries on under them.
	const float Thickness = FMath::Clamp(P.WallThickness, FMath::Min(1.f, TileSize), TileSize);
	const bool bThinWalls = Thickness < TileSize - 0.01f;
	const float FloorStep = P.WallHeight + UMazeLibrary::FloorThickness;   // One wall and one slab.
	const int32 NumFloors = WholeLayout->GetNumFloors();
	FScopedSlowTask Progress(NumFloors + 1, LOCTEXT("Baking", "Building room level..."));
	Progress.MakeDialog();

	// One floor at a time, each standing on the walls of the one below. Upper floors' pieces are named F2_, F3_ and so on.
	for (int32 Floor = 0; Floor < NumFloors; ++Floor)
	{
		const URoomLayout* Layout = WholeLayout->GetFloor(Floor);
		const float Base = Floor * FloorStep;
		const bool bTopFloor = Floor == NumFloors - 1;
		const FString F = Floor > 0 ? FString::Printf(TEXT("F%d_"), Floor + 1) : FString();
		const TArray<FRoomRect> Walls = bThinWalls ? TArray<FRoomRect>() : Layout->GetWallRects();
		const TArray<FBox2D> ThinWalls = bThinWalls ? Layout->GetThinWallBoxes(Thickness / TileSize) : TArray<FBox2D>();
		const TArray<FRoomRect> Floors = bThinWalls ? Layout->GetSlabRects() : Layout->GetFloorRects();
		const TArray<FRoomRect> Roofs = !P.bRoof ? TArray<FRoomRect>() : bTopFloor ? Layout->GetRoofRects() : Layout->GetOpenRoofRects(WholeLayout->GetFloor(Floor + 1));
		const TArray<FRoomDoorway>& Doorways = Layout->GetDoorways();

		const auto BoxTransform = [TileSize, Base](const UStaticMesh* Mesh, const FRoomRect& Rect, float Bottom, float BoxHeight)
		{
			const FVector Centre = URoomLayout::RectToLocalLocation(Rect, TileSize) + FVector(0.0, 0.0, Base + Bottom);
			return UMazeLibrary::FitMeshToBox(Mesh, FVector(Rect.Size.X * TileSize, Rect.Size.Y * TileSize, BoxHeight), Centre, FRotator::ZeroRotator);
		};

		const auto OpeningTransform = [TileSize, Thickness, Base](const UStaticMesh* Mesh, const FRoomDoorway& Opening, float Bottom, float BoxHeight)
		{
			const FVector Centre = URoomLayout::DoorwayToLocalLocation(Opening, TileSize) + FVector(0.0, 0.0, Base + Bottom);
			const FVector Size = URoomLayout::GetOpeningLocalSize(Opening, TileSize, Thickness) + FVector(0.0, 0.0, BoxHeight);
			return UMazeLibrary::FitMeshToBox(Mesh, Size, Centre, FRotator::ZeroRotator);
		};

		// One actor per piece, so they can be moved, swapped or deleted by hand afterwards.
		int32 Number = 0;
		for (const FRoomRect& Rect : Floors)
		{
			SpawnMeshActor(World, BoxTransform(FloorMesh.Get(), Rect, -UMazeLibrary::FloorThickness, UMazeLibrary::FloorThickness),
				FloorMesh.Get(), FloorMaterial.Get(), F + FString::Printf(TEXT("Floor_%d"), Number++), TEXT("Rooms/Floors"));
		}
		Number = 0;
		for (const FRoomRect& Rect : Walls)
		{
			SpawnMeshActor(World, BoxTransform(WallMesh.Get(), Rect, 0.f, P.WallHeight),
				WallMesh.Get(), WallMaterial.Get(), F + FString::Printf(TEXT("Wall_%d"), Number++), TEXT("Rooms/Walls"));
		}
		for (const FBox2D& Box : ThinWalls)
		{
			const FVector2D Middle = Box.GetCenter() * TileSize;
			const FVector2D Size = Box.GetSize() * TileSize;
			SpawnMeshActor(World, UMazeLibrary::FitMeshToBox(WallMesh.Get(), FVector(Size.X, Size.Y, P.WallHeight), FVector(Middle.X, Middle.Y, Base), FRotator::ZeroRotator),
				WallMesh.Get(), WallMaterial.Get(), F + FString::Printf(TEXT("Wall_%d"), Number++), TEXT("Rooms/Walls"));
		}
		Number = 0;
		for (const FRoomRect& Rect : Roofs)
		{
			SpawnMeshActor(World, BoxTransform(FloorMesh.Get(), Rect, P.WallHeight, 20.f),
				FloorMesh.Get(), RoofMaterial.Get(), F + FString::Printf(TEXT("Roof_%d"), Number++), TEXT("Rooms/Roof"));
		}

		// Doorways: the wall above the opening, a marker, and the door actor if one was chosen.
		for (int32 Index = 0; Index < Doorways.Num(); ++Index)
		{
			const FRoomDoorway& Doorway = Doorways[Index];
			if (OpeningHeight < P.WallHeight)
			{
				SpawnMeshActor(World, OpeningTransform(WallMesh.Get(), Doorway, OpeningHeight, P.WallHeight - OpeningHeight),
					WallMesh.Get(), WallMaterial.Get(), F + FString::Printf(TEXT("DoorTop_%d"), Index), TEXT("Rooms/Walls"));
			}

			const FVector Location = URoomLayout::DoorwayToLocalLocation(Doorway, TileSize) + FVector(0.0, 0.0, Base);
			const FRotator Rotation(0.f, URoomLayout::GetDoorwayYaw(Doorway), 0.f);
			if (ARoomDoorwayMarker* Marker = World->SpawnActor<ARoomDoorwayMarker>(Location, Rotation))
			{
				Marker->Width = Doorway.Width * TileSize;
				Marker->Depth = (Doorway.Depth - 1) * TileSize + Thickness;
				Marker->Height = OpeningHeight;
				const bool bFacesBack = Doorway.RoomAfter != INDEX_NONE && Doorway.RoomBefore == INDEX_NONE;
				Marker->RoomId = bFacesBack ? Doorway.RoomAfter : Doorway.RoomBefore;
				Marker->UpdateDoorway();
				Marker->SetActorLabel(F + FString::Printf(TEXT("Doorway_%d"), Index));
				Marker->SetFolderPath(TEXT("Rooms/Doorways"));
			}
			if (DoorClass.IsValid())
			{
				FActorSpawnParameters SpawnParameters;
				SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (AActor* Door = World->SpawnActor<AActor>(DoorClass.Get(), Location, Rotation, SpawnParameters))
				{
					if (P.bFitDoors)
					{
						ARoomLevelActor::FitDoorToOpening(Door, FVector((Doorway.Depth - 1) * TileSize + Thickness, Doorway.Width * TileSize, OpeningHeight));
					}
					Door->SetActorLabel(F + FString::Printf(TEXT("Door_%d"), Index));
					Door->SetFolderPath(TEXT("Rooms/Doors"));
				}
			}
		}

		// Windows: wall below and above the opening, and something invisible in it so the player stays inside.
		{
			const float OpeningBottom = FMath::Clamp(P.WindowBottom, 0.f, P.WallHeight);
			const float OpeningTop = FMath::Clamp(P.WindowTop, OpeningBottom, P.WallHeight);
			const TArray<FRoomDoorway>& Windows = Layout->GetWindows();
			for (int32 Index = 0; Index < Windows.Num(); ++Index)
			{
				const FRoomDoorway& Window = Windows[Index];
				if (OpeningBottom > 0.f)
				{
					SpawnMeshActor(World, OpeningTransform(WallMesh.Get(), Window, 0.f, OpeningBottom),
						WallMesh.Get(), WallMaterial.Get(), F + FString::Printf(TEXT("WindowBottom_%d"), Index), TEXT("Rooms/Windows"));
				}
				if (OpeningTop < P.WallHeight)
				{
					SpawnMeshActor(World, OpeningTransform(WallMesh.Get(), Window, OpeningTop, P.WallHeight - OpeningTop),
						WallMesh.Get(), WallMaterial.Get(), F + FString::Printf(TEXT("WindowTop_%d"), Index), TEXT("Rooms/Windows"));
				}
				if (P.bBlockWindows && OpeningTop > OpeningBottom)
				{
					if (AStaticMeshActor* Blocker = SpawnMeshActor(World, OpeningTransform(WallMesh.Get(), Window, OpeningBottom, OpeningTop - OpeningBottom),
						WallMesh.Get(), nullptr, F + FString::Printf(TEXT("WindowBlocker_%d"), Index), TEXT("Rooms/Windows")))
					{
						Blocker->GetStaticMeshComponent()->SetVisibility(false);
						Blocker->GetStaticMeshComponent()->SetCastShadow(false);
					}
				}
			}
		}

		// Pickups and enemies: the chosen actor, or a tagged Target Point to hang something on later.
		{
			int32 SpawnNumber = 0;
			for (const FRoomSpawnPoint& Point : Layout->GetSpawnPoints())
			{
				if (Point.Kind == ERoomSpawnKind::Teleport)
				{
					// No Room Level in a baked level, so the teleporter opens the map with its number by itself.
					FActorSpawnParameters TeleporterParameters;
					TeleporterParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					UClass* TeleporterClass = P.TeleporterClass ? P.TeleporterClass : ARoomTeleporter::StaticClass();
					if (ARoomTeleporter* Teleporter = World->SpawnActor<ARoomTeleporter>(TeleporterClass, URoomLayout::TileToLocalLocation(Point.Tile, TileSize) + FVector(0.0, 0.0, Base), FRotator::ZeroRotator, TeleporterParameters))
					{
						Teleporter->Number = Point.Number;
						Teleporter->LevelPrefix = P.TeleportLevelPrefix;
						Teleporter->Tags.AddUnique(FName(*FString::Printf(TEXT("Teleport%d"), Point.Number)));
						Teleporter->SetActorLabel(F + FString::Printf(TEXT("Teleport%d_%d"), Point.Number, SpawnNumber++));
						Teleporter->SetFolderPath(TEXT("Rooms/Teleporters"));
					}
					continue;
				}
				const bool bPickup = Point.Kind == ERoomSpawnKind::Pickup;
				const TArray<TStrongObjectPtr<UClass>>& Classes = bPickup ? PickupClasses : EnemyClasses;
				UClass* Class = Classes.IsValidIndex(Point.Number - 1) ? Classes[Point.Number - 1].Get() : nullptr;
				const FString Name = FString::Printf(TEXT("%s%d"), bPickup ? TEXT("Pickup") : TEXT("Enemy"), Point.Number);
				const FVector Location = URoomLayout::TileToLocalLocation(Point.Tile, TileSize) + FVector(0.0, 0.0, Base + ((Class && bPickup) ? 0.0 : 100.0));

				FActorSpawnParameters SpawnParameters;
				SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				AActor* Spawned = World->SpawnActor<AActor>(Class ? Class : ATargetPoint::StaticClass(), Location, FRotator::ZeroRotator, SpawnParameters);
				if (Spawned)
				{
					Spawned->Tags.AddUnique(FName(*Name));
					Spawned->SetActorLabel(F + FString::Printf(TEXT("%s_%d"), *Name, SpawnNumber++));
					Spawned->SetFolderPath(bPickup ? TEXT("Rooms/Pickups") : TEXT("Rooms/Enemies"));
				}
			}
		}


		// Stairs up to the next floor: the steps, the hidden slope to walk on, and rails round the opening upstairs.
		if (!bTopFloor)
		{
			const URoomLayout* Above = WholeLayout->GetFloor(Floor + 1);
			TArray<FTransform> Steps;
			TArray<FTransform> Blockers;
			TArray<FTransform> Rails;
			for (const FRoomStairs& Flight : Layout->GetStairs())
			{
				ARoomLevelActor::MakeStairPieces(Flight, TileSize, FloorStep, P.StepHeight, FloorMesh.Get(), Steps, Blockers);
				if (P.bStairRails)
				{
					ARoomLevelActor::MakeStairRails(Flight, Above, TileSize, P.StairRailHeight, WallMesh.Get(), Rails);
				}
			}
			const auto Raised = [](FTransform Piece, float Up)
			{
				Piece.AddToTranslation(FVector(0.0, 0.0, Up));
				return Piece;
			};
			for (int32 Index = 0; Index < Steps.Num(); ++Index)
			{
				// To look at only: the slope is what is walked on.
				if (AStaticMeshActor* Step = SpawnMeshActor(World, Raised(Steps[Index], Base), FloorMesh.Get(), FloorMaterial.Get(), F + FString::Printf(TEXT("Step_%d"), Index), TEXT("Rooms/Stairs")))
				{
					Step->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
			}
			for (int32 Index = 0; Index < Blockers.Num(); ++Index)
			{
				if (AStaticMeshActor* Blocker = SpawnMeshActor(World, Raised(Blockers[Index], Base), FloorMesh.Get(), nullptr, F + FString::Printf(TEXT("StairBlocker_%d"), Index), TEXT("Rooms/Stairs")))
				{
					Blocker->GetStaticMeshComponent()->SetVisibility(false);
					Blocker->GetStaticMeshComponent()->SetCastShadow(false);
				}
			}
			for (int32 Index = 0; Index < Rails.Num(); ++Index)
			{
				SpawnMeshActor(World, Raised(Rails[Index], Base + FloorStep), WallMesh.Get(), WallMaterial.Get(), F + FString::Printf(TEXT("StairRail_%d"), Index), TEXT("Rooms/Stairs"));
			}
		}

		// Under a roof, or under the floor above, the sun does not reach: hang a light in each room and along the corridors.
		if ((P.bRoof || !bTopFloor) && P.bLightsUnderRoof && P.LightBrightness > 0.f)
		{
				const int32 Spacing = 6;
				const TArray<FIntPoint> LightTiles = Layout->GetLightTiles(Spacing);
				const TArray<FRoomArea>& Rooms = Layout->GetRooms();
				for (int32 Index = 0; Index < LightTiles.Num(); ++Index)
				{
					float Reach = Spacing * TileSize * 1.5f;
					if (Rooms.IsValidIndex(Index))
					{
						Reach = FMath::Clamp(FMath::Max(Rooms[Index].Size.X, Rooms[Index].Size.Y) * TileSize, 400.f, 3000.f);
					}
					const FVector Location = URoomLayout::TileToLocalLocation(LightTiles[Index], TileSize) + FVector(0.0, 0.0, Base + FMath::Max(P.WallHeight - 40.f, P.WallHeight * 0.5f));
					if (APointLight* Light = World->SpawnActor<APointLight>(Location, FRotator::ZeroRotator))
					{
						if (UPointLightComponent* Component = Cast<UPointLightComponent>(Light->GetLightComponent()))
						{
							Component->SetMobility(EComponentMobility::Movable);
							Component->SetIntensityUnits(ELightUnits::Candelas);
							Component->SetIntensity(P.LightBrightness);
							Component->SetLightColor(P.LightColor);
							Component->SetAttenuationRadius(Reach);
							Component->SetCastShadows(false);
						}
						Light->SetActorLabel(F + FString::Printf(TEXT("RoomLight_%d"), Index));
						Light->SetFolderPath(TEXT("Lighting/Rooms"));
					}
				}
		}
		Progress.EnterProgressFrame();
	}
	const URoomLayout* Layout = WholeLayout.Get();   // The ground floor's plan keeps the start and the end.

	Progress.EnterProgressFrame();

	// Player Start on the start tile.
	if (APlayerStart* PlayerStart = World->SpawnActor<APlayerStart>(URoomLayout::TileToLocalLocation(Layout->StartTile, TileSize) + FVector(0.0, 0.0, Layout->StartFloor * FloorStep + 100.0), FRotator::ZeroRotator))
	{
		PlayerStart->SetActorLabel(TEXT("Rooms_PlayerStart"));
		PlayerStart->SetFolderPath(TEXT("Rooms"));
	}

	// A marker at the goal, for students to attach their own win condition to.
	if (ATargetPoint* Exit = World->SpawnActor<ATargetPoint>(URoomLayout::TileToLocalLocation(Layout->EndTile, TileSize) + FVector(0.0, 0.0, Layout->EndFloor * FloorStep + 100.0), FRotator::ZeroRotator))
	{
		Exit->SetActorLabel(TEXT("Rooms_Exit"));
		Exit->SetFolderPath(TEXT("Rooms"));
		Exit->Tags.Add(TEXT("MazeExit"));
	}

	if (P.bMarkers)
	{
		const float PadRadius = FMath::Clamp(TileSize * 0.9f, 1.f, 120.f);
		const float BeaconHeight = P.bRoof ? FMath::Min(P.MarkerBeaconHeight, P.WallHeight) : P.MarkerBeaconHeight;
		SpawnMarker(World, URoomLayout::TileToLocalLocation(Layout->StartTile, TileSize) + FVector(0.0, 0.0, Layout->StartFloor * FloorStep), P.StartMarkerColor, PadRadius, BeaconHeight, MarkerMaterial.Get(), TEXT("Rooms_StartMarker"));
		SpawnMarker(World, URoomLayout::TileToLocalLocation(Layout->EndTile, TileSize) + FVector(0.0, 0.0, Layout->EndFloor * FloorStep), P.EndMarkerColor, PadRadius, BeaconHeight, MarkerMaterial.Get(), TEXT("Rooms_EndMarker"));
	}

	// The layout, so the map widget still works in the baked level.
	if (AMazeMapData* MapData = World->SpawnActor<AMazeMapData>(FVector::ZeroVector, FRotator::ZeroRotator))
	{
		MapData->SetRoomLayout(Layout, TileSize, bThinWalls);
		MapData->FloorHeight = FloorStep;
		MapData->SetActorLabel(TEXT("Rooms_MapData"));
		MapData->SetFolderPath(TEXT("Rooms"));
	}

	UseMazeGameMode(World);
	SpawnOutdoorLighting(World, NumFloors * FloorStep + 500.f);
}

bool MazeLevelBaker::BakeRoomsToNewLevel(const FRoomBakeParams& Params, const FString& LevelPath, FText& OutError)
{
	if (!Params.Layout || Params.Layout->GetNumWalkableTiles() == 0)
	{
		OutError = LOCTEXT("NoLayout", "There is no room level to bake.");
		return false;
	}

	// Creating the new level unloads the current one, which may own the layout we were given.
	// Work from a private copy and hold on to the assets so nothing disappears underneath us.
	TStrongObjectPtr<URoomLayout> Layout(NewObject<URoomLayout>(GetTransientPackage()));
	Layout->CopyFrom(Params.Layout);
	FRoomBakeParams Safe = Params;
	Safe.Layout = Layout.Get();
	TArray<TStrongObjectPtr<UObject>> KeptAlive;
	for (UObject* Object : TArray<UObject*>{ Params.WallMesh, Params.FloorMesh, Params.WallMaterial, Params.FloorMaterial, Params.RoofMaterial, Params.MarkerMaterial, Params.DoorClass, Params.TeleporterClass })
	{
		KeptAlive.Emplace(Object);
	}
	for (UClass* Class : Params.PickupClasses)
	{
		KeptAlive.Emplace(Class);
	}
	for (UClass* Class : Params.EnemyClasses)
	{
		KeptAlive.Emplace(Class);
	}

	FString PackageName;
	UWorld* World = CreateEmptyLevel(LevelPath, PackageName, OutError);
	if (!World)
	{
		return false;
	}
	SpawnRoomsInWorld(World, Safe);

	if (!SaveLevel(PackageName, OutError))
	{
		return false;
	}

	UE_LOG(LogMaze, Log, TEXT("Room level baked to %s (%d floors)."), *PackageName, Layout->GetNumFloors());
	return true;
}

#undef LOCTEXT_NAMESPACE
