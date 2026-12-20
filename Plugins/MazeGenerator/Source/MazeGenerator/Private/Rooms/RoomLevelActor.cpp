/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Rooms/RoomLevelActor.h"
#include "LockAndKey/MazePickup.h"
#include "LockAndKey/MazeDoor.h"
#include "Enemies/MazeEnemy.h"
#include "Rooms/RoomLayout.h"
#include "Rooms/RoomLayoutGenerator.h"
#include "Rooms/RoomFloorPlan.h"
#include "Rooms/RoomTeleporter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Maze/MazeTypes.h"
#include "Maze/MazeLibrary.h"
#include "Maze/MazeMarker.h"
#include "Player/MazeCharacter.h"
#include "Map/MazeMapWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Components/MeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
FOnRoomLevelBakeRequested ARoomLevelActor::OnBakeRequested;
#endif

namespace
{
	const float RoofThickness = 20.f;
	const int32 CorridorLightSpacing = 6;
	const int32 MaxRoofLights = 200;

	/**
	 * Doorways, windows and spawn points are numbered through the whole level: the ground floor's first,
	 * then the next floor's, and so on. This finds one by its number, and says which floor it is on.
	 */
	template <typename ItemType>
	const ItemType* FindOnFloors(const URoomLayout* Layout, int32 Index, const TArray<ItemType>& (URoomLayout::*Getter)() const, int32& OutFloor)
	{
		for (int32 Floor = 0; Layout && Index >= 0 && Floor < Layout->GetNumFloors(); ++Floor)
		{
			const TArray<ItemType>& Items = (Layout->GetFloor(Floor)->*Getter)();
			if (Index < Items.Num())
			{
				OutFloor = Floor;
				return &Items[Index];
			}
			Index -= Items.Num();
		}
		return nullptr;
	}

	template <typename ItemType>
	TArray<ItemType> AllOnFloors(const URoomLayout* Layout, const TArray<ItemType>& (URoomLayout::*Getter)() const)
	{
		TArray<ItemType> All;
		for (int32 Floor = 0; Layout && Floor < Layout->GetNumFloors(); ++Floor)
		{
			All.Append((Layout->GetFloor(Floor)->*Getter)());
		}
		return All;
	}
}

ARoomLevelActor::ARoomLevelActor()
{
	PrimaryActorTick.bCanEverTick = false;

#if WITH_EDITORONLY_DATA
	// Always loaded in World Partition levels, so the game mode and Level Blueprint can find it.
	bIsSpatiallyLoaded = false;
#endif

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	WallInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WallInstances"));
	WallInstances->SetupAttachment(SceneRoot);

	FloorInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FloorInstances"));
	FloorInstances->SetupAttachment(SceneRoot);

	RoofInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoofInstances"));
	RoofInstances->SetupAttachment(SceneRoot);
	// Anything with this tag is hidden while the Player Tracker plugin plays a run back from above.
	RoofInstances->ComponentTags.Add(TEXT("hide_in_playback"));

	// Fills the window openings. Never drawn, but it still blocks.
	WindowBlockers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WindowBlockers"));
	WindowBlockers->SetupAttachment(SceneRoot);
	WindowBlockers->SetVisibility(false);
	WindowBlockers->SetCastShadow(false);

	// Stairs: steps to look at, and a hidden smooth slope to walk on.
	StairInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StairInstances"));
	StairInstances->SetupAttachment(SceneRoot);
	StairInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StairBlockers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StairBlockers"));
	StairBlockers->SetupAttachment(SceneRoot);
	StairBlockers->SetVisibility(false);
	StairBlockers->SetCastShadow(false);
	RailInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RailInstances"));
	RailInstances->SetupAttachment(SceneRoot);

	// Where pickups and enemies will appear. Shown in the editor only.
	PickupMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PickupMarkers"));
	PickupMarkers->SetupAttachment(SceneRoot);
	AMazeMarker::SetupMarkerComponent(PickupMarkers);
	PickupMarkers->SetHiddenInGame(true);
	EnemyMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("EnemyMarkers"));
	EnemyMarkers->SetupAttachment(SceneRoot);
	AMazeMarker::SetupMarkerComponent(EnemyMarkers);
	EnemyMarkers->SetHiddenInGame(true);
	TeleportMarkers = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("TeleportMarkers"));
	TeleportMarkers->SetupAttachment(SceneRoot);
	AMazeMarker::SetupMarkerComponent(TeleportMarkers);
	TeleportMarkers->SetHiddenInGame(true);
	TeleporterClass = ARoomTeleporter::StaticClass();

	const auto MakeMarkerPart = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(SceneRoot);
		AMazeMarker::SetupMarkerComponent(Part);
		return Part;
	};
	StartMarkerPad = MakeMarkerPart(TEXT("StartMarkerPad"));
	StartMarkerBeacon = MakeMarkerPart(TEXT("StartMarkerBeacon"));
	EndMarkerPad = MakeMarkerPart(TEXT("EndMarkerPad"));
	EndMarkerBeacon = MakeMarkerPart(TEXT("EndMarkerBeacon"));
	MarkerMaterial = AMazeMarker::FindDefaultMarkerMaterial();

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SeeThroughWall(TEXT("/MazeGenerator/Materials/M_MazeWall.M_MazeWall"));
	DefaultWallMaterial = SeeThroughWall.Succeeded() ? SeeThroughWall.Object : nullptr;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		WallMesh = CubeMesh.Object;
		FloorMesh = CubeMesh.Object;
	}

	Generator = URoomLayoutGenerator_Scatter::StaticClass();
	PlayerCharacterClass = AMazeCharacter::StaticClass();
	MapWidgetClass = UMazeMapWidget::StaticClass();
}

void ARoomLevelActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!bGenerateAutomatically)
	{
		UpdateMarkers();
		return;
	}

	// Moving the actor runs this again. Only work the layout out again if a setting it depends on changed.
	if (!Layout || !bLayoutFromSettings || LayoutSettingsHash != GetLayoutSettingsHash())
	{
		BuildLayoutData();
	}
	ShowLayout();
	ReceiveLevelGenerated(Layout);
	OnLevelGenerated.Broadcast(Layout);
}

void ARoomLevelActor::BeginPlay()
{
	Super::BeginPlay();

	// The layout is not saved with the level, so it is worked out again when the game starts.
	// The same settings give the same layout, so it matches the walls already there.
	// The roof lights are not saved either, so the visuals are always built again here.
	if (bGenerateAutomatically)
	{
		if (!Layout)
		{
			BuildLayoutData();
		}
		ShowLayout();
		ReceiveLevelGenerated(Layout);
		OnLevelGenerated.Broadcast(Layout);
	}
	SpawnDoors();
	SpawnPickupsAndEnemies();

	if (bShowMap)
	{
		ShowMap();
	}

	if (bUseMazeCharacter && HasAuthority())
	{
		// A player's pawn can arrive a moment after the level starts, so keep checking for a few seconds.
		PlayerSwapAttemptsLeft = 30;
		GivePlayersMazeCharacters();
	}
}

// -------------------------------------------------------------- Generation

FRoomGenerationSettings ARoomLevelActor::GetGenerationSettings() const
{
	FRoomGenerationSettings Settings;
	Settings.NumberOfRooms = NumberOfRooms;
	Settings.MinRoomSize = MinRoomSize;
	Settings.MaxRoomSize = MaxRoomSize;
	Settings.CorridorWidth = CorridorWidth;
	Settings.DoorWidth = DoorWidth;
	Settings.ExtraConnections = ExtraConnections;
	return Settings;
}

uint32 ARoomLevelActor::GetLayoutSettingsHash() const
{
	uint32 Hash = GetTypeHash(NumberOfRooms);
	Hash = HashCombine(Hash, GetTypeHash(MinRoomSize));
	Hash = HashCombine(Hash, GetTypeHash(MaxRoomSize));
	Hash = HashCombine(Hash, GetTypeHash(Seed));
	Hash = HashCombine(Hash, GetTypeHash(CorridorWidth));
	Hash = HashCombine(Hash, GetTypeHash(DoorWidth));
	Hash = HashCombine(Hash, GetTypeHash(ExtraConnections));
	Hash = HashCombine(Hash, GetTypeHash(Generator.Get()));
	Hash = HashCombine(Hash, GetTypeHash(bUseFloorPlan));
	Hash = HashCombine(Hash, GetTypeHash(FloorPlan.Get()));
	// The whole text, compared exactly: p1 and P1 mean the same but a changed plan must never be missed.
	const FString Source = GetFloorPlanSource();
	Hash = HashCombine(Hash, FCrc::StrCrc32(*Source));
	return Hash;
}

