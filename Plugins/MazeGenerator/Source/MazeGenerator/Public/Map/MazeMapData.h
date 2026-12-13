#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "MazeMapData.generated.h"

class UMazeGrid;

/**
 * Holds the layout of a maze that has been baked into a level, so the Maze Map widget can still draw it.
 * The maze's cell (0, 0) is centred on this actor. Moving walls by hand does not update this data.
 */
UCLASS()
class MAZEGENERATOR_API AMazeMapData : public AInfo
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Instanced, Category = "Maze")
	TObjectPtr<UMazeGrid> Grid;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze")
	float CellSize = 400.f;

	/** Store a copy of a grid in this actor. */
	void SetMaze(const UMazeGrid* Source, float InCellSize);
};
