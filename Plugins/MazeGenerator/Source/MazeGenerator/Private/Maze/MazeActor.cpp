/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Maze/MazeActor.h"
#include "Maze/MazeGrid.h"
#include "Maze/MazeAlgorithm.h"
#include "Maze/MazeLibrary.h"
#include "Player/MazeCharacter.h"
#include "Map/MazeMapWidget.h"
#include "Maze/MazeMarker.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
FOnMazeBakeRequested AMazeActor::OnBakeRequested;
#endif

AMazeActor::AMazeActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

#if WITH_EDITORONLY_DATA
	// In World Partition levels (such as the Open World template) actors are normally loaded only
	// when the player is near them. A maze must always be loaded: the Level Blueprint and the game
	// mode both need to find it when the game starts.
	bIsSpatiallyLoaded = false;
#endif

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	WallInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WallInstances"));
	WallInstances->SetupAttachment(SceneRoot);

	FloorInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FloorInstances"));
	FloorInstances->SetupAttachment(SceneRoot);

	DebugLines = CreateDefaultSubobject<ULineBatchComponent>(TEXT("DebugLines"));
	DebugLines->SetupAttachment(SceneRoot);
	DebugLines->SetHiddenInGame(false);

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

	Algorithm = UMazeAlgorithm_RecursiveBacktracker::StaticClass();
	PlayerCharacterClass = AMazeCharacter::StaticClass();
	MapWidgetClass = UMazeMapWidget::StaticClass();
}

void AMazeActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (bGenerateAutomatically && !bPlaying)
	{
		GenerateMaze();
	}
	else
	{
		// The line is drawn in world space, so it has to follow the actor when it is moved.
		UpdateSolutionPathLine();
		UpdateMarkers();
	}
}

void AMazeActor::BeginPlay()
{
	Super::BeginPlay();

	// The grid is not saved with the level, so a maze placed in the editor needs its data rebuilt
	// when the game starts. The same seed gives the same maze, so it matches the walls already there.
	if (!Grid && bGenerateAutomatically)
	{
		GenerateMaze();
	}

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

UMazeMapWidget* AMazeActor::ShowMap()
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
		MapWidget->Maze = this;
		MapWidget->CellsVisible = MapCellsVisible;
		MapWidget->AddToViewport();
	}
	return MapWidget;
}

void AMazeActor::GivePlayersMazeCharacters()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	bool bWaitingForAPlayer = World->GetNumPlayerControllers() == 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Player = It->Get();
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
		World->GetTimerManager().SetTimer(PlayerSwapTimer, this, &AMazeActor::GivePlayersMazeCharacters, 0.1f, false);
	}
}

ACharacter* AMazeActor::GivePlayerMazeCharacter(APlayerController* Player)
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

void AMazeActor::GenerateGridData()
{
	Width = FMath::Clamp(Width, 1, 1000);
	Height = FMath::Clamp(Height, 1, 1000);

	Grid = NewObject<UMazeGrid>(this, NAME_None, RF_Transient);
	Grid->Initialize(Width, Height);
	Grid->StartCell = FIntPoint(FMath::Clamp(StartCell.X, 0, Width - 1), FMath::Clamp(StartCell.Y, 0, Height - 1));
	Grid->EndCell = FIntPoint(FMath::Clamp(EndCell.X, 0, Width - 1), FMath::Clamp(EndCell.Y, 0, Height - 1));

	if (!Algorithm || Algorithm->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogMaze, Warning, TEXT("%s has no Algorithm set, so the maze has no passages."), *GetName());
		return;
	}

	UMazeAlgorithm* AlgorithmObject = NewObject<UMazeAlgorithm>(this, Algorithm, NAME_None, RF_Transient);
	const FRandomStream Random(Seed);
	AlgorithmObject->Generate(Grid, Random);
}

void AMazeActor::GenerateMaze()
{
	bPlaying = false;
	SetActorTickEnabled(false);
	PlaybackGrid = nullptr;

	GenerateGridData();
	ShowGrid(Grid);
	NotifyFinished();
}

void AMazeActor::RandomizeSeed()
{
	Modify();
	Seed = FMath::RandRange(0, MAX_int32 - 1);
	GenerateMaze();
}