FString ARoomLevelActor::GetFloorPlanSource() const
{
	if (FloorPlan)
	{
		return FloorPlan->Text;
	}
	return bUseFloorPlan ? FloorPlanText : FString();
}

void ARoomLevelActor::BuildLayoutData()
{
	Layout = NewObject<URoomLayout>(this, NAME_None, RF_Transient);
	FloorPlanProblem.Reset();
	LayoutSettingsHash = GetLayoutSettingsHash();
	bLayoutFromSettings = true;
	AreaOverride.Reset();

	if (FloorPlan || bUseFloorPlan)
	{
		FString Error;
		const FString Source = GetFloorPlanSource();
		if (Source.TrimStartAndEnd().IsEmpty())
		{
			FloorPlanProblem = FloorPlan
				? TEXT("The Floor Plan asset is empty. A generated level is shown instead.")
				: TEXT("Use Floor Plan is ticked but Floor Plan Text is empty. A generated level is shown instead.");
		}
		else if (Layout->FromFloorPlanText(Source, Error))
		{
			// Things that will not work as drawn. The level is still built, so they can be seen.
			TArray<FString> Problems = Layout->GetPlanWarnings();
			const float Rise = GetFloorHeight(1);
			const int32 Shortest = FMath::CeilToInt32(Rise / (FMath::Tan(FMath::DegreesToRadians(SteepestStairs)) * FMath::Max(TileSize, 1.f)));
			for (int32 Floor = 0; Floor + 1 < Layout->GetNumFloors(); ++Floor)
			{
				for (const FRoomStairs& Flight : Layout->GetFloor(Floor)->GetStairs())
				{
					if (Flight.Length < Shortest)
					{
						const FString Cell = Layout->GetFloor(Floor)->GetCellName(Flight.Foot);
						Problems.Add(FString::Printf(TEXT("The stairs on floor %d%s are too steep to walk up: they are %d long and need at least %d arrows in a row."),
							Floor + 1, Cell.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" starting at cell %s"), *Cell), Flight.Length, Shortest));
						break;   // One per floor is enough to make the point.
					}
				}
			}
			if (Layout->GetNumFloors() > 1 ? !Layout->IsWholeLevelReachable() : !Layout->IsFullyConnected())
			{
				Problems.Add(Layout->GetNumFloors() > 1
					? TEXT("Part of the level cannot be reached from the start. Look for a missing doorway (D) or missing stairs.")
					: TEXT("Part of the floor plan cannot be reached from the rest. Look for a missing doorway (D)."));
			}
			FloorPlanProblem = FString::Join(Problems, TEXT(" "));
			if (!FloorPlanProblem.IsEmpty())
			{
				UE_LOG(LogMaze, Warning, TEXT("%s: %s"), *GetName(), *FloorPlanProblem);
			}
			return;
		}
		else
		{
			FloorPlanProblem = Error + TEXT(" A generated level is shown instead.");
		}
		UE_LOG(LogMaze, Warning, TEXT("%s: %s"), *GetName(), *FloorPlanProblem);
	}

	const TSubclassOf<URoomLayoutGenerator> GeneratorClass = (Generator && !Generator->HasAnyClassFlags(CLASS_Abstract))
		? Generator : TSubclassOf<URoomLayoutGenerator>(URoomLayoutGenerator_Scatter::StaticClass());
	if (!URoomLayoutGenerator::GenerateRoomLayout(Layout, GeneratorClass, GetGenerationSettings(), Seed))
	{
		UE_LOG(LogMaze, Warning, TEXT("%s: the generator %s made a level with no floor, or with parts that cannot be reached."), *GetName(), *GeneratorClass->GetName());
	}
}

void ARoomLevelActor::GenerateLevel()
{
	BuildLayoutData();
	ShowLayout();
	ReceiveLevelGenerated(Layout);
	OnLevelGenerated.Broadcast(Layout);
}

void ARoomLevelActor::RandomizeSeed()
{
	Modify();
	bUseFloorPlan = false;
	FloorPlan = nullptr;
	Seed = FMath::RandRange(0, MAX_int32 - 1);
	GenerateLevel();
}

void ARoomLevelActor::SetLayout(URoomLayout* NewLayout)
{
	if (!NewLayout)
	{
		return;
	}
	Layout = NewLayout;
	AreaOverride.Reset();
	// Stop the level being rebuilt from the settings, which would throw this layout away.
	bGenerateAutomatically = false;
	bLayoutFromSettings = false;
	ShowLayout();
	ReceiveLevelGenerated(Layout);
	OnLevelGenerated.Broadcast(Layout);
}

void ARoomLevelActor::ShowLayout()
{
	// Say which layout is showing, for anything that keeps a record of where the player has been. A teleporter
	// swaps the floor plan without changing map, and a path walked in one plan means nothing in the next.
	// It is only a tag, so nothing here depends on who reads it.
	static const FString AreaPrefix(TEXT("tracker_area:"));
	Tags.RemoveAll([](const FName& Tag) { return Tag.ToString().StartsWith(AreaPrefix); });
	const FString Area = GetAreaName();
	Tags.Add(FName(*(AreaPrefix + Area)));

	// Keep a copy of each layout shown while the game runs, so a replay can show it again later.
	const UWorld* World = GetWorld();
	if (Layout && AreaOverride.IsEmpty() && World && World->IsGameWorld())
	{
		URoomLayout* Kept = NewObject<URoomLayout>(this, NAME_None, RF_Transient);
		Kept->CopyFrom(Layout);
		SeenAreas.Add(Area, Kept);
	}

	ClearVisuals();
	if (Layout)
	{
		BuildVisuals(Layout);
	}
	UpdateMarkers();
	// New walls: any hunters must look at the level again.
	UMazeLibrary::TellHuntersLevelChanged(this);
	// During a replay the doors, pickups and enemies are put aside, not made again.
	if (HasActorBegunPlay() && !bShowingTrackerArea)
	{
		SpawnDoors();
		SpawnPickupsAndEnemies();
	}
}

FString ARoomLevelActor::GetAreaName() const
{
	if (!AreaOverride.IsEmpty())
	{
		return AreaOverride;
	}
	if (!bLayoutFromSettings && Layout)
	{
		// A layout handed over by Set Layout has no settings behind it, so it is told apart by what is in it.
		return FString::Printf(TEXT("custom_%08x"), FCrc::StrCrc32(*Layout->ToFloorPlanText()));
	}
	return FloorPlan ? FloorPlan->GetName() : FString::Printf(TEXT("layout_%08x"), GetLayoutSettingsHash());
}

