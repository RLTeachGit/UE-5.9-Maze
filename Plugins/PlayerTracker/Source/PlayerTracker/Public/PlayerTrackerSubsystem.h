/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Templates/SubclassOf.h"
#include "PlayerTrackerSubsystem.generated.h"

class UPlayerTracker;
class UPlayerTrackerStatusWidget;

/** Keeps the one Player Tracker for the whole game and moves it on every frame. */
UCLASS()
class PLAYERTRACKER_API UPlayerTrackerSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPlayerTracker* GetTracker() const { return Tracker; }

	/** Show a Tracking pill at the top of the screen while a run is being recorded. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	bool bShowStatus = true;

	/** The pill to use. Leave empty for the built-in one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	TSubclassOf<UPlayerTrackerStatusWidget> StatusWidgetClass;

	/** True when the Tracking pill should be on screen now. */
	bool WantsStatus() const;

	UPlayerTrackerStatusWidget* GetStatusWidget() const { return StatusWidget; }

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override;
	virtual UWorld* GetTickableGameObjectWorld() const override;
	virtual TStatId GetStatId() const override;

private:
	void UpdateStatus();

	UPROPERTY()
	TObjectPtr<UPlayerTracker> Tracker;

	UPROPERTY(Transient)
	TObjectPtr<UPlayerTrackerStatusWidget> StatusWidget;
};
