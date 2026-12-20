/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "HunterTypes.generated.h"

/**
 * One place on the hunter grid where a character can stand.
 * Column is the square on the ground, counted in cells from the grid's origin. Layer picks which surface in that
 * square, counted from the top: in a building with two floors, layer 0 is upstairs and layer 1 downstairs.
 */
USTRUCT(BlueprintType)
struct HUNTER_API FHunterCell
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter")
	FIntPoint Column = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter")
	int32 Layer = INDEX_NONE;

	FHunterCell() = default;
	FHunterCell(FIntPoint InColumn, int32 InLayer) : Column(InColumn), Layer(InLayer) {}

	bool IsValid() const { return Layer != INDEX_NONE; }
	bool operator==(const FHunterCell& Other) const { return Column == Other.Column && Layer == Other.Layer; }
	bool operator!=(const FHunterCell& Other) const { return !(*this == Other); }
	friend uint32 GetTypeHash(const FHunterCell& Cell) { return HashCombine(GetTypeHash(Cell.Column), ::GetTypeHash(Cell.Layer)); }
};

/** How a character gets from one cell to the next. */
UENUM(BlueprintType)
enum class EHunterLinkKind : uint8
{
	/** Level ground, a small step, or a slope gentle enough to walk: works both ways. */
	Walk,
	/** Over an edge and down: a ledge or a hole in the floor. One way only. */
	Drop,
};

/** A way from a cell to one next to it. */
USTRUCT(BlueprintType)
struct HUNTER_API FHunterLink
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter")
	FHunterCell To;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter")
	EHunterLinkKind Kind = EHunterLinkKind::Walk;

	/** How far it is, in Unreal units. What A* adds up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter")
	float Cost = 0.f;
};

/** How the hunter grid looks at a level. Set for the project in Project Settings > Plugins > Hunter. */
USTRUCT(BlueprintType)
struct HUNTER_API FHunterGridSettings
{
	GENERATED_BODY()

	/**
	 * How big each square of the grid is. Smaller is more exact and slower. 50 is half a Room Level tile, so a route
	 * can run through the middle of a one-tile doorway wherever the level is.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid", meta = (ClampMin = "10", ClampMax = "500"))
	float CellSize = 50.f;

	/** Where the middle of cell (0, 0) is. Move it to line the grid up with your level if routes miss narrow gaps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid")
	FVector2D Origin = FVector2D::ZeroVector;

	/** How far a route keeps from walls. A character can pass through any gap twice this wide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid", meta = (ClampMin = "1"))
	float Clearance = 22.f;

	/** How tall a hunter is: a place with a lower ceiling than this is not on the grid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid", meta = (ClampMin = "10"))
	float AgentHeight = 176.f;

	/** The highest step a hunter walks up without thinking. Like Max Step Height on a Character. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid", meta = (ClampMin = "0"))
	float MaxStepHeight = 45.f;

	/** The steepest slope a hunter walks up or down, in degrees. Like Walkable Floor Angle on a Character. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid", meta = (ClampMin = "0", ClampMax = "89"))
	float MaxSlope = 44.f;

	/** The furthest a hunter will drop down, off a ledge or through a hole. 0 stops hunters dropping at all. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid", meta = (ClampMin = "0"))
	float MaxDrop = 500.f;

	/** The grid looks for ground between these heights. Make the range bigger for a very tall or deep level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid")
	float TopHeight = 5000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid")
	float BottomHeight = -2000.f;

	/** Anything with this tag is left out of the grid, like characters are. Doors that open handle themselves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Grid")
	FName IgnoreTag = TEXT("hunter_ignore");
};

/**
 * How one hunter chooses its routes: its route-finding "intelligence" and "personality". Two hunters with
 * different settings go different ways to the same place.
 */
USTRUCT(BlueprintType)
struct HUNTER_API FHunterRouteSettings
{
	GENERATED_BODY()

	/**
	 * How many cells A* may look at before it stops and heads for the nearest place to the goal it found so far.
	 * A small number makes a dim hunter that gets stuck behind walls. 0 means no limit.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route", meta = (ClampMin = "0"))
	int32 PlanningBudget = 0;

	/**
	 * How much it trusts the straight line to the goal. 1 always finds the shortest route. Higher looks at fewer
	 * cells and plans faster, but the route may be longer: a hasty hunter.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route", meta = (ClampMin = "1.0", ClampMax = "10.0"))
	float Greed = 1.f;

	/**
	 * How much its own taste changes its routes, from 0 (none: the shortest way) to 1 (a lot). Each hunter finds
	 * some parts of the level dearer than others, set by Variety Seed, so hunters with different seeds take
	 * different routes to the same place.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RouteVariety = 0.f;

	/** Picks this hunter's taste for Route Variety. Give each hunter its own; Hunter Seeker does this for you. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	int32 VarietySeed = 0;

	/** Above 0 it creeps along walls; below 0 it keeps to the middle of rooms. From -1 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float WallLiking = 0.f;

	/**
	 * How much it avoids the routes other hunters are already taking, so a group spreads out and comes from
	 * different sides. 0 does not care; 1 and above go well out of their way.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float Flanking = 0.f;

	/** How much dearer going up or down stairs and slopes is than level floor. 1 is no dearer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float ClimbCost = 1.2f;

	/** How much dearer dropping off a ledge or through a hole is than walking the same distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float DropCost = 1.5f;

	/** Whether it may drop at all. Off keeps it to the ways it could also come back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	bool bCanDrop = true;
};

/** A route on the hunter grid, from Find Hunter Path. */
USTRUCT(BlueprintType)
struct HUNTER_API FHunterPath
{
	GENERATED_BODY()

