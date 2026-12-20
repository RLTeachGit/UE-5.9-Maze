/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterSensing.h"
#include "HunterSensesComponent.h"
#include "HunterTargetComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void UHunterSensing::ReportNoise(const FHunterNoise& Noise)
{
	// The noise is told to everyone. It is each one's own business whether it heard it.
	for (UHunterSensesComponent* Listener : GetAllSenses())
	{
		Listener->HearNoise(Noise);
	}
}

void UHunterSensing::AddSenses(UHunterSensesComponent* InSenses)
{
	Senses.AddUnique(InSenses);
}

void UHunterSensing::RemoveSenses(UHunterSensesComponent* InSenses)
{
	Senses.Remove(InSenses);
}

void UHunterSensing::AddTarget(UHunterTargetComponent* Target)
{
	Targets.AddUnique(Target);
}

void UHunterSensing::RemoveTarget(UHunterTargetComponent* Target)
{
	Targets.Remove(Target);
}

TArray<UHunterSensesComponent*> UHunterSensing::GetAllSenses() const
{
	TArray<UHunterSensesComponent*> Result;
	for (const TWeakObjectPtr<UHunterSensesComponent>& Entry : Senses)
	{
		if (Entry.IsValid())
		{
			Result.Add(Entry.Get());
		}
	}
	return Result;
}

float UHunterSensing::GetVisibility(const AActor* Actor)
{
	const UHunterTargetComponent* Target = Actor ? Actor->FindComponentByClass<UHunterTargetComponent>() : nullptr;
	return Target ? FMath::Clamp(Target->Visibility, 0.f, 1.f) : 1.f;
}

void UHunterSensing::GetTargets(bool bPlayers, const TArray<FName>& Tags, TArray<AActor*>& OutTargets)
{
	OutTargets.Reset();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (bPlayers)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APawn* Pawn = It->IsValid() ? (*It)->GetPawn() : nullptr)
			{
				OutTargets.AddUnique(Pawn);
			}
		}
	}
	for (const TWeakObjectPtr<UHunterTargetComponent>& Entry : Targets)
	{
		if (Entry.IsValid() && Entry->bHunted && Entry->GetOwner())
		{
			OutTargets.AddUnique(Entry->GetOwner());
		}
	}
	if (Tags.Num() > 0)
	{
		// Looking through every actor is slow, so the tagged ones are gathered twice a second at most.
		const double Time = World->GetTimeSeconds();
		bool bMissing = false;
		for (const FName& Tag : Tags)
		{
			bMissing |= !Tagged.Contains(Tag);
		}
		if (bMissing || Time - TaggedTime >= 0.5 || Time < TaggedTime)
		{
			TaggedTime = Time;
			for (const FName& Tag : Tags)
			{
				Tagged.FindOrAdd(Tag).Reset();
			}
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				for (TPair<FName, TArray<TWeakObjectPtr<AActor>>>& Pair : Tagged)
				{
					if (It->ActorHasTag(Pair.Key))
					{
						Pair.Value.Add(*It);
					}
				}
			}
		}
		for (const FName& Tag : Tags)
		{
			for (const TWeakObjectPtr<AActor>& Actor : Tagged.FindChecked(Tag))
			{
				if (Actor.IsValid())
				{
					OutTargets.AddUnique(Actor.Get());
				}
			}
		}
	}
}
