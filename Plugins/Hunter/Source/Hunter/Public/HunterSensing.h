/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HunterTypes.h"
#include "HunterSensing.generated.h"

class UHunterSensesComponent;
class UHunterTargetComponent;

/**
 * Keeps track of who can sense and what can be sensed in a world, and carries noises to everyone who might hear
 * them. Each Hunter Senses decides for itself whether it heard: the noise does not know who is listening.
 * You do not need to use it directly: Report Noise, Hunter Senses and Hunter Target use it.
 */
UCLASS()
class HUNTER_API UHunterSensing : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Tell everything with Hunter Senses about a noise. Each one decides whether it heard it. */
	void ReportNoise(const FHunterNoise& Noise);

	void AddSenses(UHunterSensesComponent* Senses);
	void RemoveSenses(UHunterSensesComponent* Senses);
	void AddTarget(UHunterTargetComponent* Target);
	void RemoveTarget(UHunterTargetComponent* Target);

	/** Every Hunter Senses in the world. */
	TArray<UHunterSensesComponent*> GetAllSenses() const;

	/**
	 * Everything that might be hunted: players' characters if asked for, actors with a Hunter Target that is
	 * Hunted, and actors with any of these tags.
	 */
	void GetTargets(bool bPlayers, const TArray<FName>& Tags, TArray<AActor*>& OutTargets);

	/** How visible an actor is: its Hunter Target's Visibility, or 1 without one. */
	static float GetVisibility(const AActor* Actor);

private:
	TArray<TWeakObjectPtr<UHunterSensesComponent>> Senses;
	TArray<TWeakObjectPtr<UHunterTargetComponent>> Targets;

	/** Actors with each tag, looked for again now and then rather than every time. */
	TMap<FName, TArray<TWeakObjectPtr<AActor>>> Tagged;
	double TaggedTime = -1.0;
};
