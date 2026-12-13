/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Rooms/RoomTypes.h"
#include "RoomLayoutGenerator.generated.h"

class URoomLayout;

/**
 * Base class for anything that decides where the rooms and corridors go.
 *
 * To write your own in Blueprint: make a Blueprint class with this as the parent, override Generate,
 * and use the layout's Initialize, Add Room and Connect Rooms nodes. Take every random number from
 * the Random stream so the same seed always gives the same level. Then pick your class as the
 * Generator on a Room Level actor.
 */
UCLASS(Abstract, Blueprintable, BlueprintType)
class MAZEGENERATOR_API URoomLayoutGenerator : public UObject
{
	GENERATED_BODY()

public:
	/** Fill in the layout. There is no need to call Finish Layout: that is done for you afterwards. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Rooms")
	void Generate(URoomLayout* Layout, const FRoomGenerationSettings& Settings, const FRandomStream& Random);
	virtual void Generate_Implementation(URoomLayout* Layout, const FRoomGenerationSettings& Settings, const FRandomStream& Random) {}

	/**
	 * Run a generator on a layout and finish it.
	 * Returns false if there is no generator class, or it made a level with rooms that cannot be reached.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rooms")
	static bool GenerateRoomLayout(URoomLayout* Layout, TSubclassOf<URoomLayoutGenerator> GeneratorClass, const FRoomGenerationSettings& Settings, int32 Seed);
};

/**
 * Scatters rooms of random sizes, joins them with the shortest set of corridors that reaches
 * every room, then adds any extra connections asked for.
 */
UCLASS(meta = (DisplayName = "Scattered Rooms"))
class MAZEGENERATOR_API URoomLayoutGenerator_Scatter : public URoomLayoutGenerator
{
	GENERATED_BODY()

public:
	virtual void Generate_Implementation(URoomLayout* Layout, const FRoomGenerationSettings& Settings, const FRandomStream& Random) override;
};
