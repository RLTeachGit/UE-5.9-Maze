/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RoomFloorPlan.generated.h"

class UAssetImportData;

/**
 * A floor plan for a Room Level actor, kept as an asset.
 *
 * Make one by dragging a .csv file saved from a spreadsheet (or a .txt plan) into the Content Browser.
 * Then drag the asset into a level to get a Room Level built from it, or pick it as the Floor Plan
 * on a Room Level actor that is already there. Save the spreadsheet again and Unreal offers to
 * re-import it, which rebuilds every level that uses it.
 */
UCLASS(BlueprintType)
class MAZEGENERATOR_API URoomFloorPlan : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * The plan, exactly as it was in the file. One cell (or character) per tile:
	 * # wall, . floor, : corridor floor, D doorway, W window, S start, X end,
	 * P1 P2 ... pickups, E1 E2 ... enemies.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Plan", meta = (MultiLine = "true"))
	FString Text;

#if WITH_EDITORONLY_DATA
	/** The file this was imported from, so it can be re-imported. */
	UPROPERTY(VisibleAnywhere, Instanced, Category = "Import Settings")
	TObjectPtr<UAssetImportData> AssetImportData;
#endif

#if WITH_EDITOR
	virtual void PostInitProperties() override;
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/** Rebuild every Room Level actor that uses this plan. Call it after changing Text from a Blueprint. */
	UFUNCTION(BlueprintCallable, Category = "Floor Plan")
	void NotifyChanged();
};