URoomFloorPlan* ARoomLevelActor::FindFloorPlanNamed(const FString& Name) const
{
	if (FloorPlan && FloorPlan->GetName() == Name)
	{
		return FloorPlan;
	}
	for (URoomFloorPlan* Plan : TeleportFloorPlans)
	{
		if (Plan && Plan->GetName() == Name)
		{
			return Plan;
		}
	}
	// A plan with that name, next to the one in use.
	if (FloorPlan)
	{
		const FString Package = FPackageName::GetLongPackagePath(FloorPlan->GetPackage()->GetName()) / Name;
		if (FPackageName::IsValidLongPackageName(Package) && FPackageName::DoesPackageExist(Package))
		{
			return LoadObject<URoomFloorPlan>(nullptr, *(Package + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
	}
	return nullptr;
}

bool ARoomLevelActor::ShowTrackerArea(const FString& Area)
{
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return false;
	}

	if (Area.IsEmpty())
	{
		// The replay is over: back to the layout that was showing, with everything that was in it.
		if (!bShowingTrackerArea)
		{
			return true;
		}
		Layout = LayoutBeforeReplay;
		LayoutBeforeReplay = nullptr;
		AreaOverride = AreaBeforeReplay;
		ShowLayout();   // Makes no doors or pickups: the ones put aside come back below.
		bShowingTrackerArea = false;
		for (int32 Index = 0; Index < PutAside.Num(); ++Index)
		{
			AActor* Actor = PutAside[Index];
			if (IsValid(Actor))
			{
				Actor->SetActorHiddenInGame((PutAsideState[Index] & 1) != 0);
				Actor->SetActorEnableCollision((PutAsideState[Index] & 2) != 0);
				(Index < PutAsideDoors ? SpawnedDoors : SpawnedPickupsAndEnemies).Add(Actor);
			}
		}
		PutAside.Reset();
		PutAsideState.Reset();
		PutAsideDoors = 0;
		// A teleporter coming back under a player who has not moved must not send them off.
		LastTeleportTime = World->GetTimeSeconds();
		return true;
	}

	const URoomLayout* Source = nullptr;
	if (const TObjectPtr<URoomLayout>* Seen = SeenAreas.Find(Area))
	{
		Source = *Seen;
	}
	if (!Source)
	{
		// Not shown yet in this game, as when a run is replayed from disk: a floor plan of that name will do.
		if (const URoomFloorPlan* Plan = FindFloorPlanNamed(Area))
		{
			URoomLayout* Read = NewObject<URoomLayout>(this, NAME_None, RF_Transient);
			FString Error;
			if (Read->FromFloorPlanText(Plan->Text, Error))
			{
				Source = Read;
			}
		}
	}
	if (!Source)
	{
		return false;
	}

	if (!bShowingTrackerArea)
	{
		bShowingTrackerArea = true;
		LayoutBeforeReplay = Layout;
		AreaBeforeReplay = GetAreaName();
		// Doors, pickups, enemies and teleporters step out of the way, keeping whatever state they are in.
		PutAside.Reset();
		PutAsideState.Reset();
		PutAsideDoors = SpawnedDoors.Num();
		for (const TArray<TObjectPtr<AActor>>* List : { &SpawnedDoors, &SpawnedPickupsAndEnemies })
		{
			for (AActor* Actor : *List)
			{
				PutAside.Add(Actor);
				PutAsideState.Add(IsValid(Actor) ? ((Actor->IsHidden() ? 1 : 0) | (Actor->GetActorEnableCollision() ? 2 : 0)) : 0);
				if (IsValid(Actor))
				{
					Actor->SetActorHiddenInGame(true);
					Actor->SetActorEnableCollision(false);
				}
			}
		}
		SpawnedDoors.Reset();
		SpawnedPickupsAndEnemies.Reset();
	}

	URoomLayout* Shown = NewObject<URoomLayout>(this, NAME_None, RF_Transient);
	Shown->CopyFrom(Source);
	Layout = Shown;
	AreaOverride = Area;
	ShowLayout();
	return true;
}

#if WITH_EDITOR
void ARoomLevelActor::BakeToLevel()
{
	if (!Layout)
	{
		GenerateLevel();
	}
	OnBakeRequested.Broadcast(this);
}
#endif

// -------------------------------------------------------------- Floor plan

FString ARoomLevelActor::GetFloorPlanFilePath(const FString& FileName)
{
	FString Path = FileName;
	Path.TrimStartAndEndInline();
	if (Path.IsEmpty())
	{
		Path = TEXT("FloorPlan");
	}
	if (FPaths::GetExtension(Path).IsEmpty())
	{
		Path += TEXT(".csv");
	}
	// A plain name or sub-folder such as "MyPlan" or "Week3/MyPlan" goes into Saved/Rooms.
	// Paths from Unreal's own directory nodes start with "../" and are already complete.
	FPaths::NormalizeFilename(Path);
	if (FPaths::IsRelative(Path) && !Path.StartsWith(TEXT("../")) && !Path.StartsWith(TEXT("./")))
	{
		Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Rooms"), Path);
	}
	return FPaths::ConvertRelativePathToFull(Path);
}

bool ARoomLevelActor::BuildFromFloorPlanText(const FString& Text)
{
	// Try it on a spare layout first, so a mistake in the plan leaves the level as it was.
	URoomLayout* Trial = NewObject<URoomLayout>(this, NAME_None, RF_Transient);
	FString Error;
	if (!Trial->FromFloorPlanText(Text, Error))
	{
		FloorPlanProblem = Error;
		UE_LOG(LogMaze, Warning, TEXT("%s: %s"), *GetName(), *Error);
		return false;
	}

	FloorPlanText = Text;
	bUseFloorPlan = true;
	FloorPlan = nullptr;   // An asset would win over the text.
	GenerateLevel();
	return true;
}

bool ARoomLevelActor::LoadFloorPlan(const FString& FileName)
{
	const FString Path = GetFloorPlanFilePath(FileName);
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		FloorPlanProblem = FString::Printf(TEXT("Could not read the floor plan file %s"), *Path);
		UE_LOG(LogMaze, Warning, TEXT("%s: %s"), *GetName(), *FloorPlanProblem);
		return false;
	}
	return BuildFromFloorPlanText(Text);
}

bool ARoomLevelActor::ExportFloorPlan(const FString& FileName, FString& FullPath)
{
	if (!Layout)
	{
		GenerateLevel();
	}
	FullPath = GetFloorPlanFilePath(FileName);
	const bool bPlainText = FPaths::GetExtension(FullPath).Equals(TEXT("txt"), ESearchCase::IgnoreCase);
	if (!Layout || !FFileHelper::SaveStringToFile(bPlainText ? Layout->ToFloorPlanText() : Layout->ToFloorPlanCsv(), *FullPath))
	{
		UE_LOG(LogMaze, Warning, TEXT("%s: could not write the floor plan to %s"), *GetName(), *FullPath);
		return false;
	}
	UE_LOG(LogMaze, Log, TEXT("%s: floor plan written to %s"), *GetName(), *FullPath);
	return true;
}

void ARoomLevelActor::LoadFloorPlanFile()
{
	if (FloorPlanFile.FilePath.IsEmpty())
	{
		FloorPlanProblem = TEXT("Choose a Floor Plan File first, using the ... button next to it.");
		return;
	}

	// The file picker may give a path relative to the project or its Content folder.
	FString Path = FloorPlanFile.FilePath;
	const FString Candidates[] = {
		Path,
		FPaths::Combine(FPaths::ProjectDir(), Path),
		FPaths::Combine(FPaths::ProjectContentDir(), Path),
		GetFloorPlanFilePath(Path)
	};
	for (const FString& Candidate : Candidates)
	{
		if (IFileManager::Get().FileExists(*Candidate))
		{
			Path = FPaths::ConvertRelativePathToFull(Candidate);
			break;
		}
	}

	Modify();
	LoadFloorPlan(Path);
}

void ARoomLevelActor::ExportFloorPlanFile()
{
	FString FullPath;
	const FString Name = FloorPlanFile.FilePath.IsEmpty() ? FString::Printf(TEXT("RoomLevel_%d.csv"), Seed) : FloorPlanFile.FilePath;
	if (ExportFloorPlan(Name, FullPath) && FloorPlanFile.FilePath.IsEmpty())
	{
		// Show where it went.
		Modify();
		FloorPlanFile.FilePath = FullPath;
	}
}

// ----------------------------------------------------------------- Visuals

void ARoomLevelActor::RemoveLights()
{
	for (UPointLightComponent* Light : RoofLights)
	{
		if (IsValid(Light))
		{
			Light->DestroyComponent();
		}
	}
	RoofLights.Reset();
}

void ARoomLevelActor::ClearVisuals_Implementation()
{
	for (UInstancedStaticMeshComponent* Instances : { WallInstances.Get(), FloorInstances.Get(), RoofInstances.Get(), WindowBlockers.Get(), StairInstances.Get(), StairBlockers.Get(), RailInstances.Get(), PickupMarkers.Get(), EnemyMarkers.Get(), TeleportMarkers.Get() })
	{
		if (Instances)
		{
			Instances->ClearInstances();
		}
	}
	for (UInstancedStaticMeshComponent* Parts : UpperFloorParts)
	{
		if (IsValid(Parts))
		{
			Parts->ClearInstances();   // Kept, empty, for the next build.
		}
	}
	RemoveLights();
}

UInstancedStaticMeshComponent* ARoomLevelActor::GetFloorParts(UInstancedStaticMeshComponent* GroundFloorParts, int32 Floor)
{
	if (!GroundFloorParts || Floor <= 0)
	{
		return GroundFloorParts;
	}
	const FName Name(*FString::Printf(TEXT("%s_Floor%d"), *GroundFloorParts->GetName(), Floor + 1));
	UInstancedStaticMeshComponent* Parts = nullptr;
	for (UInstancedStaticMeshComponent* Existing : UpperFloorParts)
	{
		if (IsValid(Existing) && Existing->GetFName() == Name)
		{
			Parts = Existing;
			break;
		}
	}
	if (!Parts)
	{
		Parts = FindObjectFast<UInstancedStaticMeshComponent>(this, Name);
		if (IsValid(Parts))
		{
			UpperFloorParts.Add(Parts);
		}
		else
		{
			Parts = nullptr;
		}
	}
	if (!Parts)
	{
		// Not saved with the level: made again whenever the level is built, like the lights.
		Parts = NewObject<UInstancedStaticMeshComponent>(this, Name, RF_Transient);
		Parts->SetMobility(GroundFloorParts->Mobility);
		Parts->SetCollisionProfileName(GroundFloorParts->GetCollisionProfileName());
		Parts->SetCollisionEnabled(GroundFloorParts->GetCollisionEnabled());
		Parts->SetCastShadow(GroundFloorParts->CastShadow);
		Parts->SetCanEverAffectNavigation(GroundFloorParts->CanEverAffectNavigation());
		// Hidden by the Player Tracker plugin while the ghost it is following is below this floor.
		Parts->ComponentTags.Add(TEXT("hide_above_in_playback"));
		Parts->SetupAttachment(SceneRoot);
		Parts->RegisterComponent();
		UpperFloorParts.Add(Parts);
	}
	Parts->SetRelativeLocation(FVector(0.0, 0.0, GetFloorHeight(Floor)));
	return Parts;
}

float ARoomLevelActor::GetWallThickness() const
{
	return FMath::Clamp(WallThickness, FMath::Min(1.f, TileSize), TileSize);
}

bool ARoomLevelActor::HasThinWalls() const
{
	return GetWallThickness() < TileSize - 0.01f;
}

void ARoomLevelActor::BuildVisuals_Implementation(URoomLayout* WholeLayout)
{
	if (!WholeLayout || !WallInstances || !FloorInstances || !RoofInstances)
	{
		return;
	}

	// One floor at a time, each standing on the walls of the one below.
	for (int32 Floor = 0; Floor < WholeLayout->GetNumFloors(); ++Floor)
	{
		const URoomLayout* LayoutToShow = WholeLayout->GetFloor(Floor);
		const float Base = GetFloorHeight(Floor);
		const bool bTopFloor = Floor == WholeLayout->GetNumFloors() - 1;
		// Each upper floor has its own walls, slab, steps and rails, in components raised to its height, so the pieces
		// in them are placed as if on the ground. Everything else is shared, and placed at the floor's real height.
		UInstancedStaticMeshComponent* Walls = GetFloorParts(WallInstances, Floor);
		UInstancedStaticMeshComponent* Floors = GetFloorParts(FloorInstances, Floor);
		const auto Raise = [Base](TArray<FTransform>& Pieces)
		{
			for (FTransform& Piece : Pieces)
			{
				Piece.AddToTranslation(FVector(0.0, 0.0, Base));
			}
		};

		// Neighbouring tiles are joined into long boxes, so a whole level is only a few hundred pieces.
		const auto BoxTransform = [this](const UStaticMesh* Mesh, const FRoomRect& Rect, float Bottom, float BoxHeight)
		{
			const FVector Centre = URoomLayout::RectToLocalLocation(Rect, TileSize) + FVector(0.0, 0.0, Bottom);
			return UMazeLibrary::FitMeshToBox(Mesh, FVector(Rect.Size.X * TileSize, Rect.Size.Y * TileSize, BoxHeight), Centre, FRotator::ZeroRotator);
		};

		// The piece of wall that fills part of a doorway or window, from Bottom upwards.
		const bool bThinWalls = HasThinWalls();
		const float Thickness = GetWallThickness();
		const auto OpeningTransform = [this, Thickness](const UStaticMesh* Mesh, const FRoomDoorway& Opening, float Bottom, float BoxHeight)
		{
			const FVector Centre = URoomLayout::DoorwayToLocalLocation(Opening, TileSize) + FVector(0.0, 0.0, Bottom);
			const FVector Size = URoomLayout::GetOpeningLocalSize(Opening, TileSize, Thickness) + FVector(0.0, 0.0, BoxHeight);
			return UMazeLibrary::FitMeshToBox(Mesh, Size, Centre, FRotator::ZeroRotator);
		};

		Walls->SetStaticMesh(WallMesh);
		Walls->SetMaterial(0, WallMaterial ? WallMaterial.Get() : DefaultWallMaterial.Get());
		if (WallMesh)
		{
			TArray<FTransform> Transforms;
			if (bThinWalls)
			{
				for (const FBox2D& Box : LayoutToShow->GetThinWallBoxes(Thickness / TileSize))
				{
					const FVector2D Middle = Box.GetCenter() * TileSize;
					const FVector2D Size = Box.GetSize() * TileSize;
					Transforms.Add(UMazeLibrary::FitMeshToBox(WallMesh, FVector(Size.X, Size.Y, WallHeight), FVector(Middle.X, Middle.Y, 0.0), FRotator::ZeroRotator));
				}
			}
			else
			{
				for (const FRoomRect& Rect : LayoutToShow->GetWallRects())
				{
					Transforms.Add(BoxTransform(WallMesh, Rect, 0.f, WallHeight));
				}
			}

			// The wall carries on above each doorway.
			if (DoorHeight > 0.f && DoorHeight < WallHeight)
			{
				for (const FRoomDoorway& Doorway : LayoutToShow->GetDoorways())
				{
					Transforms.Add(OpeningTransform(WallMesh, Doorway, DoorHeight, WallHeight - DoorHeight));
				}
			}

			// Windows: wall below the opening and wall above it.
			const float OpeningBottom = FMath::Clamp(WindowBottom, 0.f, WallHeight);
			const float OpeningTop = FMath::Clamp(WindowTop, OpeningBottom, WallHeight);
			TArray<FTransform> Blockers;
			for (const FRoomDoorway& Window : LayoutToShow->GetWindows())
			{
				if (OpeningBottom > 0.f)
				{
					Transforms.Add(OpeningTransform(WallMesh, Window, 0.f, OpeningBottom));
				}
				if (OpeningTop < WallHeight)
				{
					Transforms.Add(OpeningTransform(WallMesh, Window, OpeningTop, WallHeight - OpeningTop));
				}
				if (OpeningTop > OpeningBottom)
				{
					Blockers.Add(OpeningTransform(WallMesh, Window, OpeningBottom, OpeningTop - OpeningBottom));
				}
			}
			Walls->AddInstances(Transforms, false);

			if (WindowBlockers)
			{
				WindowBlockers->SetStaticMesh(WallMesh);
				if (bBlockWindows)
				{
					Raise(Blockers);
					WindowBlockers->AddInstances(Blockers, false);
				}
			}
		}

		// Markers for where pickups and enemies will appear when the game starts.
		if (PickupMarkers && EnemyMarkers && TeleportMarkers)
		{
			const auto Colour = [this](UInstancedStaticMeshComponent* Component, const FLinearColor& Color)
			{
				if (MarkerMaterial)
				{
					UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
					if (!Dynamic || Dynamic->Parent != MarkerMaterial)
					{
						Dynamic = UMaterialInstanceDynamic::Create(MarkerMaterial, Component);
						Component->SetMaterial(0, Dynamic);
					}
					Dynamic->SetVectorParameterValue(TEXT("Color"), Color);
				}
			};
			Colour(PickupMarkers, FLinearColor(1.f, 0.8f, 0.05f));
			Colour(EnemyMarkers, FLinearColor(0.9f, 0.35f, 0.05f));   // Orange, as in the spreadsheet; red is the goal.
			Colour(TeleportMarkers, FLinearColor(0.05f, 0.6f, 1.f));

			const float Across = FMath::Min(TileSize * 0.6f, 60.f);
			for (const FRoomSpawnPoint& Point : LayoutToShow->GetSpawnPoints())
			{
				const bool bPickup = Point.Kind == ERoomSpawnKind::Pickup;
				if (Point.Kind == ERoomSpawnKind::Teleport)
				{
					const float Wide = FMath::Min(TileSize * 0.8f, 80.f);
					TeleportMarkers->AddInstance(UMazeLibrary::FitMeshToBox(TeleportMarkers->GetStaticMesh(), FVector(Wide, Wide, 8.f),
						URoomLayout::TileToLocalLocation(Point.Tile, TileSize) + FVector(0.0, 0.0, Base), FRotator::ZeroRotator));
					continue;
				}
				UInstancedStaticMeshComponent* Component = bPickup ? PickupMarkers.Get() : EnemyMarkers.Get();
				Component->AddInstance(UMazeLibrary::FitMeshToBox(Component->GetStaticMesh(), FVector(Across, Across, bPickup ? 15.f : 180.f),
					URoomLayout::TileToLocalLocation(Point.Tile, TileSize) + FVector(0.0, 0.0, Base), FRotator::ZeroRotator));
			}
		}

		// Stairs up to the next floor. Each flight is one tile wide; flights side by side make wider stairs.
		if (StairInstances && StairBlockers && RailInstances && !bTopFloor && LayoutToShow->GetStairs().Num() > 0)
		{
			UInstancedStaticMeshComponent* StepParts = GetFloorParts(StairInstances, Floor);
			UInstancedStaticMeshComponent* RailParts = GetFloorParts(RailInstances, Floor + 1);   // Rails stand on the floor above.
			StepParts->SetStaticMesh(FloorMesh);
			StepParts->SetMaterial(0, FloorMaterial);
			StairBlockers->SetStaticMesh(FloorMesh);
			RailParts->SetStaticMesh(WallMesh);
			RailParts->SetMaterial(0, WallMaterial ? WallMaterial.Get() : DefaultWallMaterial.Get());
			const URoomLayout* Above = WholeLayout->GetFloor(Floor + 1);
			const float Rise = GetFloorHeight(Floor + 1) - Base;
			TArray<FTransform> Steps;
			TArray<FTransform> Blockers;
			TArray<FTransform> Rails;
			for (const FRoomStairs& Flight : LayoutToShow->GetStairs())
			{
				MakeStairPieces(Flight, TileSize, Rise, StepHeight, FloorMesh, Steps, Blockers);
				if (bStairRails)
				{
					MakeStairRails(Flight, Above, TileSize, StairRailHeight, WallMesh, Rails);
				}
			}
			StepParts->AddInstances(Steps, false);
			Raise(Blockers);
			StairBlockers->AddInstances(Blockers, false);
			RailParts->AddInstances(Rails, false);
		}

		Floors->SetStaticMesh(FloorMesh);
		Floors->SetMaterial(0, FloorMaterial);
		RoofInstances->SetStaticMesh(FloorMesh);
		RoofInstances->SetMaterial(0, RoofMaterial ? RoofMaterial.Get() : FloorMaterial.Get());
		if (FloorMesh)
		{
			TArray<FTransform> Transforms;
			// Thin walls leave room beside them, so the floor carries on under the wall tiles.
			for (const FRoomRect& Rect : bThinWalls ? LayoutToShow->GetSlabRects() : LayoutToShow->GetFloorRects())
			{
				Transforms.Add(BoxTransform(FloorMesh, Rect, -UMazeLibrary::FloorThickness, UMazeLibrary::FloorThickness));
			}
			Floors->AddInstances(Transforms, false);

			if (bRoof)
			{
				Transforms.Reset();
				// The floor above is this floor's roof. Only what it leaves uncovered needs a roof of its own.
				for (const FRoomRect& Rect : bTopFloor ? LayoutToShow->GetRoofRects() : LayoutToShow->GetOpenRoofRects(WholeLayout->GetFloor(Floor + 1)))
				{
					Transforms.Add(BoxTransform(FloorMesh, Rect, WallHeight, RoofThickness));
				}
				Raise(Transforms);
				RoofInstances->AddInstances(Transforms, false);
			}
		}

		if ((bRoof || !bTopFloor) && bLightsUnderRoof && LightBrightness > 0.f)   // Under a floor is as dark as under a roof.
		{
			const TArray<FIntPoint> LightTiles = LayoutToShow->GetLightTiles(CorridorLightSpacing);
			const TArray<FRoomArea>& Rooms = LayoutToShow->GetRooms();
			for (int32 Index = 0; Index < LightTiles.Num() && Index < MaxRoofLights; ++Index)
			{
				// The first lights are one per room; the rest are along the corridors.
				float Reach = CorridorLightSpacing * TileSize * 1.5f;
				if (Rooms.IsValidIndex(Index))
				{
					Reach = FMath::Clamp(FMath::Max(Rooms[Index].Size.X, Rooms[Index].Size.Y) * TileSize, 400.f, 3000.f);
				}

				// Not saved with the level: they are made again whenever the level is built.
				UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
				Light->SetMobility(EComponentMobility::Movable);
				Light->IntensityUnits = ELightUnits::Candelas;
				Light->Intensity = LightBrightness;
				Light->LightColor = LightColor.ToFColor(true);
				Light->AttenuationRadius = Reach;
				Light->CastShadows = false;   // Cheap enough to have one in every room.
				Light->SetupAttachment(SceneRoot);
				Light->SetRelativeLocation(URoomLayout::TileToLocalLocation(LightTiles[Index], TileSize) + FVector(0.0, 0.0, Base + FMath::Max(WallHeight - 40.f, WallHeight * 0.5f)));
				Light->RegisterComponent();
				RoofLights.Add(Light);
			}
		}
	}
}

void ARoomLevelActor::MakeStairPieces(const FRoomStairs& Flight, float TileSize, float Rise, float StepHeight, const UStaticMesh* Mesh, TArray<FTransform>& OutSteps, TArray<FTransform>& OutBlockers)
{
	const FVector Uphill(Flight.Direction.X, Flight.Direction.Y, 0.0);
	const FVector Across(-Uphill.Y, Uphill.X, 0.0);
	const float Run = Flight.Length * TileSize;
	// The middle of the bottom edge of the flight.
	const FVector Foot = URoomLayout::TileToLocalLocation(Flight.Foot, TileSize) - Uphill * (TileSize * 0.5);
	// A box in the flight's own space: so far along, so far up, the full width.
	const auto FlightBox = [&](float AlongFrom, float AlongTo, float Bottom, float Top)
	{
		const FVector Centre = Foot + Uphill * ((AlongFrom + AlongTo) * 0.5) + FVector(0.0, 0.0, Bottom);
		const FVector Size = (Uphill * (AlongTo - AlongFrom) + Across * TileSize).GetAbs() + FVector(0.0, 0.0, Top - Bottom);
		return UMazeLibrary::FitMeshToBox(Mesh, Size, Centre, FRotator::ZeroRotator);
	};

	// Steps to look at: each one a block from its front edge to the back of the flight, so the stairs are solid underneath.
	const int32 NumSteps = FMath::Clamp(FMath::RoundToInt32(Rise / FMath::Max(StepHeight, 5.f)), 2, 200);
	const float Tread = Run / NumSteps;
	const float Riser = Rise / NumSteps;
	for (int32 Step = 0; Step < NumSteps; ++Step)
	{
		OutSteps.Add(FlightBox(Step * Tread, Run, Step * Riser, (Step + 1) * Riser));
		// The same blocks one step lower are solid: nothing can walk in under the slope from the side.
		if (Step > 0)
		{
			OutBlockers.Add(FlightBox(Step * Tread, Run, (Step - 1) * Riser, Step * Riser));
		}
	}

	// The slope to walk on: a tilted slab through the middle of the steps' edges, so feet neither float nor sink far.
	const float Angle = FMath::Atan2(Rise, Run);
	const float SlabLength = FMath::Sqrt(Run * Run + Rise * Rise);
	const float SlabThickness = FMath::Min(Riser, 20.f);
	const FVector SurfaceMiddle = Foot + Uphill * (Run * 0.5) + FVector(0.0, 0.0, Rise * 0.5 + Riser * 0.5);
	const FVector SlabNormal = -Uphill * FMath::Sin(Angle) + FVector(0.0, 0.0, FMath::Cos(Angle));
	const FRotator SlabRotation(FMath::RadiansToDegrees(Angle), FMath::RadiansToDegrees(FMath::Atan2(Uphill.Y, Uphill.X)), 0.f);
	OutBlockers.Add(UMazeLibrary::FitMeshToBox(Mesh, FVector(SlabLength, TileSize, SlabThickness), SurfaceMiddle - SlabNormal * SlabThickness, SlabRotation));
}

void ARoomLevelActor::MakeStairRails(const FRoomStairs& Flight, const URoomLayout* Above, float TileSize, float RailHeight, const UStaticMesh* Mesh, TArray<FTransform>& OutRails)
{
	if (!Above)
	{
		return;
	}
	// Wherever floor meets the opening. Not across the top, where you step off.
	const float RailThickness = FMath::Min(8.f, TileSize * 0.25f);
	const FIntPoint Sides[3] = { FIntPoint(-Flight.Direction.Y, Flight.Direction.X), FIntPoint(Flight.Direction.Y, -Flight.Direction.X), FIntPoint(-Flight.Direction.X, -Flight.Direction.Y) };
	for (int32 Along = 0; Along < Flight.Length; ++Along)
	{
		const FIntPoint Tile = Flight.Foot + Flight.Direction * Along;
		const FVector Middle = URoomLayout::TileToLocalLocation(Tile, TileSize);
		for (const FIntPoint& Side : Sides)
		{
			if (Above->IsWalkable(Tile + Side))
			{
				const FVector Out(Side.X, Side.Y, 0.0);
				const FVector Size = (Out * RailThickness + FVector(-Out.Y, Out.X, 0.0) * TileSize).GetAbs() + FVector(0.0, 0.0, RailHeight);
				OutRails.Add(UMazeLibrary::FitMeshToBox(Mesh, Size, Middle + Out * (TileSize * 0.5), FRotator::ZeroRotator));
			}
		}
	}
}

void ARoomLevelActor::SetShowStartAndEndMarkers(bool bShow)
{
	bShowStartAndEndMarkers = bShow;
	UpdateMarkers();
}

void ARoomLevelActor::UpdateMarkers()
{
	const bool bVisible = bShowStartAndEndMarkers && Layout != nullptr && Layout->HasStart();
	const FVector StartUp(0.0, 0.0, Layout ? GetFloorHeight(Layout->StartFloor) : 0.f);
	const FVector EndUp(0.0, 0.0, Layout ? GetFloorHeight(Layout->EndFloor) : 0.f);
	const FIntPoint Start = Layout ? Layout->StartTile : FIntPoint::ZeroValue;
	const FIntPoint End = Layout ? Layout->EndTile : FIntPoint::ZeroValue;
	const float PadRadius = FMath::Clamp(TileSize * 0.9f, 1.f, 120.f);
	// A beacon taller than the walls would poke through the roof.
	const float BeaconHeight = bRoof ? FMath::Min(MarkerBeaconHeight, WallHeight) : MarkerBeaconHeight;

	AMazeMarker::StyleMarker(StartMarkerPad, StartMarkerBeacon, MarkerMaterial,
		URoomLayout::TileToLocalLocation(Start, TileSize) + StartUp, StartMarkerColor, PadRadius, BeaconHeight, bVisible);
	AMazeMarker::StyleMarker(EndMarkerPad, EndMarkerBeacon, MarkerMaterial,
		URoomLayout::TileToLocalLocation(End, TileSize) + EndUp, EndMarkerColor, PadRadius, BeaconHeight, bVisible);
}

// ------------------------------------------------------------------- Doors

int32 ARoomLevelActor::GetNumFloors() const
{
	return Layout ? Layout->GetNumFloors() : 1;
}

float ARoomLevelActor::GetFloorHeight(int32 Floor) const
{
	// Each floor's slab sits on top of the walls below it.
	return FMath::Max(Floor, 0) * (WallHeight + UMazeLibrary::FloorThickness);
}

FVector ARoomLevelActor::GetFloorTileWorldLocation(int32 Floor, FIntPoint Tile) const
{
	return GetActorTransform().TransformPosition(URoomLayout::TileToLocalLocation(Tile, TileSize) + FVector(0.0, 0.0, GetFloorHeight(Floor)));
}

int32 ARoomLevelActor::GetFloorAtWorldLocation(FVector WorldLocation) const
{
	const float Up = GetActorTransform().InverseTransformPosition(WorldLocation).Z;
	// A little below a floor still counts as that floor, so standing on it is never the floor beneath.
	const int32 Floor = FMath::FloorToInt32((Up + UMazeLibrary::FloorThickness) / (WallHeight + UMazeLibrary::FloorThickness));
	return FMath::Clamp(Floor, 0, GetNumFloors() - 1);
}

TArray<FRoomDoorway> ARoomLevelActor::GetDoorways() const
{
	return AllOnFloors<FRoomDoorway>(Layout, &URoomLayout::GetDoorways);
}

int32 ARoomLevelActor::GetNumDoorways() const
{
	return GetDoorways().Num();
}

int32 ARoomLevelActor::GetDoorwayFloor(int32 DoorwayIndex) const
{
	int32 Floor = 0;
	FindOnFloors<FRoomDoorway>(Layout, DoorwayIndex, &URoomLayout::GetDoorways, Floor);
	return Floor;
}

FTransform ARoomLevelActor::GetDoorwayTransform(int32 DoorwayIndex) const
{
	int32 Floor = 0;
	const FRoomDoorway* Doorway = FindOnFloors<FRoomDoorway>(Layout, DoorwayIndex, &URoomLayout::GetDoorways, Floor);
	if (!Doorway)
	{
		return GetActorTransform();
	}
	const FTransform Local(FRotator(0.f, URoomLayout::GetDoorwayYaw(*Doorway), 0.f), URoomLayout::DoorwayToLocalLocation(*Doorway, TileSize) + FVector(0.0, 0.0, GetFloorHeight(Floor)));
	FTransform World = Local * GetActorTransform();
	World.SetScale3D(FVector::OneVector);
	return World;
}

FVector ARoomLevelActor::GetDoorwaySize(int32 DoorwayIndex) const
{
	int32 Floor = 0;
	const FRoomDoorway* Found = FindOnFloors<FRoomDoorway>(Layout, DoorwayIndex, &URoomLayout::GetDoorways, Floor);
	if (!Found)
	{
		return FVector::ZeroVector;
	}
	const FRoomDoorway& Doorway = *Found;
	const float OpeningHeight = (DoorHeight > 0.f && DoorHeight < WallHeight) ? DoorHeight : WallHeight;
	const FVector Size = URoomLayout::GetOpeningLocalSize(Doorway, TileSize, GetWallThickness());
	return Doorway.bPassageAlongX ? FVector(Size.X, Size.Y, OpeningHeight) : FVector(Size.Y, Size.X, OpeningHeight);
}

void ARoomLevelActor::RemoveDoors()
{
	for (AActor* Door : SpawnedDoors)
	{
		if (IsValid(Door))
		{
			Door->Destroy();
		}
	}
	SpawnedDoors.Reset();
}

bool ARoomLevelActor::FitDoorToOpening(AActor* Door, FVector OpeningSize)
{
	if (!Door || !Door->GetRootComponent() || OpeningSize.Y <= 0.0 || OpeningSize.Z <= 0.0)
	{
		return false;
	}

	// A Maze Door knows how to lay itself out at any size, which looks better than being stretched.
	if (AMazeDoor* ReadyMade = Cast<AMazeDoor>(Door))
	{
		ReadyMade->SetOpeningSize(OpeningSize);
		return true;
	}

	// The look of a Maze Lock hangs on its Visuals point. Stretching that leaves the touch area alone.
	USceneComponent* Target = Door->GetRootComponent();
	for (UActorComponent* Component : Door->GetComponents())
	{
		USceneComponent* Scene = Cast<USceneComponent>(Component);
		if (Scene && Scene != Target && Scene->GetFName() == TEXT("Visuals"))
		{
			Target = Scene;
			break;
		}
	}

	// Measure the meshes in the door's own space: X through the wall, Y across the doorway, Z up.
	const FTransform DoorToWorld = Door->GetActorTransform();
	TArray<USceneComponent*> Parts;
	Target->GetChildrenComponents(true, Parts);
	Parts.Add(Target);
	FBox Bounds(ForceInit);
	for (const USceneComponent* Part : Parts)
	{
		const UMeshComponent* Mesh = Cast<UMeshComponent>(Part);
		if (Mesh && Mesh->GetOwner() == Door)
		{
			Bounds += Mesh->CalcBounds(Mesh->GetComponentTransform().GetRelativeTransform(DoorToWorld)).GetBox();
		}
	}
	const FVector Size = Bounds.IsValid ? Bounds.GetSize() : FVector::ZeroVector;
	if (Size.Y < UE_KINDA_SMALL_NUMBER || Size.Z < UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}

	// Width and height are made to match. Thickness only ever shrinks, so a thin door panel stays thin.
	FVector Scale(1.0, OpeningSize.Y / Size.Y, OpeningSize.Z / Size.Z);
	if (OpeningSize.X > 0.0 && Size.X > OpeningSize.X)
	{
		Scale.X = OpeningSize.X / Size.X;
	}
	// After scaling, the middle of the meshes goes to the middle of the opening, which stands on the floor.
	const FVector Offset = FVector(0.0, 0.0, OpeningSize.Z * 0.5) - Bounds.GetCenter() * Scale;

	if (Target->IsA<UMeshComponent>())
	{
		// The door is one mesh with nothing above it to hang on, so the whole actor is stretched.
		Door->SetActorLocation(DoorToWorld.TransformPosition(Offset));
		Door->SetActorScale3D(Door->GetActorScale3D() * Scale);
		return true;
	}

	// Each piece hanging on the target is stretched by itself, and the target is left alone. A piece stretched
	// this way can still be turned afterwards (a door swinging on a hinge) without being pulled out of shape.
	for (USceneComponent* Piece : TArray<USceneComponent*>(Target->GetAttachChildren()))
	{
		if (!Piece || Piece->GetOwner() != Door)
		{
			continue;
		}
		TArray<USceneComponent*> Inside;
		Piece->GetChildrenComponents(true, Inside);
		Inside.Add(Piece);
		if (!Inside.ContainsByPredicate([](const USceneComponent* Part) { return Part && Part->IsA<UMeshComponent>(); }))
		{
			continue;   // A touch area or a light: nothing to stretch.
		}
		const FTransform InDoor = Piece->GetComponentTransform().GetRelativeTransform(DoorToWorld);
		// The piece may have been turned in the Blueprint, so the stretch is worked out along its own axes.
		const FVector OwnScale = InDoor.GetRotation().UnrotateVector(Scale).GetAbs();
		Piece->SetWorldTransform(FTransform(InDoor.GetRotation(), InDoor.GetLocation() * Scale + Offset, InDoor.GetScale3D() * OwnScale) * DoorToWorld);
	}
	return true;
}

void ARoomLevelActor::SpawnDoors()
{
	RemoveDoors();
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !DoorClass || !Layout || !HasAuthority())
	{
		return;
	}

	const TArray<FRoomDoorway> Doorways = GetDoorways();   // Every floor's.
	for (int32 Index = 0; Index < Doorways.Num(); ++Index)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.Owner = this;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Door = World->SpawnActor<AActor>(DoorClass, GetDoorwayTransform(Index), SpawnParameters);
		SpawnedDoors.Add(Door);   // Kept even if empty, so the list lines up with Get Doorways.
		if (Door)
		{
			if (bFitDoorsToDoorways)
			{
				FitDoorToOpening(Door, GetDoorwaySize(Index));
			}
			ReceiveDoorSpawned(Door, Index, Doorways[Index]);
		}
	}
}

