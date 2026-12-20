/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterTargetComponent.h"
#include "HunterSensing.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UHunterTargetComponent::UHunterTargetComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.05f;
}

void UHunterTargetComponent::OnRegister()
{
	Super::OnRegister();
	if (UHunterSensing* Sensing = GetWorld() ? GetWorld()->GetSubsystem<UHunterSensing>() : nullptr)
	{
		Sensing->AddTarget(this);
	}
}

void UHunterTargetComponent::OnUnregister()
{
	if (UHunterSensing* Sensing = GetWorld() ? GetWorld()->GetSubsystem<UHunterSensing>() : nullptr)
	{
		Sensing->RemoveTarget(this);
	}
	Super::OnUnregister();
}

void UHunterTargetComponent::MakeNoise(float Loudness, const FString& Description)
{
	UWorld* World = GetWorld();
	UHunterSensing* Sensing = World ? World->GetSubsystem<UHunterSensing>() : nullptr;
	if (!Sensing || !GetOwner() || Loudness <= 0.f)
	{
		return;
	}
	FHunterNoise Noise;
	Noise.Location = GetOwner()->GetActorLocation();
	Noise.Loudness = Loudness;
	Noise.Maker = GetOwner();
	Noise.Description = Description;
	Noise.Time = World->GetTimeSeconds();
	Sensing->ReportNoise(Noise);
}

void UHunterTargetComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AActor* Owner = GetOwner();
	if (!Owner || DeltaTime <= 0.f)
	{
		return;
	}

	// A character in the air makes no footsteps, and lands with a thump.
	const ACharacter* Character = Cast<ACharacter>(Owner);
	const bool bFalling = Character && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling();
	if (bWasFalling && !bFalling && LandingLoudness > 0.f)
	{
		MakeNoise(LandingLoudness, TEXT("Landing"));
	}
	bWasFalling = bFalling;

	// How fast it is going, along the ground, from how far it moved: works for anything, not just characters.
	const FVector Location = Owner->GetActorLocation();
	const float Speed = bHaveLastLocation ? FVector::Dist2D(Location, LastLocation) / DeltaTime : 0.f;
	LastLocation = Location;
	bHaveLastLocation = true;

	SinceFootstep += DeltaTime;
	if (bFootsteps && !bFalling && Speed > QuietSpeed && SinceFootstep >= FootstepInterval)
	{
		SinceFootstep = 0.f;
		MakeNoise(FootstepLoudness * FMath::Clamp(Speed / 600.f, 0.f, 2.f), TEXT("Footsteps"));
	}
}
