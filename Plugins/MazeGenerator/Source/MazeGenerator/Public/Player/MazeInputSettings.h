/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "MazeInputSettings.generated.h"

/** How the Maze Character's view answers the mouse and a gamepad or joystick. */
/** How the game is seen. Every view uses the same character, keys and health; only the camera and how it walks change. */
UENUM(BlueprintType)
enum class EMazeView : uint8
{
	/** Through the player's eyes. The mouse looks around. */
	FirstPerson UMETA(DisplayName = "First Person"),
	/** From behind the player. The mouse swings the camera round; the player turns to the way it walks. */
	ThirdPerson UMETA(DisplayName = "Third Person"),
	/** Straight down from above. W walks up the screen; Q and E turn the view. */
	TopDown UMETA(DisplayName = "Top Down"),
	/** From above and to one side, at an angle. W walks up the screen; Q and E turn the view. */
	Isometric UMETA(DisplayName = "Isometric"),
};

USTRUCT(BlueprintType)
struct MAZEGENERATOR_API FMazeLookSettings
{
	GENERATED_BODY()

	/** Multiplier for mouse look. Lower is slower. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look", meta = (ClampMin = "0.01", UIMax = "3.0"))
	float MouseSensitivity = 0.5f;

	/** How fast a stick turns the view left and right when pushed all the way, in degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look", meta = (ClampMin = "0.0", UIMax = "360.0"))
	float StickTurnRate = 90.f;

	/** How fast a stick tilts the view up and down when pushed all the way, in degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look", meta = (ClampMin = "0.0", UIMax = "360.0"))
	float StickLookUpRate = 50.f;

	/** How far a stick must be pushed before it does anything, from 0 to 1. Stops a worn stick drifting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float StickDeadZone = 0.2f;

	/** 1 makes a stick answer evenly. Higher numbers make small pushes gentler, for finer aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look", meta = (ClampMin = "1.0", ClampMax = "4.0"))
	float StickCurve = 2.f;

	/** The furthest the player can look up, in degrees. 90 is straight up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float MaxLookUp = 50.f;

	/** The furthest the player can look down, in degrees. 90 is straight down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float MaxLookDown = 50.f;

	/** Swaps up and down for looking, for the mouse and the stick. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Config, Category = "Look")
	bool bInvertLookUpDown = false;

	/** Applies the dead zone and the curve to a stick. The answer is never longer than 1. */
	FVector2D ShapeStick(const FVector2D& Stick) const;
};

/**
 * Look and view settings for every Maze Character in the project.
 * Change them in Project Settings > Plugins > Maze Generator; no Blueprint is needed.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Maze Generator"))
class MAZEGENERATOR_API UMazeInputSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ShowOnlyInnerProperties))
	FMazeLookSettings Look;

	/** How every Maze Character in the project sees the game when it starts, unless it has its own View. */
	UPROPERTY(EditAnywhere, Config, Category = "View")
	EMazeView View = EMazeView::FirstPerson;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