// ------------------------------------------- Windows, pickups and enemies

TArray<FRoomDoorway> ARoomLevelActor::GetWindows() const
{
	return AllOnFloors<FRoomDoorway>(Layout, &URoomLayout::GetWindows);
}

FTransform ARoomLevelActor::GetWindowTransform(int32 WindowIndex) const
{
	int32 Floor = 0;
	const FRoomDoorway* Window = FindOnFloors<FRoomDoorway>(Layout, WindowIndex, &URoomLayout::GetWindows, Floor);
	if (!Window)
	{
		return GetActorTransform();
	}
	const FTransform Local(FRotator(0.f, URoomLayout::GetDoorwayYaw(*Window), 0.f), URoomLayout::DoorwayToLocalLocation(*Window, TileSize) + FVector(0.0, 0.0, GetFloorHeight(Floor)));
	FTransform World = Local * GetActorTransform();
	World.SetScale3D(FVector::OneVector);
	return World;
}

TArray<FRoomSpawnPoint> ARoomLevelActor::GetSpawnPoints() const
{
	return AllOnFloors<FRoomSpawnPoint>(Layout, &URoomLayout::GetSpawnPoints);
}

int32 ARoomLevelActor::GetSpawnPointFloor(int32 SpawnPointIndex) const
{
	int32 Floor = 0;
	FindOnFloors<FRoomSpawnPoint>(Layout, SpawnPointIndex, &URoomLayout::GetSpawnPoints, Floor);
	return Floor;
}