void AMazeActor::SetGrid(UMazeGrid* NewGrid)
{
	if (!NewGrid)
	{
		return;
	}
	bPlaying = false;
	SetActorTickEnabled(false);
	PlaybackGrid = nullptr;

	Grid = NewGrid;
	Width = Grid->GetWidth();
	Height = Grid->GetHeight();
	StartCell = Grid->StartCell;
	EndCell = Grid->EndCell;
	ShowGrid(Grid);
	NotifyFinished();
}

void AMazeActor::PlayGeneration(float StepsPerSecond)
{
	GenerateGridData();

	// Start from a maze with every wall standing, then knock walls down as the steps play back.
	PlaybackGrid = NewObject<UMazeGrid>(this, NAME_None, RF_Transient);
	PlaybackGrid->Initialize(Grid->GetWidth(), Grid->GetHeight());
	PlaybackGrid->StartCell = Grid->StartCell;
	PlaybackGrid->EndCell = Grid->EndCell;
	bPlaying = true;   // Set first so the solution line stays hidden until the maze is finished.
	ShowGrid(PlaybackGrid);

	PlaybackRate = FMath::Max(StepsPerSecond, 0.1f);
	PlaybackIndex = 0;
	PlaybackAccumulator = 0.f;
	SetActorTickEnabled(true);
}

void AMazeActor::FinishGenerationNow()
{
	if (!bPlaying)
	{
		return;
	}
	bPlaying = false;
	SetActorTickEnabled(false);
	PlaybackGrid = nullptr;

	// Rebuild from the finished grid so no hidden wall pieces are left behind.
	ShowGrid(Grid);
	NotifyFinished();
}

void AMazeActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bPlaying || !Grid || !PlaybackGrid)
	{
		SetActorTickEnabled(false);
		return;
	}

	PlaybackAccumulator += DeltaSeconds * PlaybackRate;
	const TArray<FMazeStep>& Steps = Grid->GetSteps();

	bool bChanged = false;
	while (PlaybackAccumulator >= 1.f && PlaybackIndex < Steps.Num() && bPlaying)
	{
		PlaybackAccumulator -= 1.f;
		const FMazeStep Step = Steps[PlaybackIndex];
		const int32 StepIndex = PlaybackIndex++;

		PlaybackGrid->CarvePassage(Step.From, Step.Direction);
		HideWallForStep(Step);
		bChanged = true;

		ReceiveStepCarved(Step, StepIndex);
		OnStepCarved.Broadcast(Step, StepIndex);
	}

	if (bChanged && WallInstances)
	{
		WallInstances->MarkRenderStateDirty();
	}

	if (bPlaying && PlaybackIndex >= Steps.Num())
	{
		FinishGenerationNow();
	}
}

void AMazeActor::ShowGrid(UMazeGrid* GridToShow)
{
	ClearVisuals();
	if (GridToShow)
	{
		BuildVisuals(GridToShow);
	}
	UpdateSolutionPathLine();
	UpdateMarkers();
	// New walls: any hunters must look at the level again.
	UMazeLibrary::TellHuntersLevelChanged(this);
}

void AMazeActor::SetShowStartAndEndMarkers(bool bShow)
{
	bShowStartAndEndMarkers = bShow;
	UpdateMarkers();
}

void AMazeActor::UpdateMarkers()
{
	// Use the cells the maze really has: Start Cell and End Cell may be set outside the grid.
	const UMazeGrid* Shown = GetDisplayedGrid();
	const bool bVisible = bShowStartAndEndMarkers && Shown != nullptr;
	const FIntPoint Start = Shown ? Shown->StartCell : FIntPoint::ZeroValue;
	const FIntPoint End = Shown ? Shown->EndCell : FIntPoint::ZeroValue;
	// Small enough to sit inside the cell's walls.
	const float PadRadius = FMath::Max((CellSize - WallThickness) * 0.3f, 1.f);

	AMazeMarker::StyleMarker(StartMarkerPad, StartMarkerBeacon, MarkerMaterial,
		UMazeGrid::CellToLocalLocation(Start, CellSize), StartMarkerColor, PadRadius, MarkerBeaconHeight, bVisible);
	AMazeMarker::StyleMarker(EndMarkerPad, EndMarkerBeacon, MarkerMaterial,
		UMazeGrid::CellToLocalLocation(End, CellSize), EndMarkerColor, PadRadius, MarkerBeaconHeight, bVisible);
}

