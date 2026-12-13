/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MazeGameMode.generated.h"

/**
 * Game mode for playing a maze: the player is a Maze Character and starts in the maze's start cell.
 * Choose it in World Settings > Game Mode Override.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMazeGameMode();

	/**
	 * Start the player in the start cell of the first Maze Actor (or Room Level Actor) in the level.
	 * If the level has neither (for example a baked level), the Player Start is used as normal.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze")
	bool bSpawnPlayerAtMazeStart = true;

	virtual void RestartPlayer(AController* NewPlayer) override;
};
