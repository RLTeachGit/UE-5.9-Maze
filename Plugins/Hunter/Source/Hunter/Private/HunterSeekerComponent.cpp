/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterSeekerComponent.h"
#include "HunterGrid.h"
#include "HunterLibrary.h"
#include "HunterProfile.h"
#include "HunterSensesComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/TextRenderComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

namespace
{
	/** Close enough to a place to count as there. */
	constexpr float ArriveDistance = 70.f;
	/** Close enough to a point of the route to go on to the next. */
	constexpr float PointDistance = 40.f;

	FColor StateColour(EHunterState State)
	{
		switch (State)
		{
		case EHunterState::Chasing:       return FColor(255, 60, 40);
		case EHunterState::Investigating: return FColor(255, 200, 40);
		case EHunterState::Searching:     return FColor(255, 140, 30);
		case EHunterState::GivingUp:      return FColor(170, 170, 170);
		case EHunterState::GoingHome:     return FColor(120, 180, 255);
		default:                          return FColor(220, 255, 220);
		}
	}
}

UHunterSeekerComponent::UHunterSeekerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

// ------------------------------------------------------------------ Starting and stopping

void UHunterSeekerComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	Home = Owner->GetActorLocation();
	Random.Initialize(GetTypeHash(Owner->GetFName()));

	// A character needs something controlling it to walk; give it a computer one if it has none.
	if (APawn* Pawn = Cast<APawn>(Owner); Pawn && !Pawn->GetController() && Pawn->GetWorld() && Pawn->GetWorld()->IsGameWorld())
	{
		Pawn->SpawnDefaultController();
	}

	// Listen to the senses on the same actor, if it has any.
	Senses = Owner->FindComponentByClass<UHunterSensesComponent>();
	if (Senses.IsValid())
	{
		Senses->OnTargetSeen.AddUniqueDynamic(this, &UHunterSeekerComponent::HandleTargetSeen);
		Senses->OnNoiseHeard.AddUniqueDynamic(this, &UHunterSeekerComponent::HandleNoiseHeard);
		Senses->OnTouched.AddUniqueDynamic(this, &UHunterSeekerComponent::HandleTouched);
	}
	ApplyProfile(Profile);
	BeIdle();
}

void UHunterSeekerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UHunterGrid* Grid = GetGrid())
	{
		Grid->ReleaseRoute(GetOwner());
	}
	Super::EndPlay(EndPlayReason);
}

void UHunterSeekerComponent::ApplyProfile(UHunterProfile* NewProfile)
{
	Profile = NewProfile;
	if (Profile)
	{
		Route = Profile->Route;
		Behaviour = Profile->Behaviour;
		Profile->ApplySenses(Senses.Get());
	}
	// Hunters sharing a profile must not share a taste in routes, or they would all go the same way.
	if (Route.VarietySeed == 0 && GetOwner())
	{
		Route.VarietySeed = int32(GetTypeHash(GetOwner()->GetFName()) | 1u);
	}
}

UHunterGrid* UHunterSeekerComponent::GetGrid() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UHunterGrid>() : nullptr;
}

// ------------------------------------------------------------------ What it is thinking

void UHunterSeekerComponent::SetThought(const FString& NewThought)
{
	if (NewThought == Thought)
	{
		return;
	}
	Thought = NewThought;
	if (bPrintThoughts && GetOwner())
	{
		const FString Line = FString::Printf(TEXT("%s: %s"), *GetOwner()->GetActorNameOrLabel(), *Thought);
		UE_LOG(LogTemp, Display, TEXT("Hunter %s"), *Line);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, StateColour(State), Line);
		}
	}
	OnThoughtChanged.Broadcast(Thought);
}

void UHunterSeekerComponent::SetState(EHunterState NewState, const FString& NewThought)
{
	const EHunterState OldState = State;
	State = NewState;
	StateStarted = Clock;
	SetThought(NewThought);
	if (OldState != NewState)
	{
		OnStateChanged.Broadcast(NewState, OldState);
	}
}