FVector ARoomLevelActor::GetSpawnPointWorldLocation(int32 SpawnPointIndex) const
{
	int32 Floor = 0;
	const FRoomSpawnPoint* Point = FindOnFloors<FRoomSpawnPoint>(Layout, SpawnPointIndex, &URoomLayout::GetSpawnPoints, Floor);
	return Point ? GetFloorTileWorldLocation(Floor, Point->Tile) : GetActorLocation();
}

void ARoomLevelActor::RemovePickupsAndEnemies()
{
	for (AActor* Spawned : SpawnedPickupsAndEnemies)
	{
		if (IsValid(Spawned))
		{
			Spawned->Destroy();
		}
	}
	SpawnedPickupsAndEnemies.Reset();
}

void ARoomLevelActor::SpawnPickupsAndEnemies()
{
	RemovePickupsAndEnemies();
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !Layout || !HasAuthority())
	{
		return;
	}

	TSet<FString> Missing;
	const FRotator Rotation(0.f, GetActorRotation().Yaw, 0.f);
	const TArray<FRoomSpawnPoint> Points = GetSpawnPoints();   // Every floor's.
	for (int32 PointIndex = 0; PointIndex < Points.Num(); ++PointIndex)
	{
		const FRoomSpawnPoint& Point = Points[PointIndex];
		const FVector PointLocation = GetSpawnPointWorldLocation(PointIndex);
		if (Point.Kind == ERoomSpawnKind::Teleport)
		{
			FActorSpawnParameters TeleporterParameters;
			TeleporterParameters.Owner = this;
			TeleporterParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			UClass* Class = TeleporterClass ? TeleporterClass.Get() : ARoomTeleporter::StaticClass();
			if (ARoomTeleporter* Teleporter = World->SpawnActor<ARoomTeleporter>(Class, PointLocation, Rotation, TeleporterParameters))
			{
				Teleporter->Number = Point.Number;
				Teleporter->Rooms = this;
				SpawnedPickupsAndEnemies.Add(Teleporter);
			}
			continue;
		}
		const bool bPickup = Point.Kind == ERoomSpawnKind::Pickup;
		const int32 Entry = Point.Number - 1;
		UClass* Class = bPickup
			? (PickupClasses.IsValidIndex(Entry) ? PickupClasses[Entry].Get() : nullptr)
			: (EnemyClasses.IsValidIndex(Entry) ? EnemyClasses[Entry].Get() : nullptr);
		if (!Class)
		{
			Missing.Add(FString::Printf(TEXT("%s%d"), bPickup ? TEXT("P") : TEXT("E"), Point.Number));
			continue;
		}

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.Owner = this;
		// Pickups go exactly where they are marked. Enemies are nudged if they would start inside something.
		SpawnParameters.SpawnCollisionHandlingOverride = bPickup
			? ESpawnActorCollisionHandlingMethod::AlwaysSpawn : ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		const FVector Location = PointLocation + GetActorUpVector() * (bPickup ? 0.f : 100.f);
		if (AActor* Spawned = World->SpawnActor<AActor>(Class, Location, Rotation, SpawnParameters))
		{
			SpawnedPickupsAndEnemies.Add(Spawned);
			if (bPickup)
			{
				ReceivePickupSpawned(Spawned, Point.Number, Point.Tile);
			}
			else
			{
				ReceiveEnemySpawned(Spawned, Point.Number, Point.Tile);
			}
		}
	}

	if (Missing.Num() > 0)
	{
		UE_LOG(LogMaze, Warning, TEXT("%s: the floor plan uses %s, but nothing is set for them in Pickup Classes or Enemy Classes, so nothing was made there."),
			*GetName(), *FString::Join(Missing.Array(), TEXT(", ")));
	}
}

