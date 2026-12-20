/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CollisionQueryParams.h"
#include "HunterTypes.h"
#include "UObject/ObjectKey.h"
#include "HunterGrid.generated.h"

/**
 * Knows where a character can walk, so hunters can find their way. There is one in every world: get it with
 * Get Hunter Grid.
 *
 * It needs nothing from the level. It looks at the level the way a character would: it traces down through each
 * square of a grid to find surfaces to stand on, checks a character fits there, and joins each one to the squares
 * around it that a character could step, walk or drop to. So it works the same in a Room Level, a Maze, or a level
 * you built yourself, and it finds stairs, slopes, ledges and holes in the floor without being told about them.
 *
 * It looks at the level a piece at a time, the first time something asks about that piece. If the level changes
 * (walls built or knocked down), call Rebuild so it looks again. Doors and anything else that moves are not part
 * of the grid: characters are left out, and so is anything tagged hunter_ignore or that has a function called
 * HunterCanPass.
 */
UCLASS()
class HUNTER_API UHunterGrid : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** How this grid looks at the level. Starts as the project's settings. Change it with Set Settings. */
	UFUNCTION(BlueprintPure, Category = "Hunter|Grid")
	const FHunterGridSettings& GetSettings() const { return Settings; }

	/** Use different settings in this world, then look at the level again. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Grid")
	void SetSettings(const FHunterGridSettings& NewSettings);

	/** Forget everything and look at the level again, a piece at a time as it is asked about. Call it after the level changes. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Grid")
	void Rebuild();

	/**
	 * The cell a place in the world is in: the square under it, and the highest surface there that is not more
	 * than a step above it. Works for a character's feet or its middle. If that square has nowhere to stand (right
	 * against a wall, say), the nearest square within two cells that has is used. False if there is none.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Grid")
	bool FindCell(FVector WorldLocation, FHunterCell& Cell);

	/** Where a cell is: the middle of its square, on the surface. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Grid")
	FVector GetCellLocation(const FHunterCell& Cell);

	/** True if a character can stand in this cell. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Grid")
	bool IsCellValid(const FHunterCell& Cell);

	/** The cells a character can get to in one move from this one, up to eight round it, and how. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Grid")
	TArray<FHunterLink> GetLinks(const FHunterCell& Cell);

	/** Every cell whose square is within Radius of a place, on every floor. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Grid")
	TArray<FHunterCell> GetCellsNear(FVector WorldLocation, float Radius);

	/** The square of the grid a place is over. */
	UFUNCTION(BlueprintPure, Category = "Hunter|Grid")
	FIntPoint GetColumnAt(FVector WorldLocation) const;

	/**
	 * Draw the grid round a place for a while: a dot on each cell (green, or blue where there is more grid below),
	 * a line for each way between cells (grey to walk, an orange arrow to drop). Cells higher than a character
	 * standing at the place are left out, so a roof or the floor above does not hide the rest. Only in development builds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Debug")
	void ShowGrid(FVector WorldLocation, float Radius = 800.f, float Seconds = 10.f);

	// ------------------------------------------------------------- Routes

	/**
	 * Plan a route with A* from one place to another, the way a hunter with these settings would. Returns true if
	 * it reaches the goal; if not, the route goes to the nearest place to the goal it found. Hunter is who is asking,
	 * so its own route is not counted for Flanking; it can be empty. Record Search keeps every cell A* looked at in
	 * the path's Searched list, for drawing.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Route", meta = (AdvancedDisplay = "Hunter,bRecordSearch"))
	bool FindPath(FVector From, FVector To, const FHunterRouteSettings& RouteSettings, FHunterPath& Path, UObject* Hunter = nullptr, bool bRecordSearch = false);

	/** Say this hunter is taking this route, so others with Flanking go another way. Replaces its last one. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Route")
	void ClaimRoute(UObject* Hunter, const FHunterPath& Path);

	/** This hunter is no longer taking any route. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Route")
	void ReleaseRoute(UObject* Hunter);

	/** Tell one hunter's routes to keep out of a square for a while: it found the way shut there. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Route")
	void BlockColumnFor(UObject* Hunter, FIntPoint Column, float Seconds = 15.f);

	/** True if this hunter's routes must keep out of this square for now. */
	bool IsBlockedFor(FIntPoint Column, const UObject* Hunter) const;

	/** How much the routes of hunters other than this one pass by a square: 0 not at all, 1 or more right through it. */
	float GetOthersRouteWeight(FIntPoint Column, const UObject* Hunter) const;

	/**
	 * Draw a route for a while: a line along it, a ball at each end (green at the start; red at the end, or
	 * orange if it does not reach the goal), and with Show Search a dot on each cell A* looked at (fill the path's
	 * Searched list first, with Record Search). Only in development builds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Debug")
	void ShowPath(const FHunterPath& Path, FLinearColor Color = FLinearColor(1.f, 0.9f, 0.1f), float Seconds = 10.f, bool bShowSearch = true);

	/** How many squares of the level have been looked at so far. For tests and curiosity. */
	UFUNCTION(BlueprintPure, Category = "Hunter|Grid")
	int32 GetNumColumnsLookedAt() const;

private:
	/** One surface a character can stand on. */
	struct FLayer
	{
		float Z = 0.f;
		FVector Normal = FVector::UpVector;
	};

	/** The surfaces in each square of one piece of the level, Chunk Size squares on a side. */
	struct FChunk
	{
		TArray<TArray<FLayer>> Columns;
	};

	static constexpr int32 ChunkSize = 16;

	const TArray<FLayer>& GetLayers(FIntPoint Column);
	FChunk& GetChunk(FIntPoint ChunkCoord);
	void LookAtColumn(FIntPoint Column, TArray<FLayer>& OutLayers);

	/** Gather what the grid leaves out: characters, tagged actors, doors. */
	void RefreshIgnored();
	bool IsIgnored(const AActor* Actor) const;

	FVector2D ColumnToWorld(FIntPoint Column) const;
	bool HasFooting(const FVector2D& Middle, float Z) const;
	bool HasHeadroom(const FVector& Feet) const;
	/** The surface under a point between two cells, if there is one within the heights given. */
	bool FindSurfaceBetween(const FVector2D& Point, float Low, float High, float& OutZ, FVector& OutNormal) const;
	void BuildLinks(const FHunterCell& Cell, TArray<FHunterLink>& OutLinks);
	bool TryLink(const FHunterCell& From, const FLayer& FromLayer, FIntPoint ToColumn, bool bDropOnly, FHunterLink& OutLink);

	FHunterGridSettings Settings;
	TMap<FIntPoint, FChunk> Chunks;
	TMap<FHunterCell, TArray<FHunterLink>> Links;
	/** For each hunter with a route, how much it passes by each square. */
	TMap<TObjectKey<UObject>, TMap<FIntPoint, float>> Claims;
	/** For each hunter, squares it must keep out of, and until when (world seconds). */
	TMap<TObjectKey<UObject>, TMap<FIntPoint, double>> Blocked;
	FCollisionQueryParams QueryParams;
	bool bIgnoredFresh = false;
	double IgnoredTime = -1.0;
};