// ------------------------------------------------------------------ What the senses tell it

void UHunterSeekerComponent::HandleTargetSeen(AActor* SeenTarget, FVector Location)
{
	if (State == EHunterState::Chasing && Target.IsValid())
	{
		return;   // Already busy with one.
	}
	if (Behaviour.ReactionTime <= 0.f)
	{
		Chase(SeenTarget);
		return;
	}
	if (!Noticed.IsValid())
	{
		// A moment to take it in: slow hunters give the player a head start.
		Noticed = SeenTarget;
		ReactAt = Clock + Behaviour.ReactionTime;
		SetThought(TEXT("What was that?"));
	}
}

void UHunterSeekerComponent::HandleTouched(AActor* TouchedTarget)
{
	if (State != EHunterState::Chasing)
	{
		Chase(TouchedTarget);
		SetThought(TEXT("Who's there?!"));
	}
}

void UHunterSeekerComponent::HandleNoiseHeard(const FHunterNoise& Noise)
{
	if (!Behaviour.bInvestigateNoises || State == EHunterState::Chasing)
	{
		return;
	}
	const FString What = Noise.Description.IsEmpty() ? TEXT("something") : Noise.Description.ToLower();
	Target = Noise.Maker;
	SetGoal(Noise.Location);
	SetState(EHunterState::Investigating, FString::Printf(TEXT("I heard %s over there."), *What));
}

// ------------------------------------------------------------------ Orders

void UHunterSeekerComponent::GoTo(FVector Location, const FString& Reason)
{
	SetGoal(Location);
	SetState(EHunterState::Investigating, Reason);
}

void UHunterSeekerComponent::Chase(AActor* NewTarget)
{
	if (!NewTarget)
	{
		return;
	}
	Noticed = nullptr;
	Target = NewTarget;
	LastSawTarget = Clock;
	SetGoal(NewTarget->GetActorLocation());
	SetState(EHunterState::Chasing, TEXT("I can see you!"));
}

void UHunterSeekerComponent::GiveUp(const FString& Reason)
{
	Noticed = nullptr;
	ClearGoal();
	if (UHunterGrid* Grid = GetGrid())
	{
		Grid->ReleaseRoute(GetOwner());
	}
	SetState(EHunterState::GivingUp, Reason);
}

// ------------------------------------------------------------------ Goals

bool UHunterSeekerComponent::GetGoal(FVector& Location) const
{
	Location = Goal;
	return bHasGoal;
}

void UHunterSeekerComponent::SetGoal(const FVector& Location)
{
	if (!bHasGoal || FVector::Dist(Location, PlannedGoal) > 50.f)
	{
		bNeedPlan = true;
	}
	Goal = Location;
	bHasGoal = true;
}

void UHunterSeekerComponent::ClearGoal()
{
	bHasGoal = false;
	Path = FHunterPath();
	PathIndex = 0;
}

bool UHunterSeekerComponent::HasArrived() const
{
	const AActor* Owner = GetOwner();
	if (!bHasGoal || !Owner)
	{
		return true;
	}
	const FVector Here = Owner->GetActorLocation();
	if (FVector::Dist2D(Here, Goal) < ArriveDistance && FMath::Abs(Here.Z - Goal.Z) < 150.f)
	{
		return true;
	}
	// At the end of a route that does not reach the goal: as close as it can get.
	return !bNeedPlan && Path.Points.Num() > 0 && PathIndex >= Path.Points.Num();
}

bool UHunterSeekerComponent::PickPlaceNear(const FVector& Centre, float Radius, FVector& OutLocation)
{
	UHunterGrid* Grid = GetGrid();
	if (!Grid)
	{
		return false;
	}
	const TArray<FHunterCell> Cells = Grid->GetCellsNear(Centre, Radius);
	if (Cells.Num() == 0)
	{
		return false;
	}
	OutLocation = Grid->GetCellLocation(Cells[Random.RandRange(0, Cells.Num() - 1)]) + FVector(0.0, 0.0, 90.0);
	return true;
}

