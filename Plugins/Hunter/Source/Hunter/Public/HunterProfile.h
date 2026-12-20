/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "HunterTypes.h"
#include "HunterProfile.generated.h"

class UHunterSensesComponent;

/**
 * A hunter's "intelligence", kept in one asset so many hunters can share it: how it plans its route, how it
 * thinks and moves, and (if Set Senses is ticked) how well it sees and hears. Give it to a Hunter Seeker's
 * Profile. Dim, Average and Cunning come ready-made in the plugin's Profiles folder: duplicate one to make your own.
 *
 * Hunters that share a profile still take different routes: each picks its own Variety Seed when it is 0.
 */
UCLASS(BlueprintType)
class HUNTER_API UHunterProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** How it plans routes: planning budget, greed, route variety, wall liking, flanking. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Profile")
	FHunterRouteSettings Route;

	/** How it thinks and moves: reaction, memory, searching, speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Profile")
	FHunterBehaviour Behaviour;

	/** Also set the hunter's senses from the numbers below. Off: leave them as they are on its Hunter Senses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Profile|Senses")
	bool bSetSenses = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Profile|Senses", meta = (EditCondition = "bSetSenses", ClampMin = "0"))
	float SightRange = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Profile|Senses", meta = (EditCondition = "bSetSenses", ClampMin = "1", ClampMax = "360"))
	float SightAngle = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Profile|Senses", meta = (EditCondition = "bSetSenses", ClampMin = "0"))
	float TimeToNotice = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Profile|Senses", meta = (EditCondition = "bSetSenses", ClampMin = "0"))
	float HearingRange = 1500.f;

	/** Put the sense numbers onto some senses, if Set Senses is ticked. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Profile")
	void ApplySenses(UHunterSensesComponent* Senses) const;

	/** Fill in the numbers of a ready-made kind: 0 Dim, 1 Average, 2 Cunning. Used to make the plugin's profiles. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Profile")
	void MakeReadyMade(int32 Kind);
};
