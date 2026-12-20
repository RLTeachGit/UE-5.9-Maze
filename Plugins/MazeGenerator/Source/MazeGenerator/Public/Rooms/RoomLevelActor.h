/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "Rooms/RoomTypes.h"
#include "RoomLevelActor.generated.h"

class URoomLayout;
class URoomFloorPlan;
class ARoomTeleporter;
class AMazePickup;
class AMazeEnemy;
class URoomLayoutGenerator;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UStaticMesh;
class UMaterialInterface;
class UMazeMapWidget;
class ACharacter;
class ARoomLevelActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRoomLevelGenerated, URoomLayout*, Layout);

#if WITH_EDITOR
/** Raised when Bake To Level is pressed on a Room Level actor. The editor module does the actual work. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnRoomLevelBakeRequested, ARoomLevelActor*);
#endif

/**
 * Drop this in a level to get a set of rooms joined by corridors, with a gap left wherever a door belongs.
 *
 * The level is made of square tiles, one metre across by default. Tile (0, 0) is centred on the actor,
 * the level grows along +X and +Y, and the top of the floor is at the actor's height.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API ARoomLevelActor : public AActor
{
	GENERATED_BODY()

public:
	ARoomLevelActor();

	// ------------------------------------------------------------ Settings

	/**
	 * A floor plan to build, instead of generating rooms. Leave empty for generated rooms.
	 * To make one, drag a .csv file saved from a spreadsheet into the Content Browser.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	TObjectPtr<URoomFloorPlan> FloorPlan;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1", ClampMax = "100", UIMax = "30"))
	int32 NumberOfRooms = 6;

	/** The smallest a room can be, in tiles (metres, unless Tile Size is changed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1", ClampMax = "100"))
	FIntPoint MinRoomSize = FIntPoint(5, 5);

	/** The largest a room can be, in tiles. Each room is a random size between the smallest and this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1", ClampMax = "100"))
	FIntPoint MaxRoomSize = FIntPoint(10, 10);

	/** The same seed always makes the same level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	int32 Seed = 12345;

	/** Width of the corridors, in tiles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1", ClampMax = "20", UIMax = "6"))
	int32 CorridorWidth = 2;

	/** Width of the doorways, in tiles. Never wider than the corridor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "1", ClampMax = "20", UIMax = "6"))
	int32 DoorWidth = 1;

	/** Corridors added on top of the ones needed to reach every room, so there is more than one route. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", meta = (ClampMin = "0", UIMax = "10"))
	int32 ExtraConnections = 0;

	/** Put a roof over the rooms and corridors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	bool bRoof = false;

	/**
	 * An actor to put in every doorway when the game starts, for example your own door Blueprint.
	 * It is placed in the middle of the doorway at floor level, with its forward (X) direction pointing out of the room.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	TSubclassOf<AActor> DoorClass;

	/**
	 * Stretch each door from Door Class to fill its doorway, however wide the doorway is. See Fit Door To Opening.
	 * Turn this off if your door Blueprint sizes itself.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	bool bFitDoorsToDoorways = true;

	/**
	 * What to put at P1, P2, P3 ... in a floor plan when the game starts. The first entry is P1.
	 * Each is placed in the middle of its tile at floor level.
	 * Only Maze Pickup and classes based on it are listed, which includes Maze Key.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	TArray<TSubclassOf<AMazePickup>> PickupClasses;

	/**
	 * What to put at E1, E2, E3 ... in a floor plan when the game starts. The first entry is E1.
	 * Each is placed in the middle of its tile, 100 units above the floor so a character does not start in it.
	 * Only Maze Enemy and classes based on it are listed.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	TArray<TSubclassOf<AMazeEnemy>> EnemyClasses;

	/**
	 * Where T1, T2, T3 ... in a floor plan take the player. The first entry is T1.
	 * Leave an entry empty (or the whole list) to find the level by name: a plan called level_1
	 * sends T2 to the Room Floor Plan called level_2 in the same folder, or else to a map called level_2.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	TArray<TObjectPtr<URoomFloorPlan>> TeleportFloorPlans;

	/**
	 * The start of the name of the level a teleporter looks for, before the number.
	 * Empty means the name of this level's Floor Plan (or of the map) with the number on its end taken off.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", AdvancedDisplay)
	FString TeleportLevelPrefix;

	/** Seconds after arriving before teleporters work again, so landing on one does not send the player straight on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", AdvancedDisplay, meta = (ClampMin = "0.0"))
	float TeleportCooldown = 1.f;

	/** What is put on each T tile when the game starts. Make a Blueprint child of Room Teleporter to change its look. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms", AdvancedDisplay)
	TSubclassOf<ARoomTeleporter> TeleporterClass;

	/** Decides where the rooms and corridors go. Blueprint classes based on Room Layout Generator appear here too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	TSubclassOf<URoomLayoutGenerator> Generator;

	/** Build the level whenever the actor is placed or a setting changes. Turn off to build it yourself by calling Generate Level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms")
	bool bGenerateAutomatically = true;

	// ---------------------------------------------------------- Floor plan

	/** Build the level from the Floor Plan Text below instead of generating one. A Floor Plan asset, if one is chosen above, wins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floor Plan")
	bool bUseFloorPlan = false;

	/** A .csv or .txt file to read with the Load Floor Plan File button. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floor Plan", meta = (FilePathFilter = "Floor plans (*.csv, *.txt)|*.csv;*.txt"))
	FFilePath FloorPlanFile;

	/**
	 * The floor plan: the contents of a .csv file, cells pasted from a spreadsheet, or plain text with one character per tile.
	 * # wall, . floor, : corridor floor, D doorway, W window, S start, X end, P1 P2 ... pickups, E1 E2 ... enemies.
	 * It is saved with the level, so the file is not needed again once it has been loaded.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floor Plan", meta = (MultiLine = "true"))
	FString FloorPlanText;

	/** What is wrong with the floor plan, if it could not be used. Empty when all is well. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Floor Plan")
	FString FloorPlanProblem;

	/** Read Floor Plan File into Floor Plan Text and build the level from it. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Rooms|Floor Plan")
	void LoadFloorPlanFile();

	/** Write this level's floor plan to Floor Plan File, or to Saved/Rooms in the project if no file is chosen. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Rooms|Floor Plan")
	void ExportFloorPlanFile();

	/**
	 * Build the level from a floor plan file.
	 * @param FileName  A name such as "MyPlan" loads Saved/Rooms/MyPlan.csv in the project. A full path loads exactly that file.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Floor Plan")
	bool LoadFloorPlan(const FString& FileName);

	/** Build the level from floor plan text. Returns false, and leaves the level alone, if the text cannot be used. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Floor Plan")
	bool BuildFromFloorPlanText(const FString& Text);

	/**
	 * Save this level's floor plan as a file that can be edited and loaded again: a spreadsheet (.csv),
	 * or plain text if the name ends in .txt (which leaves out pickups and enemies).
	 * @param FileName  A name such as "MyPlan" saves to Saved/Rooms/MyPlan.csv in the project. A full path saves exactly there.
	 * @param FullPath  Where the file was written.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Floor Plan")
	bool ExportFloorPlan(const FString& FileName, FString& FullPath);

	/** Turn a floor plan file name into the full path used by the load and export nodes. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floor Plan")
	static FString GetFloorPlanFilePath(const FString& FileName);

	// ---------------------------------------------------------------- Size

	/** Width of one tile. 100 is one metre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Size", meta = (ClampMin = "10.0"))
	float TileSize = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Size", meta = (ClampMin = "1.0"))
	float WallHeight = 300.f;

	/** Height of the doorways. The wall carries on above them. 0, or anything taller than the walls, leaves them open to the top. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Size", meta = (ClampMin = "0.0"))
	float DoorHeight = 220.f;

	/**
	 * How thick the walls are. A wall is still one whole tile in the plan, but it is built this thick
	 * through the middle of its tiles, so the rooms come out a little bigger than their tile count.
	 * Set it to the Tile Size for walls that fill their tiles.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Size", meta = (ClampMin = "1.0"))
	float WallThickness = 25.f;

	/** Height of the bottom of the window openings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Size", meta = (ClampMin = "0.0"))
	float WindowBottom = 100.f;

	/** Height of the top of the window openings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Size", meta = (ClampMin = "0.0"))
	float WindowTop = 220.f;

	/** Stop the player climbing out through the windows, with something invisible in each opening. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Size")
	bool bBlockWindows = true;

	// ---------------------------------------------------------------- Look

	/** Mesh used for the walls. It is stretched to fit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look")
	TObjectPtr<UStaticMesh> WallMesh;

	/** Mesh used for the floor and the roof. It is stretched to fit. Clear it to have no floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look")
	TObjectPtr<UStaticMesh> FloorMesh;

	/**
	 * Material for the walls. Leave empty for M_MazeWall, the plain grid that opens up between the camera and the
	 * player in a Maze Character's views from outside. A material of your own opens up too if it uses MF_MazeSeeThrough.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look")
	TObjectPtr<UMaterialInterface> WallMaterial;

	/** The wall material used when Wall Material is empty: M_MazeWall. */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> DefaultWallMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look")
	TObjectPtr<UMaterialInterface> FloorMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look")
	TObjectPtr<UMaterialInterface> RoofMaterial;

	/** With a roof on it is dark inside, so hang a light in every room and along the corridors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look", meta = (EditCondition = "bRoof"))
	bool bLightsUnderRoof = true;

	/** Brightness of each of those lights, in candelas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look", meta = (ClampMin = "0.0", EditCondition = "bRoof && bLightsUnderRoof"))
	float LightBrightness = 40.f;

	/** Colour of each of those lights. White by default; pick a warm or cool colour to suit the sky. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Look", meta = (HideAlphaChannel, EditCondition = "bRoof && bLightsUnderRoof"))
	FLinearColor LightColor = FLinearColor::White;

	// -------------------------------------------------------------- Player

	/**
	 * When the game starts, give the player a walking character standing on the start tile.
	 * A player that is already a Character (for example from your own game mode) is left alone.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Player")
	bool bUseMazeCharacter = true;

	/** The character the player is given. Change it to use your own character Blueprint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Player", meta = (EditCondition = "bUseMazeCharacter"))
	TSubclassOf<ACharacter> PlayerCharacterClass;

	/** Put a player into a walking character on the start tile now. Returns the new character, or nothing if the player already had one. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Player")
	ACharacter* GivePlayerMazeCharacter(APlayerController* Player);

	// ----------------------------------------------------------------- Map

	/** When the game starts, put an overhead map of this level on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Map")
	bool bShowMap = true;

	/** The map widget to use. Change it to a Widget Blueprint based on Maze Map Widget to restyle the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Map", meta = (EditCondition = "bShowMap"))
	TSubclassOf<UMazeMapWidget> MapWidgetClass;

	/** 0 shows the whole level on the map. Any other number zooms in to that many tiles across, centred on the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Map", meta = (ClampMin = "0.0", EditCondition = "bShowMap"))
	float MapTilesVisible = 0.f;

	UFUNCTION(BlueprintPure, Category = "Rooms|Map")
	UMazeMapWidget* GetMapWidget() const { return MapWidget; }

	/** Put this level's map on screen now (if it is not already there) and return it. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Map")
	UMazeMapWidget* ShowMap();

	// ------------------------------------------------------------- Markers

	/** Show a coloured pad and beacon on the start tile and the end tile. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rooms|Markers")
	bool bShowStartAndEndMarkers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Markers", meta = (EditCondition = "bShowStartAndEndMarkers"))
	FLinearColor StartMarkerColor = FLinearColor(0.1f, 0.9f, 0.2f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Markers", meta = (EditCondition = "bShowStartAndEndMarkers"))
	FLinearColor EndMarkerColor = FLinearColor(1.f, 0.15f, 0.1f);

	/** How tall the beacons are. Under a roof they stop at the ceiling. 0 leaves just the pads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Markers", meta = (ClampMin = "0.0", EditCondition = "bShowStartAndEndMarkers"))
	float MarkerBeaconHeight = 1000.f;

	/** The material the markers are drawn with. It needs a colour parameter called "Color". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Markers", AdvancedDisplay)
	TObjectPtr<UMaterialInterface> MarkerMaterial;

	UFUNCTION(BlueprintCallable, Category = "Rooms|Markers")
	void SetShowStartAndEndMarkers(bool bShow);

	// ---------------------------------------------------------- Generation

	/** Build the level again from the current settings. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Rooms")
	void GenerateLevel();

	/** Pick a new random seed and build a new level. Switches Use Floor Plan off. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Rooms")
	void RandomizeSeed();

	/** The plan of the level. Empty until a level has been generated or loaded. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	URoomLayout* GetLayout() const { return Layout; }

	/** Show a layout you built yourself. Call Finish Layout on it first. */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	void SetLayout(URoomLayout* NewLayout);

	/** The settings a generator is given. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	FRoomGenerationSettings GetGenerationSettings() const;

#if WITH_EDITOR
	/** Editor only: save this level as a new level made of ordinary static meshes, with doorway markers, a Player Start and lighting. */
	UFUNCTION(CallInEditor, Category = "Rooms")
	void BakeToLevel();

	static FOnRoomLevelBakeRequested OnBakeRequested;