void UHunterSeekerComponent::StartSearch(const FVector& Centre)
{
	SearchCentre = Centre;
	SearchEnds = Clock + Behaviour.SearchTime;
	ClearGoal();
	SetState(EHunterState::Searching, State == EHunterState::Investigating ? TEXT("Nothing here... I'll look round.") : TEXT("Where are you hiding?"));
}

void UHunterSeekerComponent::BeIdle()
{
	Target = nullptr;
	ClearGoal();
	PauseUntil = Clock + 1.f;
	switch (WhenIdle)
	{
	case EHunterIdle::Wander:
		SetState(EHunterState::Wandering, TEXT("Just wandering."));
		break;
	case EHunterIdle::Patrol:
		SetState(PatrolPoints.Num() > 0 ? EHunterState::Patrolling : EHunterState::Idle, PatrolPoints.Num() > 0 ? TEXT("On my rounds.") : TEXT("Nothing to do."));
		break;
	default:
		SetState(EHunterState::Idle, TEXT("Nothing to do."));
		break;
	}
}

// ------------------------------------------------------------------ Thinking

void UHunterSeekerComponent::Think(float DeltaSeconds)
{
	Clock += DeltaSeconds;
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// Done taking in what it saw?
	if (Noticed.IsValid() && Clock >= ReactAt)
	{
		AActor* Seen = Noticed.Get();
		Noticed = nullptr;
		if (!Senses.IsValid() || Senses->IsSeeing(Seen))
		{
			Chase(Seen);
		}
		else
		{
			SetThought(TEXT("Must have been nothing."));
		}
	}

	switch (State)
	{
	case EHunterState::Chasing:
	{
		AActor* Chased = Target.Get();
		if (!Chased)
		{
			GiveUp(TEXT("It's gone."));
			break;
		}
		const bool bSeeing = !Senses.IsValid() || Senses->IsSeeing(Chased);
		if (bSeeing)
		{
			LastSawTarget = Clock;
			SetGoal(Chased->GetActorLocation());
			if (FVector::Dist(Owner->GetActorLocation(), Chased->GetActorLocation()) > CatchDistance)
			{
				SetThought(TEXT("I can see you!"));
			}
			else
			{
				SetThought(TEXT("Got you!"));
				if (Clock >= NextCatch)
				{
					NextCatch = Clock + 1.f;
					OnCaught.Broadcast(Chased);
				}
			}
			break;
		}
		// Out of sight: a hunter with no memory forgets straight away; others go to where it was last seen or heard.
		if (Behaviour.Memory <= 0.f)
		{
			GiveUp(TEXT("Where did it go? Never mind."));
			break;
		}
		if (Clock - LastSawTarget > Behaviour.Memory)
		{
			GiveUp(TEXT("I've forgotten what I was after."));
			break;
		}
		FVector LastKnown;
		float SecondsAgo = 0.f;
		if (Senses->GetLastKnownLocation(Chased, LastKnown, SecondsAgo))
		{
			SetGoal(LastKnown);
		}
		SetThought(TEXT("You were here a moment ago..."));
		if (HasArrived())
		{
			StartSearch(Goal);
		}
		break;
	}
	case EHunterState::Investigating:
		if (HasArrived())
		{
			StartSearch(Goal);
		}
		break;
	case EHunterState::Searching:
		if (Clock >= SearchEnds)
		{
			GiveUp(TEXT("Never mind."));
		}
		else if (HasArrived())
		{
			FVector Next;
			if (PickPlaceNear(SearchCentre, Behaviour.SearchRadius, Next))
			{
				SetGoal(Next);
			}
		}
		break;
	case EHunterState::GivingUp:
		if (Clock - StateStarted >= 1.5f)
		{
			if (Behaviour.bGoHomeAfter && FVector::Dist2D(Owner->GetActorLocation(), Home) > ArriveDistance)
			{
				SetGoal(Home);
				SetState(EHunterState::GoingHome, TEXT("Back to where I was."));
			}
			else
			{
				BeIdle();
			}
		}
		break;
	case EHunterState::GoingHome:
		if (HasArrived())
		{
			BeIdle();
		}
		break;
	case EHunterState::Wandering:
		if (HasArrived() && Clock >= PauseUntil)
		{
			FVector Next;
			if (bHasGoal)
			{
				ClearGoal();
				PauseUntil = Clock + Random.FRandRange(0.5f, 2.f);   // A moment's rest at each place.
			}
			else if (PickPlaceNear(Home, WanderRadius, Next))
			{
				SetGoal(Next);
			}
		}
		break;
	case EHunterState::Patrolling:
		if (PatrolPoints.Num() == 0)
		{
			BeIdle();
		}
		else if (!bHasGoal || HasArrived())
		{
			if (bHasGoal)
			{
				PatrolIndex = (PatrolIndex + 1) % PatrolPoints.Num();
			}
			if (const AActor* Point = PatrolPoints[PatrolIndex % PatrolPoints.Num()].Get())
			{
				SetGoal(Point->GetActorLocation());
			}
		}
		break;
	default:
		break;
	}
}