void AMazeActor::SetShowSolutionPath(bool bShow)
{
	bShowSolutionPath = bShow;
	UpdateSolutionPathLine();
}

void AMazeActor::UpdateSolutionPathLine()
{
	if (!DebugLines)
	{
		return;
	}
	DebugLines->Flush();

	// Nothing to show while the maze is still being carved: the route does not exist yet.
	if (!bShowSolutionPath || bPlaying || !Grid)
	{
		return;
	}

	const TArray<FVector> Path = GetSolutionPath();
	if (Path.Num() == 0)
	{
		return;
	}

	// Lift the line off the floor so it is not hidden inside it.
	const FVector Lift = GetActorUpVector() * FMath::Min(WallHeight * 0.25f, 50.f);
	TArray<FBatchedLine> Lines;
	Lines.Reserve(Path.Num());
	for (int32 Index = 1; Index < Path.Num(); ++Index)
	{
		Lines.Emplace(Path[Index - 1] + Lift, Path[Index] + Lift, SolutionPathColor, 0.f, SolutionPathThickness, SDPG_World);
	}
	DebugLines->DrawLines(Lines);

	// A ring at each end: small at the start, large at the goal.
	const float Radius = CellSize * 0.1f;
	DebugLines->DrawSphere(Path[0] + Lift, Radius, 12, SolutionPathColor, 0.f, SDPG_World, SolutionPathThickness * 0.5f);
	DebugLines->DrawSphere(Path.Last() + Lift, Radius * 2.f, 16, SolutionPathColor, 0.f, SDPG_World, SolutionPathThickness * 0.5f);
}

void AMazeActor::NotifyFinished()
{
	// Walls came down one by one as it was made; now it is finished, hunters must look at it again.
	UMazeLibrary::TellHuntersLevelChanged(this);
	ReceiveGenerationFinished(Grid);
	OnGenerationFinished.Broadcast(Grid);
}

FIntVector AMazeActor::MakeWallKey(FIntPoint Cell, EMazeDirection Side) const
{
	// A north wall is the south wall of the cell above, and an east wall is the west wall of the
	// cell to the right. Only walls on the outer edge keep their north/east name.
	if (Side == EMazeDirection::North && Cell.Y < Height - 1)
	{
		return FIntVector(Cell.X, Cell.Y + 1, (int32)EMazeDirection::South);
	}
	if (Side == EMazeDirection::East && Cell.X < Width - 1)
	{
		return FIntVector(Cell.X + 1, Cell.Y, (int32)EMazeDirection::West);
	}
	return FIntVector(Cell.X, Cell.Y, (int32)Side);
}

void AMazeActor::HideWallForStep(const FMazeStep& Step)
{
	const int32* InstanceIndex = WallInstanceLookup.Find(MakeWallKey(Step.From, Step.Direction));
	if (!InstanceIndex || !WallInstances || !WallInstances->IsValidInstance(*InstanceIndex))
	{
		return;
	}

	// Shrink the wall to almost nothing rather than removing it, because removing an instance
	// would renumber the others. The leftovers are cleared when playback finishes.
	FTransform InstanceTransform;
	WallInstances->GetInstanceTransform(*InstanceIndex, InstanceTransform, false);
	InstanceTransform.SetScale3D(FVector(0.001));
	WallInstances->UpdateInstanceTransform(*InstanceIndex, InstanceTransform, false, false, true);
}

void AMazeActor::ClearVisuals_Implementation()
{
	WallInstanceLookup.Reset();
	if (WallInstances)
	{
		WallInstances->ClearInstances();
	}
	if (FloorInstances)
	{
		FloorInstances->ClearInstances();
	}
}

