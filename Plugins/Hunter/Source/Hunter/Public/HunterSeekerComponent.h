/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HunterTypes.h"
#include "HunterSeekerComponent.generated.h"

class UHunterProfile;
class UHunterSensesComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHunterStateChanged, EHunterState, NewState, EHunterState, OldState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHunterThoughtChanged, const FString&, Thought);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHunterCaught, AActor*, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHunterShoved, AActor*, ShovedBy);

/**
 * Makes its owner hunt: decides what to do, plans a route with A* and walks it. Put it on a Character (a Maze
 * Enemy, say) with a Hunter Senses: the senses notice, the seeker acts on what they notice.
 *
 *  - It sees a target: after its Reaction Time it chases it.
 *  - It loses sight of it: it goes to where it last saw it and searches round, as long as its Memory lasts.
 *  - It hears a noise: it goes to look.
 *  - Then it gives up, goes home, and stands, wanders or patrols until something else turns up.
 *
 * How well it does all this is set by its Profile (Dim, Average, Cunning, or your own), or by the Route and
 * Behaviour settings when it has none. It says what it is thinking: tick Show Thought to see it above its head.
 *
 * It does not attack: it tells you with On Caught when it reaches its target, and a Maze Enemy attacks by itself
 * when it touches the player.
 */
UCLASS(ClassGroup = (Hunter), meta = (BlueprintSpawnableComponent))
class HUNTER_API UHunterSeekerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHunterSeekerComponent();

	// ------------------------------------------------------------- How clever

	/** Its "intelligence". When set, it replaces Route and Behaviour below (and its senses' ranges, if the profile says so) when play starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker")
	TObjectPtr<UHunterProfile> Profile;

	/** How it plans routes, when it has no Profile. A Variety Seed of 0 picks one of its own, so no two hunters are alike. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker")
	FHunterRouteSettings Route;

	/** How it thinks and moves, when it has no Profile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker")
	FHunterBehaviour Behaviour;

	// ------------------------------------------------------------- With nothing to hunt

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Idle")
	EHunterIdle WhenIdle = EHunterIdle::Stand;

	/** How far from home it wanders. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Idle", meta = (ClampMin = "0"))
	float WanderRadius = 800.f;

	/** Where it goes on patrol, in order, round and round. Any actors: target points, empty actors, pickups. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Idle")
	TArray<TObjectPtr<AActor>> PatrolPoints;

	/** How close to a target counts as caught. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker", meta = (ClampMin = "0"))
	float CatchDistance = 120.f;

	/**
	 * A player pushing into it shoves it out of the way, so a hunter can never trap the player in a corner. It is
	 * pushed aside, out of the way the player is going, and staggers for a moment before carrying on.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Shoving")
	bool bCanBeShoved = true;

	/** How hard a shove knocks it back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Shoving", meta = (EditCondition = "bCanBeShoved", ClampMin = "0"))
	float ShoveStrength = 700.f;

	/** Seconds it staggers after a shove, unable to move: the player's chance to slip past. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Shoving", meta = (EditCondition = "bCanBeShoved", ClampMin = "0"))
	float StaggerTime = 0.6f;

	// ------------------------------------------------------------- Thinking out loud

	/** Show what it is thinking above its head, coloured by what it is doing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Debug")
	bool bShowThought = false;

	/** How high above the middle of its owner the thought is shown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Debug", meta = (EditCondition = "bShowThought"))
	float ThoughtHeight = 150.f;

	/** Draw the route it is following. Development builds only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Debug")
	bool bShowRoute = false;

	/** Draw the cells A* looked at for its last plan, to watch A* at work. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Debug")
	bool bShowSearch = false;

	/** Write every change of mind on the screen and in the Output Log. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Seeker|Debug")
	bool bPrintThoughts = false;

	// ------------------------------------------------------------- Events

	/** It started doing something else. */
	UPROPERTY(BlueprintAssignable, Category = "Hunter Seeker")
	FOnHunterStateChanged OnStateChanged;

	/** It is thinking something new. Use it for a speech bubble, a sound or an animation. */
	UPROPERTY(BlueprintAssignable, Category = "Hunter Seeker")
	FOnHunterThoughtChanged OnThoughtChanged;

	/** It reached the target it was chasing (within Catch Distance). Once a second while it stays close. */
	UPROPERTY(BlueprintAssignable, Category = "Hunter Seeker")
	FOnHunterCaught OnCaught;

	/** A player shoved it out of the way. For a grunt, a stumble animation, or to get cross. */
	UPROPERTY(BlueprintAssignable, Category = "Hunter Seeker")
	FOnHunterShoved OnShoved;

	// ------------------------------------------------------------- Questions and orders

	UFUNCTION(BlueprintPure, Category = "Hunter Seeker")
	EHunterState GetState() const { return State; }

	/** What it is thinking now, such as "I can see you!". */
	UFUNCTION(BlueprintPure, Category = "Hunter Seeker")
	FString GetThought() const { return Thought; }

	/** What it is chasing or searching for, if anything. */
	UFUNCTION(BlueprintPure, Category = "Hunter Seeker")
	AActor* GetTarget() const { return Target.Get(); }

	/** Where it is heading, and whether it is heading anywhere. */
	UFUNCTION(BlueprintPure, Category = "Hunter Seeker")
	bool GetGoal(FVector& Location) const;

	/** The route it is following. */
	UFUNCTION(BlueprintPure, Category = "Hunter Seeker")
	const FHunterPath& GetRoute() const { return Path; }

	/** Send it to look at a place, as if it had heard something there. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Seeker")
	void GoTo(FVector Location, const FString& Reason = TEXT("I've been told to go over there."));

	/** Make it chase a target at once, whether it has seen it or not. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Seeker")
	void Chase(AActor* NewTarget);

	/** Make it stop what it is doing and give up. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Seeker")
	void GiveUp(const FString& Reason = TEXT("Never mind."));

	/** Say something, until it next changes its mind. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Seeker")
	void SetThought(const FString& NewThought);

	/** Take on a profile now: its route and behaviour, and its senses' ranges if the profile says so. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Seeker")
	void ApplyProfile(UHunterProfile* NewProfile);

	/**
	 * Decide what to do, as if Delta Seconds had passed. Done for you every frame, followed by walking; call it
	 * yourself only to test the brain without the legs.
	 */
	void Think(float DeltaSeconds);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	UFUNCTION()
	void HandleTargetSeen(AActor* SeenTarget, FVector Location);

	UFUNCTION()
	void HandleNoiseHeard(const FHunterNoise& Noise);

	UFUNCTION()
	void HandleTouched(AActor* TouchedTarget);