// ------------------------------------------------------------------ Walking

void UHunterSeekerComponent::Plan()
{
	bNeedPlan = false;
	SincePlan = 0.f;
	PlannedGoal = Goal;
	UHunterGrid* Grid = GetGrid();
	if (!Grid || !GetOwner())
	{
		return;
	}
	Grid->FindPath(GetOwner()->GetActorLocation(), Goal, Route, Path, GetOwner(), bShowSearch);
	PathIndex = FMath::Min(1, Path.Points.Num());
	Grid->ClaimRoute(GetOwner(), Path);
}

void UHunterSeekerComponent::Walk(float DeltaSeconds)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}
	const bool bFast = State == EHunterState::Chasing;
	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->MaxWalkSpeed = bFast ? Behaviour.ChaseSpeed : Behaviour.WalkSpeed;
		}
	}
	if (!bHasGoal || State == EHunterState::GivingUp || State == EHunterState::Idle || Clock < StaggerUntil)
	{
		return;   // Nowhere to go, or still staggering from a shove.
	}
	// Caught it: stand there rather than pressing into it, so the target is never pinned against a wall.
	if (State == EHunterState::Chasing && Target.IsValid() && FVector::Dist(Pawn->GetActorLocation(), Target->GetActorLocation()) <= CatchDistance * 0.75f)
	{
		return;
	}

	// A new plan when asked for, or now and then when the goal has moved.
	SincePlan += DeltaSeconds;
	// A route that stops short is tried again every couple of seconds too: a door may have opened, or a way
	// found shut may have had time to clear.
	if (bNeedPlan || (SincePlan >= Behaviour.ThinkEvery && FVector::Dist(Goal, PlannedGoal) > 50.f)
		|| (!Path.bReachesGoal && SincePlan >= FMath::Max(Behaviour.ThinkEvery, 2.f)))
	{
		Plan();
	}
	if (HasArrived())
	{
		return;
	}

	// Head for the next point of the route; with no route at all, straight for the goal.
	const FVector Here = Pawn->GetActorLocation();
	FVector Next = Goal;
	if (Path.Points.Num() > 0)
	{
		while (PathIndex < Path.Points.Num() - 1 && FVector::Dist2D(Here, Path.Points[PathIndex]) < PointDistance)
		{
			++PathIndex;
		}
		Next = Path.Points[FMath::Min(PathIndex, Path.Points.Num() - 1)];
		if (PathIndex == Path.Points.Num() - 1 && FVector::Dist2D(Here, Next) < PointDistance)
		{
			++PathIndex;   // The end of the route.
			return;
		}
	}
	FVector Direction = Next - Here;
	Direction.Z = 0.0;
	if (!Direction.Normalize())
	{
		return;
	}
	Pawn->AddMovementInput(Direction, 1.f);

	// Turn smoothly to face the way it is going, so its eyes look ahead.
	const float Yaw = FMath::FixedTurn(Pawn->GetActorRotation().Yaw, Direction.Rotation().Yaw, 540.f * DeltaSeconds);
	if (AController* Controller = Pawn->GetController())
	{
		Controller->SetControlRotation(FRotator(0.f, Yaw, 0.f));
	}
	Pawn->SetActorRotation(FRotator(0.f, Yaw, 0.f));

	// Not getting anywhere? Something is in the way.
	if (Clock >= ProgressCheckAt)
	{
		if (FVector::Dist2D(Here, ProgressFrom) < 30.f && Clock >= WaitForDoorUntil && ProgressCheckAt > 0.f)
		{
			Unstick();
		}
		ProgressFrom = Here;
		ProgressCheckAt = Clock + 1.f;
	}
}

