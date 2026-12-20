/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Maze/MazeTypes.h"
#include "MazeActor.generated.h"

class UMazeGrid;
class UMazeAlgorithm;
class UInstancedStaticMeshComponent;
class ULineBatchComponent;
class UStaticMesh;
class UMaterialInterface;
class AMazeActor;
class ACharacter;
class UMazeMapWidget;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeStepCarved, const FMazeStep&, Step, int32, StepIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMazeGenerationFinished, UMazeGrid*, Grid);

#if WITH_EDITOR
/** Raised when Bake To Level is pressed on a Maze actor. The editor module does the actual work. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnMazeBakeRequested, AMazeActor*);
#endif

/**
 * Drop this in a level to get a maze.
 * Cell (0, 0) is centred on the actor, the maze grows along +X and +Y, and the floor's top surface is at the actor's height.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeActor : public AActor
{
	GENERATED_BODY()

public:
	AMazeActor();

	// ------------------------------------------------------------ Settings

	/** Number of cells along X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze", meta = (ClampMin = "1", ClampMax = "1000", UIMax = "100"))
	int32 Width = 10;

	/** Number of cells along Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze", meta = (ClampMin = "1", ClampMax = "1000", UIMax = "100"))
	int32 Height = 10;

	/** The same seed always makes the same maze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	int32 Seed = 12345;

	/** How the maze is carved. Blueprint classes based on Maze Algorithm appear here too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	TSubclassOf<UMazeAlgorithm> Algorithm;

	/** Where the player enters the maze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint StartCell = FIntPoint(0, 0);

	/** The goal of the maze. Any value outside the grid is moved to the nearest cell, so the default is the far corner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	FIntPoint EndCell = FIntPoint(100000, 100000);

	/** Build the maze whenever the actor is placed or a setting changes. Turn off to build it yourself by calling Generate Maze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	bool bGenerateAutomatically = true;

	/** Distance between the centres of neighbouring cells. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Size", meta = (ClampMin = "10.0"))
	float CellSize = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Size", meta = (ClampMin = "1.0"))
	float WallHeight = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Size", meta = (ClampMin = "1.0"))
	float WallThickness = 40.f;

	/** Mesh used for walls and corner posts. It is stretched to fit, with its length along X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Look")
	TObjectPtr<UStaticMesh> WallMesh;

	/** Mesh used for each cell's floor tile. It is stretched to fit. Clear it to have no floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Look")
	TObjectPtr<UStaticMesh> FloorMesh;

	/**
	 * Material for the walls. Leave empty for M_MazeWall, the plain grid that opens up between the camera and the
	 * player in a Maze Character's views from outside. A material of your own opens up too if it uses MF_MazeSeeThrough.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Look")
	TObjectPtr<UMaterialInterface> WallMaterial;

	/** The wall material used when Wall Material is empty: M_MazeWall. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> DefaultWallMaterial;

	/** Optional material for the floor. Leave empty to use the mesh's own material. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Look")
	TObjectPtr<UMaterialInterface> FloorMaterial;

	// -------------------------------------------------------------- Player

	/**
	 * When the game starts, give the player a walking character standing in the start cell.
	 * This replaces Unreal's default flying camera, which can fly straight over the walls.
	 * A player that is already a Character (for example from your own game mode) is left alone.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Player")
	bool bUseMazeCharacter = true;

	/** The character the player is given. Change it to use your own character Blueprint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Player", meta = (EditCondition = "bUseMazeCharacter"))
	TSubclassOf<ACharacter> PlayerCharacterClass;

	/** Put a player into a walking character in the start cell now. Returns the new character, or nothing if the player already had one. */
	UFUNCTION(BlueprintCallable, Category = "Maze|Player")
	ACharacter* GivePlayerMazeCharacter(APlayerController* Player);

	// ----------------------------------------------------------------- Map

	/** When the game starts, put an overhead map of this maze on screen. Turn off to add the map yourself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Map")
	bool bShowMap = true;

	/** The map widget to use. Change it to a Widget Blueprint based on Maze Map Widget to restyle the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Map", meta = (EditCondition = "bShowMap"))
	TSubclassOf<UMazeMapWidget> MapWidgetClass;

	/** 0 shows the whole maze on the map. Any other number zooms in to that many cells across, centred on the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Map", meta = (ClampMin = "0.0", EditCondition = "bShowMap"))
	float MapCellsVisible = 0.f;

	/** The map this maze put on screen, if any. Use it to change the map's options or remove it. */
	UFUNCTION(BlueprintPure, Category = "Maze|Map")
	UMazeMapWidget* GetMapWidget() const { return MapWidget; }

	/** Put this maze's map on screen now (if it is not already there) and return it. */
	UFUNCTION(BlueprintCallable, Category = "Maze|Map")
	UMazeMapWidget* ShowMap();

	// ------------------------------------------------------------- Markers

	/** Show a coloured pad and beacon in the start cell and the end cell. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Maze|Markers")
	bool bShowStartAndEndMarkers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Markers", meta = (EditCondition = "bShowStartAndEndMarkers"))
	FLinearColor StartMarkerColor = FLinearColor(0.1f, 0.9f, 0.2f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Markers", meta = (EditCondition = "bShowStartAndEndMarkers"))
	FLinearColor EndMarkerColor = FLinearColor(1.f, 0.15f, 0.1f);

	/** How tall the beacons are. Taller than the walls lets players see them from a distance; 0 leaves just the pads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Markers", meta = (ClampMin = "0.0", EditCondition = "bShowStartAndEndMarkers"))
	float MarkerBeaconHeight = 1000.f;

	/** The material the markers are drawn with. It needs a colour parameter called "Color". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Markers", AdvancedDisplay)
	TObjectPtr<UMaterialInterface> MarkerMaterial;

	/** Turn the start and end markers on or off while the game is running. */
	UFUNCTION(BlueprintCallable, Category = "Maze|Markers")
	void SetShowStartAndEndMarkers(bool bShow);

	// --------------------------------------------------------------- Debug

	/** Draw a line along the shortest route from the start cell to the end cell, in the editor and in game. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Maze|Debug")
	bool bShowSolutionPath = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Debug")
	FLinearColor SolutionPathColor = FLinearColor(0.f, 1.f, 0.2f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze|Debug", meta = (ClampMin = "0.0"))
	float SolutionPathThickness = 12.f;

	/** Turn the solution path line on or off while the game is running. */
	UFUNCTION(BlueprintCallable, Category = "Maze|Debug")
	void SetShowSolutionPath(bool bShow);

	// ---------------------------------------------------------- Generation

	/** Make a new maze from the current settings and show it straight away. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Maze")
	void GenerateMaze();

	/** Pick a new random seed and make a new maze. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Maze")
	void RandomizeSeed();

	/**
	 * Make a new maze and show it being carved one step at a time.
	 * On Step Carved fires for each step and On Generation Finished fires at the end.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	void PlayGeneration(float StepsPerSecond = 20.f);

	/** Stop a Play Generation that is in progress and show the finished maze. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	void FinishGenerationNow();

	UFUNCTION(BlueprintPure, Category = "Maze")
	bool IsPlayingGeneration() const { return bPlaying; }

	/** The grid currently on screen: the partly carved maze during Play Generation, otherwise the finished maze. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	UMazeGrid* GetDisplayedGrid() const { return (bPlaying && PlaybackGrid) ? PlaybackGrid : Grid; }

	/** Where a player should spawn: standing in the start cell. Works before the maze has been generated. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	FTransform GetPlayerStartTransform() const;

	/** The maze data. Empty until a maze has been generated or loaded. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	UMazeGrid* GetGrid() const { return Grid; }

	/** Show a grid you built or loaded yourself. The actor's Width and Height are updated to match. */
	UFUNCTION(BlueprintCallable, Category = "Maze")
	void SetGrid(UMazeGrid* NewGrid);

	// --------------------------------------------------------------- Files

	/** Save this maze to a JSON file. A plain name such as "MyMaze" goes in the project's Saved/Mazes folder. */
	UFUNCTION(BlueprintCallable, Category = "Maze|File")
	bool ExportToFile(const FString& FileName, FString& FullPath);

	/** Replace this maze with one loaded from a JSON file, including its sizes. */
	UFUNCTION(BlueprintCallable, Category = "Maze|File")
	bool LoadFromFile(const FString& FileName);

	/** The sizes, seed and algorithm name of this maze, as stored in a maze file. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	FMazeBuildSettings GetBuildSettings() const;

#if WITH_EDITOR
	/** Editor only: save this maze as a new level made of ordinary static meshes, with a Player Start and lighting. */
	UFUNCTION(CallInEditor, Category = "Maze")
	void BakeToLevel();

	static FOnMazeBakeRequested OnBakeRequested;
