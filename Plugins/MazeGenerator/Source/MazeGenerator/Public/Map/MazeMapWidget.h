#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MazeMapWidget.generated.h"

class AMazeActor;
class UMazeGrid;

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
 * An overhead map of a maze, drawn on screen.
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours")
	FLinearColor TaggedActorColor = FLinearColor(1.f, 0.85f, 0.1f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Map|Colours", meta = (ClampMin = "0.5"))
	float WallThickness = 1.5f;

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** Where the maze layout comes from: a Maze Actor, or the data left behind in a baked level. */
	struct FSource
	{
		const UMazeGrid* Grid = nullptr;
		FTransform Transform;
		float CellSize = 400.f;
	};
	bool FindSource(FSource& OutSource) const;

	/** Rebuild the list of wall lines if the maze has changed since it was last built. */
	void UpdateWallLines(const UMazeGrid* Grid) const;
	void UpdateTaggedActors() const;

	// Cached between frames. Painting is const, so these are mutable.
	mutable TWeakObjectPtr<AActor> CachedSourceActor;
	mutable double NextSourceSearchTime = 0.0;
	mutable TWeakObjectPtr<const UMazeGrid> CachedGrid;
	mutable int32 CachedPassages = -1;
	mutable FIntPoint CachedSize = FIntPoint::ZeroValue;
	/** Pairs of points in cell units: [0] to [1], [2] to [3], and so on. */
	mutable TArray<FVector2f> WallLines;
	mutable TArray<TWeakObjectPtr<AActor>> TaggedActors;
	mutable double NextTagSearchTime = 0.0;
};