void UHunterSeekerComponent::CheckShoved()
{
	ACharacter* Me = Cast<ACharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!bCanBeShoved || !Me || !World || Clock < StaggerUntil)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Player = It->IsValid() ? (*It)->GetPawn() : nullptr;
		if (!Player)
		{
			continue;
		}
		// Touching?
		FVector Away = Me->GetActorLocation() - Player->GetActorLocation();
		Away.Z = 0.0;
		const float Touching = Me->GetSimpleCollisionRadius() + Player->GetSimpleCollisionRadius() + 15.f;
		if (Away.Size() > Touching || !Away.Normalize())
		{
			continue;
		}
		// Pushing this way? A blocked player is not moving, so look at which way it is trying to go.
		const ACharacter* PlayerCharacter = Cast<ACharacter>(Player);
		FVector Push = PlayerCharacter && PlayerCharacter->GetCharacterMovement()
			? PlayerCharacter->GetCharacterMovement()->GetCurrentAcceleration() : Player->GetVelocity();
		Push.Z = 0.0;
		if (!Push.Normalize() || FVector::DotProduct(Push, Away) < 0.5f)
		{
			continue;
		}
		// Shoved aside, out of the player's way rather than along it, so the player gets past; then a stagger.
		FVector Aside = Away - Push * FVector::DotProduct(Away, Push);
		if (Aside.Size() < 0.2f)
		{
			// Head on: pick a side, the same one each time for this hunter.
			Aside = FVector(-Push.Y, Push.X, 0.0) * ((GetTypeHash(Me->GetFName()) & 1u) ? 1.0 : -1.0);
		}
		const FVector Shove = (Aside.GetSafeNormal() * 0.85 + Push * 0.4).GetSafeNormal();
		Me->LaunchCharacter(Shove * ShoveStrength + FVector(0.0, 0.0, 100.0), true, true);
		StaggerUntil = Clock + StaggerTime;
		SetThought(TEXT("Oof!"));
		OnShoved.Broadcast(Player);
		return;
	}
}

