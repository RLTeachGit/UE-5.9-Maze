/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MazeMapWidget.generated.h"

class AMazeActor;
class UMazeGrid;
class URoomLayout;
class ARoomLevelActor;

UENUM(BlueprintType)
enum class EMazeMapCorner : uint8
{
	TopLeft,
	TopRight,
	BottomLeft,
	BottomRight,
	Centre
};

/**
 * An overhead map of a maze or a room level, drawn on screen.
 *
 * It shows the walls, the player (an arrow pointing the way they face), the start and end cells,
 * and any actor that has the tag "show_on_map".
 *
 * Quickest way to use it: call Add Maze Map To Viewport from BeginPlay.
 * Or use Create Widget with this class and then Add to Viewport, which lets you set the options first.
 * To restyle it, make a Widget Blueprint with Maze Map Widget as its parent class.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API UMazeMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Create a maze map and put it on screen.
	 * @param Maze  The maze to show. Leave empty to use the first maze found in the level.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze|Map", meta = (WorldContext = "WorldContextObject", DefaultToSelf = "WorldContextObject"))
	static UMazeMapWidget* AddMazeMapToViewport(UObject* WorldContextObject, AMazeActor* Maze = nullptr);

	/** The maze to show. Leave empty to use the first maze found in the level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<AMazeActor> Maze;

	/** A room level to show instead of a maze. Leave both empty to use the first maze or room level found in the level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<ARoomLevelActor> RoomLevel;

	/** Width and height of the map in screen units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map", meta = (ClampMin = "50.0", ExposeOnSpawn = "true"))
	float MapSize = 320.f;

	/** Which corner of the screen the map sits in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map", meta = (ExposeOnSpawn = "true"))
	EMazeMapCorner Corner = EMazeMapCorner::TopRight;

	/** Gap between the map and the edge of the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map", meta = (ClampMin = "0.0"))
	float Margin = 24.f;

	/**
	 * 0 shows the whole maze. Any other number zooms in to show that many cells across, centred on the player.
	 * Useful for big mazes, or to stop the map giving the whole route away.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map", meta = (ClampMin = "0.0", ExposeOnSpawn = "true"))
	float CellsVisible = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Markers")
	bool bShowPlayer = true;

	/** Mark the start cell with S and the end cell with E. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Markers")
	bool bShowStartAndEnd = true;

	/** Mark every actor that has the Map Tag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Markers")
	bool bShowTaggedActors = true;

	/** Actors with this tag (Details panel > Actor > Tags) are marked on the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Markers")
	FName MapTag = TEXT("show_on_map");

	/** Size of the markers in screen units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Markers", meta = (ClampMin = "2.0"))
	float MarkerSize = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor BackgroundColor = FLinearColor(0.f, 0.f, 0.f, 0.65f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor WallColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor PlayerColor = FLinearColor(0.1f, 0.8f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor StartColor = FLinearColor(0.1f, 0.9f, 0.2f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor EndColor = FLinearColor(1.f, 0.15f, 0.1f);

	/** Colour of the bars that mark stairs, in a level with more than one floor. Stairs coming up from the floor below are drawn fainter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor StairsColor = FLinearColor(0.35f, 0.8f, 1.f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor TaggedActorColor = FLinearColor(1.f, 0.85f, 0.1f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours", meta = (ClampMin = "0.5"))
	float WallThickness = 1.5f;

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** Where the layout comes from: a Maze Actor, a Room Level Actor, or the data left behind in a baked level. */
	struct FSource
	{
		/** One of these two is set. */
		const UMazeGrid* Grid = nullptr;
		const URoomLayout* Layout = nullptr;
		FTransform Transform;
		float CellSize = 400.f;
		/** Size of the layout in cells (or tiles), and where its start and end are. */
		FIntPoint Size = FIntPoint::ZeroValue;
		FIntPoint Start = FIntPoint::ZeroValue;
		FIntPoint End = FIntPoint::ZeroValue;
		/** Changes whenever the walls change. */
		int32 Revision = 0;
		/** Room levels only: walls are drawn as one line through the middle of the wall tiles. */
		bool bThinWalls = false;
		/** Room levels with more than one floor: the level, the floor being drawn, and the plan of the floor under it. */
		const URoomLayout* Below = nullptr;
		/** How far each floor is above the one below. */
		float FloorStep = 0.f;
		/** The floor a place in the world is on, going by its height. */
		int32 FloorAt(const FVector& WorldLocation) const
		{
			// A slab's thickness below a floor still counts as that floor.
			const double Up = Transform.InverseTransformPosition(WorldLocation).Z + 20.0;
			return FloorStep > 1.f ? FMath::Clamp(FMath::FloorToInt32(Up / FloorStep), 0, NumFloors - 1) : 0;
		}
		int32 Floor = 0;
		int32 NumFloors = 1;
		bool bStartHere = true;
		bool bEndHere = true;
	};
	bool FindSource(FSource& OutSource) const;

	/** Rebuild the list of wall lines if the layout has changed since it was last built. */
	void UpdateWallLines(const FSource& Source) const;
	void UpdateTaggedActors() const;

	// Cached between frames. Painting is const, so these are mutable.
	mutable TWeakObjectPtr<AActor> CachedSourceActor;
	mutable double NextSourceSearchTime = 0.0;
	mutable TWeakObjectPtr<const UObject> CachedGrid;
	mutable int32 CachedPassages = -1;
	mutable bool bCachedThinWalls = false;
	mutable FIntPoint CachedSize = FIntPoint::ZeroValue;
	/** Pairs of points in cell units: [0] to [1], [2] to [3], and so on. */
	mutable TArray<FVector2f> WallLines;
	mutable TArray<TWeakObjectPtr<AActor>> TaggedActors;
	mutable double NextTagSearchTime = 0.0;
};