// ---------------------------------------------------------------- Teleport

FString ARoomLevelActor::RemoveNumberFromEnd(const FString& Name)
{
	int32 Length = Name.Len();
	while (Length > 0 && FChar::IsDigit(Name[Length - 1]))
	{
		--Length;
	}
	return Name.Left(Length);
}

FString ARoomLevelActor::GetCurrentMapName(const UObject* WorldContextObject)
{
	return UGameplayStatics::GetCurrentLevelName(WorldContextObject, true);
}

FString ARoomLevelActor::GetTeleportLevelName(int32 Number) const
{
	FString Prefix = TeleportLevelPrefix;
	if (Prefix.IsEmpty())
	{
		Prefix = RemoveNumberFromEnd(FloorPlan ? FloorPlan->GetName() : GetCurrentMapName(this));
	}
	return FString::Printf(TEXT("%s%d"), *Prefix, Number);
}

URoomFloorPlan* ARoomLevelActor::FindTeleportFloorPlan(int32 Number) const
{
	if (TeleportFloorPlans.IsValidIndex(Number - 1) && TeleportFloorPlans[Number - 1])
	{
		return TeleportFloorPlans[Number - 1];
	}
	// A plan with the right name, next to the one in use.
	if (FloorPlan && Number >= 1)
	{
		const FString Name = GetTeleportLevelName(Number);
		const FString Package = FPackageName::GetLongPackagePath(FloorPlan->GetPackage()->GetName()) / Name;
		if (FPackageName::IsValidLongPackageName(Package) && FPackageName::DoesPackageExist(Package))
		{
			return LoadObject<URoomFloorPlan>(nullptr, *(Package + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
	}
	return nullptr;
}

bool ARoomLevelActor::OpenMapNamed(const UObject* WorldContextObject, const FString& MapName)
{
	if (!WorldContextObject || MapName.IsEmpty())
	{
		return false;
	}
	TArray<FAssetData> Maps;
	IAssetRegistry::GetChecked().GetAssetsByClass(UWorld::StaticClass()->GetClassPathName(), Maps);
	for (const FAssetData& Map : Maps)
	{
		if (Map.AssetName.ToString().Equals(MapName, ESearchCase::IgnoreCase))
		{
			UGameplayStatics::OpenLevel(WorldContextObject, Map.PackageName);
			return true;
		}
	}
	return false;
}

bool ARoomLevelActor::TeleportToLevel(int32 Number)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	// Arriving on top of another teleporter must not send the player straight on again. Nor does anything
	// teleport while a run is being replayed.
	if (bShowingTrackerArea || bTeleportPending || World->GetTimeSeconds() - LastTeleportTime < TeleportCooldown)
	{
		return true;
	}

	if (URoomFloorPlan* Plan = FindTeleportFloorPlan(Number))
	{
		// Not now: this is called from inside the teleporter, which the rebuild removes.
		bTeleportPending = true;
		PendingTeleportPlan = Plan;
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			URoomFloorPlan* Next = PendingTeleportPlan;
			PendingTeleportPlan = nullptr;
			bTeleportPending = false;
			GoToFloorPlan(Next);
		}));
		return true;
	}

	const FString Name = GetTeleportLevelName(Number);
	if (OpenMapNamed(this, Name))
	{
		bTeleportPending = true;   // The map is on its way: ignore anything else.
		return true;
	}
	UE_LOG(LogMaze, Warning, TEXT("%s: teleporter T%d has nowhere to go. Set entry %d of Teleport Floor Plans, or make a Room Floor Plan or a map called %s."),
		*GetName(), Number, Number - 1, *Name);
	return false;
}