	/** The cells to go through, from the start to the end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	TArray<FHunterCell> Cells;

	/** The same, as places in the world, on the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	TArray<FVector> Points;

	/** True if it gets all the way to the goal. False if it ends at the nearest place found instead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	bool bReachesGoal = false;

	/** What the route cost this hunter, with its tastes. Without any, the length in Unreal units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	float Cost = 0.f;

	/** How many cells A* looked at to plan it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	int32 CellsLookedAt = 0;

	/** Where the cells A* looked at are, in the order it looked, when asked for. For drawing A* at work. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Route")
	TArray<FVector> Searched;
};

/** A noise, as hunters hear it. Made with Report Noise, or by a Hunter Target's footsteps. */
USTRUCT(BlueprintType)
struct HUNTER_API FHunterNoise
{
	GENERATED_BODY()

	/** Where it was made. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Senses")
	FVector Location = FVector::ZeroVector;

	/** How loud: 1 is a normal noise, such as running footsteps; 2 carries twice as far. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Senses", meta = (ClampMin = "0.0"))
	float Loudness = 1.f;

	/** Who or what made it, if anyone. Hunters never hear their own noises. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Senses")
	TObjectPtr<AActor> Maker = nullptr;

	/** What it was, such as "Footsteps" or "Glass breaking". For messages and your own Blueprints. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Senses")
	FString Description;

	/** When it was made, in seconds since the game started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Senses")
	float Time = 0.f;
};

/** What a hunter is doing. */
UENUM(BlueprintType)
enum class EHunterState : uint8
{
	Idle,           // Standing about with nothing to do.
	Wandering,      // Strolling about near home with nothing to do.
	Patrolling,     // Going round its Patrol Points.
	Investigating,  // Going to look at something it heard, or was sent to.
	Chasing,        // Going after a target it can see.
	Searching,      // Lost the target, and looking round where it was.
	GivingUp,       // Stopped looking, for a moment.
	GoingHome       // Walking back to where it started.
};

/** What a hunter does with nothing to hunt. */
UENUM(BlueprintType)
enum class EHunterIdle : uint8
{
	Stand,   // Stand still.
	Wander,  // Stroll about near home.
	Patrol   // Go round the Patrol Points, in order.
};

/** How a hunter thinks and moves: the part of its "intelligence" that is not its route. */
USTRUCT(BlueprintType)
struct HUNTER_API FHunterBehaviour
{
	GENERATED_BODY()

	/** Seconds after first seeing a target before it starts the chase. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour", meta = (ClampMin = "0.0"))
	float ReactionTime = 0.3f;

	/** Seconds between new plans of its route while the goal moves. Bigger is slower to notice the target has gone another way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour", meta = (ClampMin = "0.05"))
	float ThinkEvery = 0.5f;

	/**
	 * Seconds it remembers where it last saw or heard a target. 0 forgets at once: out of sight, out of mind.
	 * While it remembers it goes there and searches round it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour", meta = (ClampMin = "0.0"))
	float Memory = 10.f;

	/** How far from where it lost the target, or heard a noise, it looks round. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour", meta = (ClampMin = "0.0"))
	float SearchRadius = 600.f;

	/** Seconds it searches before giving up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour", meta = (ClampMin = "0.0"))
	float SearchTime = 8.f;

	/** Go and look when it hears a noise. Off: only what it sees or touches sets it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour")
	bool bInvestigateNoises = true;

	/** After giving up, walk back to where it started. Off: carry on from where it is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour")
	bool bGoHomeAfter = true;

	/** Ask doors and other things in its way whether it may pass (see HunterCanPass in the README). Off: treat them as walls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour")
	bool bCanOpenDoors = true;

	/** How fast it walks about, investigates and searches. A walking character goes at up to 600. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour", meta = (ClampMin = "0.0"))
	float WalkSpeed = 250.f;

	/** How fast it chases. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter|Behaviour", meta = (ClampMin = "0.0"))
	float ChaseSpeed = 450.f;
};