private:
	void SetState(EHunterState NewState, const FString& NewThought);
	void SetGoal(const FVector& Location);
	void ClearGoal();
	bool HasArrived() const;
	void StartSearch(const FVector& Centre);
	void BeIdle();
	bool PickPlaceNear(const FVector& Centre, float Radius, FVector& OutLocation);
	void Plan();
	void Walk(float DeltaSeconds);
	void Unstick();
	void CheckShoved();
	void Draw(float DeltaSeconds) const;
	void ShowThought();

	/** The words above its head, made when Show Thought is first on. */
	UPROPERTY(Transient)
	TObjectPtr<class UTextRenderComponent> ThoughtText;
	class UHunterGrid* GetGrid() const;

	TWeakObjectPtr<UHunterSensesComponent> Senses;
	EHunterState State = EHunterState::Idle;
	FString Thought;
	TWeakObjectPtr<AActor> Target;
	FVector Home = FVector::ZeroVector;

	/** Its own clock, in seconds since it started. */
	float Clock = 0.f;
	float StateStarted = 0.f;

	bool bHasGoal = false;
	FVector Goal = FVector::ZeroVector;
	FVector PlannedGoal = FVector::ZeroVector;
	FHunterPath Path;
	int32 PathIndex = 0;
	float SincePlan = 0.f;
	bool bNeedPlan = false;

	TWeakObjectPtr<AActor> Noticed;
	float ReactAt = 0.f;
	float LastSawTarget = 0.f;
	FVector SearchCentre = FVector::ZeroVector;
	float SearchEnds = 0.f;
	float PauseUntil = 0.f;
	int32 PatrolIndex = 0;
	float NextCatch = 0.f;

	FVector ProgressFrom = FVector::ZeroVector;
	float ProgressCheckAt = 0.f;
	float WaitForDoorUntil = 0.f;
	TWeakObjectPtr<AActor> LastAsked;
	float LastAskedAt = -100.f;
	float StaggerUntil = 0.f;
	FRandomStream Random;
};
