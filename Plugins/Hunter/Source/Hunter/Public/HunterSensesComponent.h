/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HunterTypes.h"
#include "HunterSensesComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHunterTargetSeen, AActor*, Target, FVector, Location);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHunterTargetLost, AActor*, Target, FVector, LastSeenLocation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHunterNoiseHeard, const FHunterNoise&, Noise);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHunterTouched, AActor*, Target);

/**
 * Gives its owner senses: sight, hearing and touch. It notices targets and says so with events. It knows nothing
 * about moving or attacking: put a Hunter Seeker on the same actor to chase what it senses, or use the events
 * yourself, for a turret that fires at whatever it sees, say.
 *
 * Targets are players' characters, actors tagged hunt_target, and actors with a Hunter Target. A Hunter Target
 * can make its owner harder to see. Noises come from Report Noise and from Hunter Targets' footsteps: the noise is
 * reported, and these senses decide whether they heard it.
 */
UCLASS(ClassGroup = (Hunter), meta = (BlueprintSpawnableComponent))
class HUNTER_API UHunterSensesComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHunterSensesComponent();

	// ------------------------------------------------------------- What to look for

	/** Sense characters controlled by players. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Targets")
	bool bSensePlayers = true;

	/** Sense actors with any of these tags. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Targets")
	TArray<FName> TargetTags = { TEXT("hunt_target") };

	// ------------------------------------------------------------- Sight

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Sight")
	bool bCanSee = true;

	/** How far it sees something fully visible. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Sight", meta = (ClampMin = "0"))
	float SightRange = 1500.f;

	/** How wide it sees, in degrees from one side to the other. 360 sees all round. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Sight", meta = (ClampMin = "1", ClampMax = "360"))
	float SightAngle = 120.f;

	/**
	 * Seconds of looking at something close by before it is sure it saw it. Further away and less visible takes
	 * longer, so a target can dart past at a distance unnoticed.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Sight", meta = (ClampMin = "0"))
	float TimeToNotice = 0.4f;

	/** Walls and other things in the way block its sight. Turn off for a hunter that sees through walls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Sight")
	bool bNeedsLineOfSight = true;

	// ------------------------------------------------------------- Hearing

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Hearing")
	bool bCanHear = true;

	/** How far it hears a noise of loudness 1. A noise of loudness 2 is heard twice as far. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Hearing", meta = (ClampMin = "0"))
	float HearingRange = 1500.f;

	/** How much walls in the way muffle a noise: 0 not at all, 1 completely. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Hearing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WallMuffling = 0.6f;

	// ------------------------------------------------------------- Touch

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Touch")
	bool bCanFeel = true;

	/** A target this close is felt, wherever it is, and counts as seen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Touch", meta = (ClampMin = "0"))
	float TouchRange = 120.f;

	// ------------------------------------------------------------- How often, and showing it

	/** Seconds between looks round. Smaller reacts faster and costs more. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses", meta = (ClampMin = "0.01"))
	float SenseInterval = 0.1f;

	/**
	 * Draw the senses in the world: the sight cone, a ring for hearing, a line to each target being noticed
	 * (yellow) or seen (green), and a ball where each noise was heard. Development builds only.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Debug")
	bool bShowSenses = false;

	/** Write what it senses on the screen and in the Output Log: "Rat can see Player", "Rat heard Footsteps". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Senses|Debug")
	bool bPrintSenses = false;

	// ------------------------------------------------------------- Events

	/** It has just become sure it can see a target. */
	UPROPERTY(BlueprintAssignable, Category = "Senses")
	FOnHunterTargetSeen OnTargetSeen;

	/** It can no longer see a target it could see. Last Seen Location is where the target was. */
	UPROPERTY(BlueprintAssignable, Category = "Senses")
	FOnHunterTargetLost OnTargetLost;

	/** It heard a noise. */
	UPROPERTY(BlueprintAssignable, Category = "Senses")
	FOnHunterNoiseHeard OnNoiseHeard;

	/** A target has come within Touch Range. */
	UPROPERTY(BlueprintAssignable, Category = "Senses")
	FOnHunterTouched OnTouched;

	// ------------------------------------------------------------- Questions

	/** True if it can see this target now: it has noticed it, and it is still in view. */
	UFUNCTION(BlueprintPure, Category = "Senses")
	bool IsSeeing(const AActor* Target) const;

	/** Every target it can see now. */
	UFUNCTION(BlueprintPure, Category = "Senses")
	TArray<AActor*> GetSeenTargets() const;

	/** How sure it is that it has seen a target, from 0 to 1. At 1 it has. */
	UFUNCTION(BlueprintPure, Category = "Senses")
	float GetAwareness(const AActor* Target) const;

	/**
	 * Where it last saw or heard a target, and how many seconds ago. False if it never has. A cunning hunter goes
	 * there; a dim one forgets.
	 */
	UFUNCTION(BlueprintPure, Category = "Senses")
	bool GetLastKnownLocation(const AActor* Target, FVector& Location, float& SecondsAgo) const;

	/** The last noise it heard. False if it has not heard one. */
	UFUNCTION(BlueprintPure, Category = "Senses")
	bool GetLastNoiseHeard(FHunterNoise& Noise) const;

	/** True if this actor is something these senses look for. */
	UFUNCTION(BlueprintPure, Category = "Senses")
	bool IsTarget(const AActor* Actor) const;

	/** Where it sees from, and which way it is looking. The owner's eyes. */
	UFUNCTION(BlueprintPure, Category = "Senses")
	void GetEyes(FVector& Location, FRotator& Rotation) const;

	/** Look round now, as if Delta Seconds had passed since the last look. Done for you as the game runs. */
	UFUNCTION(BlueprintCallable, Category = "Senses")
	void UpdateSenses(float DeltaSeconds);

	/** Decide whether this noise was heard, and if so say so. Hunter Sensing calls this for every noise reported. */
	void HearNoise(const FHunterNoise& Noise);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	struct FTargetState
	{
		float Awareness = 0.f;
		bool bSeen = false;
		bool bTouching = false;
		float OutOfViewFor = 0.f;
		FVector LastKnownLocation = FVector::ZeroVector;
		float LastKnownTime = -1.f;
	};

	/** True if the target is in view now: in range, in the cone, and (if needed) nothing in the way. */
	bool IsInView(const AActor* Target, float Visibility, float& OutDistance) const;
	bool HasClearLine(const FVector& From, const FVector& To, const AActor* Other) const;
	void Say(const FString& Message, const FColor& Color) const;
	float Now() const;

	TMap<TWeakObjectPtr<AActor>, FTargetState> States;
	FHunterNoise LastNoise;
	bool bHeardAny = false;
	float SinceSense = 0.f;
	/** Noises heard lately, for drawing. */
	TArray<FHunterNoise> RecentNoises;
};
