/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterSensesComponent.h"
#include "HunterSensing.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Actor.h"

UHunterSensesComponent::UHunterSensesComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UHunterSensesComponent::OnRegister()
{
	Super::OnRegister();
	if (UHunterSensing* Sensing = GetWorld() ? GetWorld()->GetSubsystem<UHunterSensing>() : nullptr)
	{
		Sensing->AddSenses(this);
	}
}

void UHunterSensesComponent::OnUnregister()
{
	if (UHunterSensing* Sensing = GetWorld() ? GetWorld()->GetSubsystem<UHunterSensing>() : nullptr)
	{
		Sensing->RemoveSenses(this);
	}
	Super::OnUnregister();
}

float UHunterSensesComponent::Now() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

void UHunterSensesComponent::GetEyes(FVector& Location, FRotator& Rotation) const
{
	Location = FVector::ZeroVector;
	Rotation = FRotator::ZeroRotator;
	if (const AActor* Owner = GetOwner())
	{
		// A character's eyes are up in its head; anything else sees from its middle.
		Owner->GetActorEyesViewPoint(Location, Rotation);
		Rotation = Owner->GetActorRotation();   // Which way the body faces, not where a camera points.
	}
}

void UHunterSensesComponent::Say(const FString& Message, const FColor& Color) const
{
	if (!bPrintSenses)
	{
		return;
	}
	const FString Line = FString::Printf(TEXT("%s %s"), GetOwner() ? *GetOwner()->GetActorNameOrLabel() : TEXT("?"), *Message);
	UE_LOG(LogTemp, Display, TEXT("Hunter: %s"), *Line);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, Color, Line);
	}
}

bool UHunterSensesComponent::IsTarget(const AActor* Actor) const
{
	if (!Actor || Actor == GetOwner())
	{
		return false;
	}
	UHunterSensing* Sensing = GetWorld() ? GetWorld()->GetSubsystem<UHunterSensing>() : nullptr;
	if (!Sensing)
	{
		return false;
	}
	TArray<AActor*> Targets;
	Sensing->GetTargets(bSensePlayers, TargetTags, Targets);
	return Targets.Contains(Actor);
}

bool UHunterSensesComponent::HasClearLine(const FVector& From, const FVector& To, const AActor* Other) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HunterSenses), false, GetOwner());
	Params.AddIgnoredActor(Other);
	return !GetWorld()->LineTraceTestByChannel(From, To, ECC_Visibility, Params);
}

bool UHunterSensesComponent::IsInView(const AActor* Target, float Visibility, float& OutDistance) const
{
	FVector Eye;
	FRotator Facing;
	GetEyes(Eye, Facing);
	const FVector Middle = Target->GetActorLocation();
	OutDistance = FVector::Distance(Eye, Middle);
	const float Range = SightRange * Visibility;
	if (!bCanSee || Visibility <= 0.f || OutDistance > Range)
	{
		return false;
	}
	if (SightAngle < 360.f && OutDistance > 1.f)
	{
		const float CosHalf = FMath::Cos(FMath::DegreesToRadians(SightAngle * 0.5f));
		if (FVector::DotProduct(Facing.Vector(), (Middle - Eye) / OutDistance) < CosHalf)
		{
			return false;
		}
	}
	if (!bNeedsLineOfSight)
	{
		return true;
	}
	// Its middle or its head will do: a target half behind a low wall is still seen.
	const FVector Head = Middle + FVector(0.0, 0.0, Target->GetSimpleCollisionHalfHeight() * 0.8);
	return HasClearLine(Eye, Middle, Target) || HasClearLine(Eye, Head, Target);
}

void UHunterSensesComponent::UpdateSenses(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	UHunterSensing* Sensing = World ? World->GetSubsystem<UHunterSensing>() : nullptr;
	AActor* Owner = GetOwner();
	if (!Sensing || !Owner)
	{
		return;
	}

	TArray<AActor*> Targets;
	Sensing->GetTargets(bSensePlayers, TargetTags, Targets);
	Targets.Remove(Owner);

	// Forget targets that have gone from the world.
	for (auto It = States.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It.RemoveCurrent();
		}
	}

	for (AActor* Target : Targets)
	{
		FTargetState& State = States.FindOrAdd(Target);
		const float Visibility = UHunterSensing::GetVisibility(Target);
		const FVector Where = Target->GetActorLocation();

		// ---- Touch: right next to it, whichever way it is facing.
		const bool bTouching = bCanFeel && FVector::Distance(Owner->GetActorLocation(), Where) <= TouchRange;
		if (bTouching && !State.bTouching)
		{
			Say(FString::Printf(TEXT("felt %s"), *Target->GetActorNameOrLabel()), FColor::Orange);
			OnTouched.Broadcast(Target);
		}
		State.bTouching = bTouching;

		// ---- Sight: looking at it for long enough makes it sure.
		float Distance = 0.f;
		const bool bInView = bTouching || IsInView(Target, Visibility, Distance);
		if (bInView)
		{
			State.OutOfViewFor = 0.f;
			if (bTouching)
			{
				State.Awareness = 1.f;
			}
			else
			{
				const float Range = FMath::Max(SightRange * Visibility, 1.f);
				const float TimeNeeded = TimeToNotice * (0.5f + Distance / Range) / FMath::Max(Visibility, 0.05f);
				State.Awareness = TimeNeeded <= 0.f ? 1.f : FMath::Min(1.f, State.Awareness + DeltaSeconds / TimeNeeded);
			}
			if (State.Awareness >= 1.f)
			{
				State.LastKnownLocation = Where;
				State.LastKnownTime = Now();
				if (!State.bSeen)
				{
					State.bSeen = true;
					Say(FString::Printf(TEXT("can see %s"), *Target->GetActorNameOrLabel()), FColor::Green);
					OnTargetSeen.Broadcast(Target, Where);
				}
			}
		}
		else
		{
			State.Awareness = FMath::Max(0.f, State.Awareness - DeltaSeconds / FMath::Max(TimeToNotice * 2.f, 0.01f));
			State.OutOfViewFor += DeltaSeconds;
			// A moment's grace, so a target passing behind a pillar is not lost and found again at once.
			if (State.bSeen && State.OutOfViewFor > 0.2f)
			{
				State.bSeen = false;
				Say(FString::Printf(TEXT("lost sight of %s"), *Target->GetActorNameOrLabel()), FColor::Yellow);
				OnTargetLost.Broadcast(Target, State.LastKnownLocation);
			}
		}
	}
}

