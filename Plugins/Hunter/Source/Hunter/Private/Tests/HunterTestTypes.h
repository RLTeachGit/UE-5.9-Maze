/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "HunterTypes.h"
#include "HunterTestTypes.generated.h"

/** Used by the tests only: a door that answers whether a hunter may pass, as a door Blueprint would. */
UCLASS(HideDropdown, NotBlueprintable)
class AHunterTestDoor : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	UFUNCTION()
	bool HunterCanPass(AActor* Hunter)
	{
		AskedBy = Hunter;
		return bUnlocked;
	}

	bool bUnlocked = true;
	UPROPERTY(Transient)
	TObjectPtr<AActor> AskedBy;
};

/** Used by the tests only: counts what a Hunter Seeker's events report. */
UCLASS(HideDropdown)
class UHunterTestListener : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void HandleState(EHunterState NewState, EHunterState OldState) { States.Add(NewState); }

	UFUNCTION()
	void HandleThought(const FString& Thought) { Thoughts.Add(Thought); }

	UFUNCTION()
	void HandleCaught(AActor* Target) { ++Caught; }

	TArray<EHunterState> States;
	TArray<FString> Thoughts;
	int32 Caught = 0;
};