void UHunterSeekerComponent::Unstick()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	UHunterGrid* Grid = GetGrid();
	if (!Pawn || !Grid)
	{
		return;
	}
	// What is in front of it?
	const FVector Here = Pawn->GetActorLocation();
	const FVector Ahead = Here + Pawn->GetActorForwardVector() * 80.0;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HunterUnstick), false, Pawn);
	const float Radius = Pawn->GetSimpleCollisionRadius() * 0.8f;
	AActor* InTheWay = GetWorld()->SweepSingleByChannel(Hit, Here, Ahead, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Radius), Params) ? Hit.GetActor() : nullptr;

	if (InTheWay && Behaviour.bCanOpenDoors)
	{
		bool bHasAnswer = false;
		const bool bMayPass = UHunterLibrary::AskHunterCanPass(InTheWay, Pawn, bHasAnswer);
		// Told yes, but still stuck on it a moment ago? Then it is open and in the way (a door leaf swung against
		// the wall, say), so go round it like anything else.
		const bool bAskedBefore = InTheWay == LastAsked.Get() && Clock - LastAskedAt < 6.f;
		if (bHasAnswer && bMayPass && !bAskedBefore)
		{
			LastAsked = InTheWay;
			LastAskedAt = Clock;
			WaitForDoorUntil = Clock + 2.f;   // Give it time to open.
			SetThought(TEXT("Let me through."));
			return;
		}
	}
	// Shut, or stuck on something: keep out of the square ahead for a while and find another way.
	FHunterCell Cell;
	if (Grid->FindCell(Ahead, Cell))
	{
		Grid->BlockColumnFor(Pawn, Cell.Column, 15.f);
	}
	if (Path.Points.IsValidIndex(PathIndex) && Grid->FindCell(Path.Points[PathIndex] + FVector(0.0, 0.0, 50.0), Cell))
	{
		Grid->BlockColumnFor(Pawn, Cell.Column, 15.f);
	}
	SetThought(InTheWay ? TEXT("That way's shut. Another way, then.") : TEXT("I'm stuck. Another way, then."));
	bNeedPlan = true;
}

// ------------------------------------------------------------------ Every frame

void UHunterSeekerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Think(DeltaTime);
	CheckShoved();
	Walk(DeltaTime);
	ShowThought();
	Draw(DeltaTime);
}

void UHunterSeekerComponent::ShowThought()
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent())
	{
		return;
	}
	if (!bShowThought)
	{
		if (ThoughtText)
		{
			ThoughtText->SetVisibility(false);
		}
		return;
	}
	if (!ThoughtText)
	{
		// Words in the world, floating over its head: seen in any build, and in screenshots.
		ThoughtText = NewObject<UTextRenderComponent>(Owner, TEXT("HunterThought"));
		ThoughtText->SetupAttachment(Owner->GetRootComponent());
		ThoughtText->SetHorizontalAlignment(EHTA_Center);
		ThoughtText->SetVerticalAlignment(EVRTA_TextBottom);
		ThoughtText->SetWorldSize(18.f);
		ThoughtText->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ThoughtText->SetCastShadow(false);
		ThoughtText->RegisterComponent();
	}
	ThoughtText->SetVisibility(true);
	ThoughtText->SetText(FText::FromString(Thought));
	ThoughtText->SetTextRenderColor(StateColour(State));
	ThoughtText->SetRelativeLocation(FVector(0.0, 0.0, ThoughtHeight));
	// Turn the words to face whoever is looking.
	const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (Player && Player->PlayerCameraManager)
	{
		ThoughtText->SetWorldRotation(FRotator(0.f, Player->PlayerCameraManager->GetCameraRotation().Yaw + 180.f, 0.f));
	}
}

void UHunterSeekerComponent::Draw(float DeltaSeconds) const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return;
	}
	if (bShowSearch)
	{
		for (const FVector& Looked : Path.Searched)
		{
			DrawDebugPoint(World, Looked + FVector(0.0, 0.0, 5.0), 5.f, FColor(170, 80, 255), false, -1.f);
		}
	}
	if (bShowRoute && bHasGoal && Path.Points.Num() > 0)
	{
		const FColor Colour = StateColour(State);
		FVector From = Owner->GetActorLocation() - FVector(0.0, 0.0, Owner->GetSimpleCollisionHalfHeight() - 10.0);
		for (int32 Index = FMath::Max(PathIndex, 0); Index < Path.Points.Num(); ++Index)
		{
			const FVector To = Path.Points[Index] + FVector(0.0, 0.0, 10.0);
			DrawDebugLine(World, From, To, Colour, false, -1.f, 0, 3.f);
			From = To;
		}
		DrawDebugSphere(World, Goal, 20.f, 8, Colour, false, -1.f);
	}
#endif
}