void ARoomLevelActor::GoToFloorPlan(URoomFloorPlan* NewFloorPlan)
{
	if (!NewFloorPlan)
	{
		return;
	}
	FloorPlan = NewFloorPlan;
	GenerateLevel();
	MovePlayersToStart();
	if (const UWorld* World = GetWorld())
	{
		LastTeleportTime = World->GetTimeSeconds();
	}
	ReceiveTeleported(NewFloorPlan);
}

void ARoomLevelActor::MovePlayersToStart()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FTransform Start = GetPlayerStartTransform();
	for (TActorIterator<APlayerController> It(World); It; ++It)
	{
		APlayerController* Player = *It;
		APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (Pawn)
		{
			Pawn->TeleportTo(Start.GetLocation(), Start.Rotator(), false, true);
			Player->SetControlRotation(Start.Rotator());
			if (UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Pawn->GetRootComponent()))
			{
				Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
			}
			if (ACharacter* Character = Cast<ACharacter>(Pawn))
			{
				Character->GetCharacterMovement()->StopMovementImmediately();
			}
		}
	}
}

TArray<AActor*> ARoomLevelActor::GetSpawnedPickupsAndEnemies() const
{
	TArray<AActor*> Result;
	for (AActor* Spawned : SpawnedPickupsAndEnemies)
	{
		if (IsValid(Spawned))
		{
			Result.Add(Spawned);
		}
	}
	return Result;
}

