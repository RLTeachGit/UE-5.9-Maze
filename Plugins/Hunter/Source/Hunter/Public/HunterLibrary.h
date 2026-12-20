/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HunterTypes.h"
#include "HunterLibrary.generated.h"

class UHunterGrid;

/** Hunter nodes that need no component: the grid, and drawing it. */
UCLASS()
class HUNTER_API UHunterLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** The grid hunters find their way on, in this world. */
	UFUNCTION(BlueprintPure, Category = "Hunter", meta = (WorldContext = "WorldContextObject"))
	static UHunterGrid* GetHunterGrid(const UObject* WorldContextObject);

	/** Make the hunter grid look at the level again. Call it after building or knocking down walls. */
	UFUNCTION(BlueprintCallable, Category = "Hunter", meta = (WorldContext = "WorldContextObject"))
	static void RebuildHunterGrid(const UObject* WorldContextObject);

	/**
	 * Plan a route with A* from one place to another, the way a hunter with these settings would. Reaches Goal
	 * in the path says whether it gets there. Record Search keeps the cells A* looked at, for Show Hunter Path.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunter", meta = (WorldContext = "WorldContextObject", AdvancedDisplay = "Hunter,bRecordSearch"))
	static FHunterPath FindHunterPath(const UObject* WorldContextObject, FVector From, FVector To, const FHunterRouteSettings& RouteSettings, UObject* Hunter = nullptr, bool bRecordSearch = false);

	/** Draw a route for a while, and the cells A* looked at to plan it. Only in development builds. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Debug", meta = (WorldContext = "WorldContextObject"))
	static void ShowHunterPath(const UObject* WorldContextObject, const FHunterPath& Path, FLinearColor Color = FLinearColor(1.f, 0.9f, 0.1f), float Seconds = 10.f, bool bShowSearch = true);

	/**
	 * Make a noise for hunters to hear: a door slamming, a coin dropped, a shot. Every Hunter Senses decides for
	 * itself whether it heard it, from how far away it is, how loud it is and whether walls are in the way.
	 * Loudness 1 is heard as far as a hunter's Hearing Range; 2 twice as far. Maker is who made it, if anyone.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunter", meta = (WorldContext = "WorldContextObject", AdvancedDisplay = "Maker"))
	static void ReportNoise(const UObject* WorldContextObject, FVector Location, float Loudness = 1.f, const FString& Description = TEXT("Noise"), AActor* Maker = nullptr);

	/**
	 * Ask something in a hunter's way whether the hunter may pass, by calling its function HunterCanPass, if it
	 * has one. Give a door a function called HunterCanPass, with an Actor input called Hunter and a Boolean output,
	 * that opens the door and returns true, or returns false if it is locked. Has Answer is false if it has no
	 * such function: then it is just in the way.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hunter")
	static bool AskHunterCanPass(AActor* Thing, AActor* Hunter, bool& bHasAnswer);

	/** Draw the hunter grid round a place for a while, to see where hunters think they can go. Only in development builds. */
	UFUNCTION(BlueprintCallable, Category = "Hunter|Debug", meta = (WorldContext = "WorldContextObject"))
	static void ShowHunterGrid(const UObject* WorldContextObject, FVector WorldLocation, float Radius = 800.f, float Seconds = 10.f);
};
