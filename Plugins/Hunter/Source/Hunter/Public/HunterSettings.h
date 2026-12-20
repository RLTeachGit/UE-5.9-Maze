/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "HunterTypes.h"
#include "HunterSettings.generated.h"

/** The Hunter plugin's settings for the whole project: Project Settings > Plugins > Hunter. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Hunter"))
class HUNTER_API UHunterSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** How the grid that hunters find their way on looks at a level. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Grid", meta = (ShowOnlyInnerProperties))
	FHunterGridSettings Grid;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