TArray<AActor*> ARoomLevelActor::GetSpawnedDoors() const
{
	TArray<AActor*> Result;
	Result.Reserve(SpawnedDoors.Num());
	for (AActor* Door : SpawnedDoors)
	{
		Result.Add(Door);
	}
	return Result;
}

// ----------------------------------------------------------------- Queries

FTransform ARoomLevelActor::GetPlayerStartTransform() const
{
	// The game mode can ask for this before the level has been built, and the start tile is not
	// known until it has. Working the layout out here does not touch the walls.
	if (!Layout && bGenerateAutomatically)
	{
		const_cast<ARoomLevelActor*>(this)->BuildLayoutData();
	}
	const bool bHasStart = Layout && Layout->HasStart();
	const FIntPoint Tile = bHasStart ? Layout->StartTile : FIntPoint::ZeroValue;
	// 100 units up so a standard character capsule (88 half-height) starts just above the floor.
	const FVector Location = GetFloorTileWorldLocation(bHasStart ? Layout->StartFloor : 0, Tile) + GetActorUpVector() * 100.f;
	return FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), Location);
}

FVector ARoomLevelActor::GetTileWorldLocation(FIntPoint Tile) const
{
	return GetActorTransform().TransformPosition(URoomLayout::TileToLocalLocation(Tile, TileSize));
}

bool ARoomLevelActor::GetTileAtWorldLocation(FVector WorldLocation, FIntPoint& Tile) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	Tile = URoomLayout::LocalLocationToTile(Local, TileSize);
	return Layout && Layout->IsInside(Tile);
}

FVector ARoomLevelActor::GetRoomWorldLocation(int32 RoomId) const
{
	if (!Layout || !Layout->GetRooms().IsValidIndex(RoomId))
	{
		return GetActorLocation();
	}
	const FRoomArea& Room = Layout->GetRooms()[RoomId];
	FRoomRect Rect;
	Rect.Min = Room.Min;
	Rect.Size = Room.Size;
	// A room from a hand-drawn plan may not have floor in the middle of its bounds.
	const FVector Middle = URoomLayout::RectToLocalLocation(Rect, TileSize);
	const bool bMiddleIsFloor = Layout->GetRoomAtTile(URoomLayout::LocalLocationToTile(Middle, TileSize)) == RoomId;
	return GetActorTransform().TransformPosition(bMiddleIsFloor ? Middle : URoomLayout::TileToLocalLocation(Room.Centre, TileSize));
}

int32 ARoomLevelActor::GetRoomAtWorldLocation(FVector WorldLocation) const
{
	FIntPoint Tile;
	return GetTileAtWorldLocation(WorldLocation, Tile) ? Layout->GetRoomAtTile(Tile) : INDEX_NONE;
}

// -------------------------------------------------------- Map and player

UMazeMapWidget* ARoomLevelActor::ShowMap()
{
	UWorld* World = GetWorld();
	// Maps are for players looking at a screen: not the editor viewport and not a dedicated server.
	if (MapWidget || !World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || !World->GetFirstLocalPlayerFromController())
	{
		return MapWidget;
	}

	MapWidget = CreateWidget<UMazeMapWidget>(World, MapWidgetClass ? MapWidgetClass.Get() : UMazeMapWidget::StaticClass());
	if (MapWidget)
	{
		MapWidget->RoomLevel = this;
		MapWidget->CellsVisible = MapTilesVisible;
		MapWidget->AddToViewport();
	}
	return MapWidget;
}

void ARoomLevelActor::GivePlayersMazeCharacters()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	bool bWaitingForAPlayer = World->GetNumPlayerControllers() == 0;
	for (TActorIterator<APlayerController> It(World); It; ++It)
	{
		APlayerController* Player = *It;
		if (Player && !Player->GetPawn())
		{
			bWaitingForAPlayer = true;   // No pawn yet: it may still be on its way.
		}
		else if (Player)
		{
			GivePlayerMazeCharacter(Player);
		}
	}

	if (bWaitingForAPlayer && --PlayerSwapAttemptsLeft > 0)
	{
		World->GetTimerManager().SetTimer(PlayerSwapTimer, this, &ARoomLevelActor::GivePlayersMazeCharacters, 0.1f, false);
	}
}

ACharacter* ARoomLevelActor::GivePlayerMazeCharacter(APlayerController* Player)
{
	UWorld* World = GetWorld();
	if (!World || !Player || !PlayerCharacterClass)
	{
		return nullptr;
	}

	APawn* OldPawn = Player->GetPawn();
	if (OldPawn && OldPawn->IsA<ACharacter>())
	{
		return nullptr;   // Already walking: leave the player's own character alone.
	}

	const FTransform Start = GetPlayerStartTransform();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ACharacter* Character = World->SpawnActor<ACharacter>(PlayerCharacterClass, Start, SpawnParameters);
	if (!Character)
	{
		return nullptr;
	}

	Player->Possess(Character);
	Player->SetControlRotation(Start.Rotator());
	if (OldPawn)
	{
		OldPawn->Destroy();
	}
	return Character;
}