#endif

	// -------------------------------------------------------------- Floors
	/** Put a low rail round the opening at the top of each flight of stairs, so nobody walks off the edge. Holes drawn with O get none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floors")
	bool bStairRails = true;

	/** How tall the rails are. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floors", meta = (ClampMin = "10.0", EditCondition = "bStairRails"))
	float StairRailHeight = 100.f;

	/** About how tall each step is drawn. The stairs are smooth to walk on whatever this is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rooms|Floors", meta = (ClampMin = "5.0", ClampMax = "100.0"))
	float StepHeight = 20.f;

	/** The steepest stairs a standard character can walk up, in degrees. Steeper ones are reported in Floor Plan Problem. */
	static constexpr float SteepestStairs = 44.f;

	/**
	 * How many floors the level has. A floor plan with a row that says FLOOR has more than one: what is drawn
	 * under that row is built on top of what is drawn above it. Doorways, windows, pickups and enemies are
	 * numbered through every floor, the ground floor's first.
	 */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	int32 GetNumFloors() const;

	/** How far a floor is above the ground floor: 0 for the ground floor (floor 0), one wall and one slab higher for each floor after it. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	float GetFloorHeight(int32 Floor) const;

	/** World location of the centre of a tile on a given floor, at that floor's level. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	FVector GetFloorTileWorldLocation(int32 Floor, FIntPoint Tile) const;

	/** The floor a world location is on, going by its height. 0 is the ground floor. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	int32 GetFloorAtWorldLocation(FVector WorldLocation) const;

	/** The floor a doorway is on. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	int32 GetDoorwayFloor(int32 DoorwayIndex) const;

	/** The floor a pickup, enemy or teleporter is marked on. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	int32 GetSpawnPointFloor(int32 SpawnPointIndex) const;

	/**
	 * The pieces of one flight of stairs, placed as if the floor it starts on were at height 0.
	 * Steps are the blocks you see. Blockers are what you walk on and cannot walk through: a slope, and solid blocks under it.
	 * @param Rise  How far up the next floor is.
	 */
	static void MakeStairPieces(const FRoomStairs& Flight, float TileSize, float Rise, float StepHeight, const UStaticMesh* Mesh, TArray<FTransform>& OutSteps, TArray<FTransform>& OutBlockers);

	/** The rails round the opening a flight of stairs comes up through, placed as if the floor they stand on were at height 0. */
	static void MakeStairRails(const FRoomStairs& Flight, const URoomLayout* Above, float TileSize, float RailHeight, const UStaticMesh* Mesh, TArray<FTransform>& OutRails);

	/**
	 * The component that holds one floor's share of a kind of part. Give it one of the ground floor's components
	 * (the walls, say) and a floor: floor 0 gives that component back, and a floor above gives that floor's own one.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Floors")
	UInstancedStaticMeshComponent* GetFloorParts(UInstancedStaticMeshComponent* GroundFloorParts, int32 Floor);

	/** The walls, slabs, steps and rails of every floor above the ground floor. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Floors")
	TArray<UInstancedStaticMeshComponent*> GetUpperFloorParts() const { return TArray<UInstancedStaticMeshComponent*>(UpperFloorParts); }

	// ------------------------------------------------------------- Queries

	/** Where a player should spawn: standing on the start tile. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	FTransform GetPlayerStartTransform() const;

	/** World location of the centre of a tile, at floor level. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	FVector GetTileWorldLocation(FIntPoint Tile) const;

	/** The tile under a world location. Returns false if the location is outside the level. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool GetTileAtWorldLocation(FVector WorldLocation, FIntPoint& Tile) const;

	/** World location of the middle of a room's floor. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	FVector GetRoomWorldLocation(int32 RoomId) const;

	/** The number of the room at a world location, or -1 if it is in a corridor, a doorway or outside. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	int32 GetRoomAtWorldLocation(FVector WorldLocation) const;

	// --------------------------------------------------------------- Doors

	/** Every doorway in the level. Use Get Doorway Transform to find where one is in the world. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Doors")
	TArray<FRoomDoorway> GetDoorways() const;

	UFUNCTION(BlueprintPure, Category = "Rooms|Doors")
	int32 GetNumDoorways() const;

	/** Middle of a doorway at floor level, facing out of the room. This is where a door actor should be spawned. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Doors")
	FTransform GetDoorwayTransform(int32 DoorwayIndex) const;

	/** Size of a doorway's opening: X is the thickness of the wall, Y the width and Z the height. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Doors")
	FVector GetDoorwaySize(int32 DoorwayIndex) const;

	/**
	 * Stretches and moves a door so its meshes exactly fill an opening: as wide as the doorway, as tall as the
	 * doorway, standing on the floor in the middle of the wall. Opening Size is what Get Doorway Size returns
	 * (X the thickness of the wall, Y the width, Z the height). A door thicker than the wall is thinned to fit;
	 * a thinner one is left as thin as it is.
	 *
	 * If the door has a component called Visuals (every Maze Lock does), the meshes hanging on it are stretched and
	 * nothing else, so the touch area keeps its size. Without one, the meshes hanging on the root are stretched.
	 * Each mesh is stretched by itself, so it can still swing on a hinge afterwards without being pulled out of shape.
	 * A Maze Door is not stretched: it lays itself out again at the new size, so its handle and frame keep their shape.
	 * Returns false if the door has no mesh to measure.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Doors")
	static bool FitDoorToOpening(AActor* Door, FVector OpeningSize);

	/** Remove any doors made from Door Class and make them again. This happens by itself when the game starts. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Doors")
	void SpawnDoors();

	/** The actors made from Door Class, in the same order as Get Doorways. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Doors")
	TArray<AActor*> GetSpawnedDoors() const;

	// ---------------------------------------------------------- Windows

	/** Every window in the level. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Windows")
	TArray<FRoomDoorway> GetWindows() const;

	/** Middle of a window's wall at floor level, facing out of the room. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Windows")
	FTransform GetWindowTransform(int32 WindowIndex) const;

	// ------------------------------------------------ Pickups and enemies

	/** The places marked P1, P2, ... and E1, E2, ... in the floor plan. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Spawning")
	TArray<FRoomSpawnPoint> GetSpawnPoints() const;

	/** World location of a spawn point, at floor level. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Spawning")
	FVector GetSpawnPointWorldLocation(int32 SpawnPointIndex) const;

	/** Remove the pickups and enemies made from the floor plan and make them again. This happens by itself when the game starts. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Spawning")
	void SpawnPickupsAndEnemies();

	/** The pickups and enemies made from the floor plan that still exist. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Spawning")
	TArray<AActor*> GetSpawnedPickupsAndEnemies() const;

	// ------------------------------------------------------------ Teleport

	/**
	 * Go to level Number, the way a T tile does: build its floor plan here and put the players at its start,
	 * or open the map of that name if there is no such floor plan. The change happens on the next frame.
	 * @return false if no level with that number could be found.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Teleport")
	bool TeleportToLevel(int32 Number);

	/** Build a different floor plan here, now, and put the players at its start. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Teleport")
	void GoToFloorPlan(URoomFloorPlan* NewFloorPlan);

	/** Move every player to the start tile. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Teleport")
	void MovePlayersToStart();

	/**
	 * Show a layout this level has shown before, or a floor plan, by the name in its tracker_area: tag, without
	 * moving the players or changing which floor plan is in use. This is for replaying a run: the Player Tracker
	 * plugin calls it by name as its ghost goes from one floor plan to the next. Doors, pickups, enemies and
	 * teleporters are put aside while it is in use, and come back exactly as they were when it is called with an
	 * empty name, which also puts the level back.
	 * @return false if no layout or floor plan of that name is known.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Teleport")
	bool ShowTrackerArea(const FString& Area);

	/** True between Show Tracker Area with a name and Show Tracker Area with none. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Teleport")
	bool IsShowingTrackerArea() const { return bShowingTrackerArea; }

	/** The name of the level T-Number goes to, such as level_2. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Teleport")
	FString GetTeleportLevelName(int32 Number) const;

	/** The floor plan T-Number goes to, or nothing if it goes to a map or nowhere. */
	UFUNCTION(BlueprintPure, Category = "Rooms|Teleport")
	URoomFloorPlan* FindTeleportFloorPlan(int32 Number) const;

	/** Open the map with this name, wherever it is in the project. @return false if there is no such map. */
	UFUNCTION(BlueprintCallable, Category = "Rooms|Teleport", meta = (WorldContext = "WorldContextObject"))
	static bool OpenMapNamed(const UObject* WorldContextObject, const FString& MapName);

	/** "level_12" gives "level_". */
	static FString RemoveNumberFromEnd(const FString& Name);
	/** The name of the map being played, without the prefix Unreal adds when playing in the editor. */
	static FString GetCurrentMapName(const UObject* WorldContextObject);

	/** Fires after a teleporter has changed the floor plan and the players are at the new start. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Rooms|Teleport", meta = (DisplayName = "Teleported"))
	void ReceiveTeleported(URoomFloorPlan* NewFloorPlan);

	// ------------------------------------------------------------- Visuals

	/**
	 * Builds the walls, floor and roof for a layout. Override this in a Blueprint to build your own look
	 * (and do not call the parent function if you want to replace the default one completely).
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Rooms")
	void BuildVisuals(URoomLayout* LayoutToShow);
	virtual void BuildVisuals_Implementation(URoomLayout* LayoutToShow);

	/** Removes the default walls, floor, roof and lights. Override to also remove anything your Build Visuals made. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Rooms")
	void ClearVisuals();
	virtual void ClearVisuals_Implementation();

	// -------------------------------------------------------------- Events

	/** Fires when a level is ready: after Generate Level, a floor plan is loaded, or Set Layout. */
	UPROPERTY(BlueprintAssignable, Category = "Rooms")
	FOnRoomLevelGenerated OnLevelGenerated;

	/** Blueprint event version of On Level Generated, for Blueprint classes based on Room Level Actor. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Rooms", meta = (DisplayName = "Level Generated"))
	void ReceiveLevelGenerated(URoomLayout* FinishedLayout);

	/** Fires for each door made from Door Class, so it can be set up (given a Key ID, for example). */
	UFUNCTION(BlueprintImplementableEvent, Category = "Rooms|Doors", meta = (DisplayName = "Door Spawned"))
	void ReceiveDoorSpawned(AActor* Door, int32 DoorwayIndex, const FRoomDoorway& Doorway);

	/** Fires for each pickup made from a P tile in the floor plan. Number is 1 for P1, 2 for P2 and so on. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Rooms|Spawning", meta = (DisplayName = "Pickup Spawned"))
	void ReceivePickupSpawned(AActor* Pickup, int32 Number, FIntPoint Tile);

	/** Fires for each enemy made from an E tile in the floor plan. Number is 1 for E1, 2 for E2 and so on. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Rooms|Spawning", meta = (DisplayName = "Enemy Spawned"))
	void ReceiveEnemySpawned(AActor* Enemy, int32 Number, FIntPoint Tile);

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Walls, and the pieces of wall above the doorways. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UInstancedStaticMeshComponent> WallInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UInstancedStaticMeshComponent> FloorInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UInstancedStaticMeshComponent> RoofInstances;

	/** Invisible pieces that fill the window openings so the player cannot climb through. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UInstancedStaticMeshComponent> WindowBlockers;

	/**
	 * The walls, slabs, steps and rails of the floors above the ground floor: a set for each floor, raised to that
	 * floor's height, named like WallInstances_Floor2. They carry the tag hide_above_in_playback, so the Player
	 * Tracker plugin can hide the floors above the ghost when it plays a run back from overhead.
	 */
	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> UpperFloorParts;

	/** The steps of every flight of stairs. Only for show: what you walk on is in Stair Blockers. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms")
	TObjectPtr<UInstancedStaticMeshComponent> StairInstances;

	/** Never drawn: the smooth slope you walk up on each flight of stairs, and the solid block underneath it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms")
	TObjectPtr<UInstancedStaticMeshComponent> StairBlockers;

	/** The rails round the opening at the top of each flight of stairs. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms")
	TObjectPtr<UInstancedStaticMeshComponent> RailInstances;

	/** Yellow discs that show where pickups will appear. Editor only: hidden when the game runs. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UInstancedStaticMeshComponent> PickupMarkers;

	/** Orange posts that show where enemies will appear. Editor only: hidden when the game runs. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UInstancedStaticMeshComponent> EnemyMarkers;

	/** Blue discs that show where teleporters will appear. Editor only: hidden when the game runs. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UInstancedStaticMeshComponent> TeleportMarkers;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UStaticMeshComponent> StartMarkerPad;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UStaticMeshComponent> StartMarkerBeacon;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UStaticMeshComponent> EndMarkerPad;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rooms|Components")
	TObjectPtr<UStaticMeshComponent> EndMarkerBeacon;

private:
	/** Make the layout from the floor plan or the generator, without touching the visuals. */
	void BuildLayoutData();
	void ShowLayout();
	void UpdateMarkers();
	void RemoveLights();
	void RemoveDoors();