void AMazeActor::BuildVisuals_Implementation(UMazeGrid* GridToShow)
{
	if (!GridToShow || !WallInstances || !FloorInstances)
	{
		return;
	}

	// Walls and corner posts share one instanced component, so thousands of pieces draw cheaply.
	WallInstances->SetStaticMesh(WallMesh);
	WallInstances->SetMaterial(0, WallMaterial ? WallMaterial.Get() : DefaultWallMaterial.Get());
	if (WallMesh)
	{
		const TArray<FMazeWallSegment> Segments = GridToShow->GetWallSegments(CellSize, WallThickness);
		const TArray<FVector> Posts = GridToShow->GetPostLocations(CellSize);

		TArray<FTransform> Transforms;
		Transforms.Reserve(Segments.Num() + Posts.Num());
		for (const FMazeWallSegment& Segment : Segments)
		{
			WallInstanceLookup.Add(MakeWallKey(Segment.Cell, Segment.Side), Transforms.Num());
			Transforms.Add(UMazeLibrary::GetWallTransform(Segment, WallMesh, WallThickness, WallHeight));
		}
		for (const FVector& Post : Posts)
		{
			Transforms.Add(UMazeLibrary::GetPostTransform(Post, WallMesh, WallThickness, WallHeight));
		}
		WallInstances->AddInstances(Transforms, false);
	}

	FloorInstances->SetStaticMesh(FloorMesh);
	FloorInstances->SetMaterial(0, FloorMaterial);
	if (FloorMesh)
	{
		TArray<FTransform> Transforms;
		Transforms.Reserve(GridToShow->GetNumCells());
		for (const FMazeCell& Cell : GridToShow->GetAllCells())
		{
			Transforms.Add(UMazeLibrary::GetFloorTileTransform(Cell.Coord, FloorMesh, CellSize));
		}
		FloorInstances->AddInstances(Transforms, false);
	}
}

FMazeBuildSettings AMazeActor::GetBuildSettings() const
{
	FMazeBuildSettings Settings;
	Settings.CellSize = CellSize;
	Settings.WallHeight = WallHeight;
	Settings.WallThickness = WallThickness;
	Settings.Seed = Seed;
	if (Algorithm)
	{
		Settings.AlgorithmName = Algorithm->GetName();
		Settings.AlgorithmName.RemoveFromEnd(TEXT("_C"));   // Blueprint classes carry a _C suffix.
	}
	return Settings;
}

bool AMazeActor::ExportToFile(const FString& FileName, FString& FullPath)
{
	if (!Grid)
	{
		GenerateMaze();
	}
	return UMazeLibrary::ExportMazeToFile(Grid, GetBuildSettings(), FileName, FullPath);
}

bool AMazeActor::LoadFromFile(const FString& FileName)
{
	FMazeBuildSettings Settings = GetBuildSettings();
	bool bSuccess = false;
	UMazeGrid* Loaded = UMazeLibrary::ImportMazeFromFile(this, FileName, Settings, bSuccess);
	if (!bSuccess || !Loaded)
	{
		return false;
	}

	CellSize = Settings.CellSize;
	WallHeight = Settings.WallHeight;
	WallThickness = Settings.WallThickness;
	Seed = Settings.Seed;

	// Stop the maze being regenerated from the seed, which would throw the loaded one away.
	bGenerateAutomatically = false;
	SetGrid(Loaded);
	return true;
}

#if WITH_EDITOR
void AMazeActor::BakeToLevel()
{
	if (!Grid)
	{
		GenerateMaze();
	}
	OnBakeRequested.Broadcast(this);
}
#endif

FTransform AMazeActor::GetPlayerStartTransform() const
{
	const FIntPoint Cell(FMath::Clamp(StartCell.X, 0, FMath::Max(Width, 1) - 1), FMath::Clamp(StartCell.Y, 0, FMath::Max(Height, 1) - 1));
	// 100 units up so a standard character capsule (88 half-height) starts just above the floor.
	const FVector Location = GetCellWorldLocation(Cell) + GetActorUpVector() * 100.f;
	return FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), Location);
}

FVector AMazeActor::GetCellWorldLocation(FIntPoint Cell) const
{
	return GetActorTransform().TransformPosition(UMazeGrid::CellToLocalLocation(Cell, CellSize));
}

bool AMazeActor::GetCellAtWorldLocation(FVector WorldLocation, FIntPoint& Cell) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	Cell = UMazeGrid::LocalLocationToCell(Local, CellSize);
	return Cell.X >= 0 && Cell.Y >= 0 && Cell.X < Width && Cell.Y < Height;
}

TArray<FVector> AMazeActor::GetSolutionPath() const
{
	TArray<FVector> Result;
	if (Grid)
	{
		for (const FIntPoint& Cell : Grid->FindPath(Grid->StartCell, Grid->EndCell))
		{
			Result.Add(GetCellWorldLocation(Cell));
		}
	}
	return Result;
}