void UHunterSensesComponent::HearNoise(const FHunterNoise& Noise)
{
	AActor* Owner = GetOwner();
	if (!bCanHear || !Owner || Noise.Maker == Owner || Noise.Loudness <= 0.f || !GetWorld())
	{
		return;
	}
	FVector Ear;
	FRotator Facing;
	GetEyes(Ear, Facing);
	float Range = HearingRange * Noise.Loudness;
	if (!HasClearLine(Ear, Noise.Location, Noise.Maker))
	{
		Range *= 1.f - WallMuffling;   // Through a wall.
	}
	if (FVector::Distance(Ear, Noise.Location) > Range)
	{
		return;
	}
	LastNoise = Noise;
	bHeardAny = true;
	RecentNoises.Add(Noise);
	// Hearing a target tells it where it is, even out of sight.
	if (Noise.Maker && IsTarget(Noise.Maker))
	{
		FTargetState& State = States.FindOrAdd(Noise.Maker);
		State.LastKnownLocation = Noise.Location;
		State.LastKnownTime = Now();
	}
	Say(FString::Printf(TEXT("heard %s"), Noise.Description.IsEmpty() ? TEXT("a noise") : *Noise.Description), FColor::Cyan);
	OnNoiseHeard.Broadcast(Noise);
}

void UHunterSensesComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SinceSense += DeltaTime;
	if (SinceSense >= SenseInterval)
	{
		UpdateSenses(SinceSense);
		SinceSense = 0.f;
	}

#if ENABLE_DRAW_DEBUG
	const float Time = Now();
	RecentNoises.RemoveAll([Time](const FHunterNoise& Noise) { return Time - Noise.Time > 2.f; });
	UWorld* World = GetWorld();
	if (!bShowSenses || !World || !GetOwner())
	{
		return;
	}
	FVector Eye;
	FRotator Facing;
	GetEyes(Eye, Facing);
	if (bCanSee)
	{
		const float Half = FMath::DegreesToRadians(FMath::Min(SightAngle, 359.f) * 0.5f);
		DrawDebugCone(World, Eye, Facing.Vector(), SightRange, Half, FMath::DegreesToRadians(10.f), 24, FColor(255, 255, 255, 60), false, -1.f, 0, 1.f);
	}
	if (bCanHear)
	{
		DrawDebugCircle(World, GetOwner()->GetActorLocation(), HearingRange, 48, FColor(60, 200, 255), false, -1.f, 0, 1.f, FVector(1, 0, 0), FVector(0, 1, 0), false);
	}
	if (bCanFeel)
	{
		DrawDebugCircle(World, GetOwner()->GetActorLocation(), TouchRange, 24, FColor(255, 150, 30), false, -1.f, 0, 1.f, FVector(1, 0, 0), FVector(0, 1, 0), false);
	}
	for (const TPair<TWeakObjectPtr<AActor>, FTargetState>& Pair : States)
	{
		if (Pair.Key.IsValid() && Pair.Value.Awareness > 0.f)
		{
			DrawDebugLine(World, Eye, Pair.Key->GetActorLocation(), Pair.Value.bSeen ? FColor::Green : FColor::Yellow, false, -1.f, 0, Pair.Value.bSeen ? 3.f : 1.f);
		}
	}
	for (const FHunterNoise& Noise : RecentNoises)
	{
		DrawDebugSphere(World, Noise.Location, 20.f + 20.f * Noise.Loudness, 12, FColor(60, 200, 255), false, -1.f, 0, 1.f);
	}
#endif
}

bool UHunterSensesComponent::IsSeeing(const AActor* Target) const
{
	const FTargetState* State = States.Find(const_cast<AActor*>(Target));
	return State && State->bSeen;
}

TArray<AActor*> UHunterSensesComponent::GetSeenTargets() const
{
	TArray<AActor*> Seen;
	for (const TPair<TWeakObjectPtr<AActor>, FTargetState>& Pair : States)
	{
		if (Pair.Key.IsValid() && Pair.Value.bSeen)
		{
			Seen.Add(Pair.Key.Get());
		}
	}
	return Seen;
}

float UHunterSensesComponent::GetAwareness(const AActor* Target) const
{
	const FTargetState* State = States.Find(const_cast<AActor*>(Target));
	return State ? State->Awareness : 0.f;
}

bool UHunterSensesComponent::GetLastKnownLocation(const AActor* Target, FVector& Location, float& SecondsAgo) const
{
	const FTargetState* State = States.Find(const_cast<AActor*>(Target));
	if (!State || State->LastKnownTime < 0.f)
	{
		return false;
	}
	Location = State->LastKnownLocation;
	SecondsAgo = Now() - State->LastKnownTime;
	return true;
}

bool UHunterSensesComponent::GetLastNoiseHeard(FHunterNoise& Noise) const
{
	if (bHeardAny)
	{
		Noise = LastNoise;
	}
	return bHeardAny;
}