#endif

	// ------------------------------------------------------------- Queries

	/** World location of the centre of a cell, at floor level. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	FVector GetCellWorldLocation(FIntPoint Cell) const;

	/** The cell under a world location. Returns false if the location is outside the maze. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	bool GetCellAtWorldLocation(FVector WorldLocation, FIntPoint& Cell) const;

	/** World locations of the cell centres along the shortest route from the start cell to the end cell. */
	UFUNCTION(BlueprintPure, Category = "Maze")
	TArray<FVector> GetSolutionPath() const;

	// ------------------------------------------------------------- Visuals

	/**
	 * Builds the walls and floor for a grid. Override this in a Blueprint to build your own look
	 * (and do not call the parent function if you want to replace the default walls completely).
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Maze")
	void BuildVisuals(UMazeGrid* GridToShow);
	virtual void BuildVisuals_Implementation(UMazeGrid* GridToShow);

	/** Removes the default walls and floor. Override to also remove anything your Build Visuals made. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Maze")
	void ClearVisuals();
	virtual void ClearVisuals_Implementation();

	// -------------------------------------------------------------- Events

	/** Fires for each carve while Play Generation is running. */
	UPROPERTY(BlueprintAssignable, Category = "Maze")
	FOnMazeStepCarved OnStepCarved;

	/** Fires when a maze is ready: after Generate Maze, Load From File, Set Grid, or the end of Play Generation. */
	UPROPERTY(BlueprintAssignable, Category = "Maze")
	FOnMazeGenerationFinished OnGenerationFinished;

	/** Blueprint event version of On Step Carved, for Blueprint classes based on Maze Actor. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Maze", meta = (DisplayName = "Step Carved"))
	void ReceiveStepCarved(const FMazeStep& Step, int32 StepIndex);

	/** Blueprint event version of On Generation Finished, for Blueprint classes based on Maze Actor. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Maze", meta = (DisplayName = "Generation Finished"))
	void ReceiveGenerationFinished(UMazeGrid* FinishedGrid);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Walls and corner posts. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<UInstancedStaticMeshComponent> WallInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<UInstancedStaticMeshComponent> FloorInstances;

	/** Holds the solution path line. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<ULineBatchComponent> DebugLines;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<UStaticMeshComponent> StartMarkerPad;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<UStaticMeshComponent> StartMarkerBeacon;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<UStaticMeshComponent> EndMarkerPad;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze|Components")
	TObjectPtr<UStaticMeshComponent> EndMarkerBeacon;

private:
	/** Move, recolour or hide the start and end markers to match the settings. */
	void UpdateMarkers();

	/** Swap every flying player for a character. Tries again shortly if a player has no pawn yet. */
	void GivePlayersMazeCharacters();
	int32 PlayerSwapAttemptsLeft = 0;
	FTimerHandle PlayerSwapTimer;

	/** Redraw or remove the solution path line to match Show Solution Path. */
	void UpdateSolutionPathLine();

	/** Make a new grid and run the algorithm on it, without touching the visuals. */
	void GenerateGridData();
	void ShowGrid(UMazeGrid* GridToShow);
	void NotifyFinished();
	void HideWallForStep(const FMazeStep& Step);

	/** Each wall between two cells has two names (one from each side). This picks one of them. */
	FIntVector MakeWallKey(FIntPoint Cell, EMazeDirection Side) const;

	UPROPERTY(Transient)
	TObjectPtr<UMazeGrid> Grid;

	UPROPERTY(Transient)
	TObjectPtr<UMazeMapWidget> MapWidget;

	/** The partly carved maze shown while Play Generation is running. */
	UPROPERTY(Transient)
	TObjectPtr<UMazeGrid> PlaybackGrid;

	/** Wall key -> instance index in WallInstances, used to hide walls during Play Generation. */
	TMap<FIntVector, int32> WallInstanceLookup;

	bool bPlaying = false;
	int32 PlaybackIndex = 0;
	float PlaybackRate = 20.f;
	float PlaybackAccumulator = 0.f;
};