public:
	/** The wall thickness actually used: never more than a tile. */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	float GetWallThickness() const;

	/** Are the walls thinner than their tiles? */
	UFUNCTION(BlueprintPure, Category = "Rooms")
	bool HasThinWalls() const;
protected:
	void RemovePickupsAndEnemies();
	/** The floor plan to build from, or empty if rooms should be generated. */
	FString GetFloorPlanSource() const;

	/** A number that changes whenever a setting that affects the layout changes. */
	uint32 GetLayoutSettingsHash() const;

	void GivePlayersMazeCharacters();
	int32 PlayerSwapAttemptsLeft = 0;
	FTimerHandle PlayerSwapTimer;

	UPROPERTY(Transient)
	TObjectPtr<URoomLayout> Layout;

	UPROPERTY(Transient)
	TObjectPtr<UMazeMapWidget> MapWidget;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> RoofLights;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedDoors;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> SpawnedPickupsAndEnemies;

	/** The floor plan a teleporter has asked for, built on the next frame. */
	UPROPERTY(Transient)
	TObjectPtr<URoomFloorPlan> PendingTeleportPlan;
	bool bTeleportPending = false;

	// Replaying a run through layouts this level has shown.
	URoomFloorPlan* FindFloorPlanNamed(const FString& Name) const;
	FString GetAreaName() const;
	/** A copy of every layout shown in this game, by its area name. */
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<URoomLayout>> SeenAreas;
	/** What was in the level before the replay began. */
	UPROPERTY(Transient)
	TObjectPtr<URoomLayout> LayoutBeforeReplay;
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> PutAside;
	TArray<uint8> PutAsideState;
	int32 PutAsideDoors = 0;
	FString AreaBeforeReplay;
	/** When set, the layout showing is called this rather than named from the settings. */
	FString AreaOverride;
	bool bShowingTrackerArea = false;
	double LastTeleportTime = -100.0;

	/** The settings the current layout was made from, so moving the actor does not rebuild it. */
	uint32 LayoutSettingsHash = 0;
	bool bLayoutFromSettings = false;
};
