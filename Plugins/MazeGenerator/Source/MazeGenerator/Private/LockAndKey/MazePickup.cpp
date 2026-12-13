/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazePickup.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Pawn.h"

namespace
{
	const FName PickupMapTagName(TEXT("show_on_map"));
}

AMazePickup::AMazePickup()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Collider = CreateDefaultSubobject<USphereComponent>(TEXT("Collider"));
	Collider->SetupAttachment(SceneRoot);
	Collider->InitSphereRadius(60.f);
	// Touch only: the player walks through it rather than bumping into it.
	Collider->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Collider->SetGenerateOverlapEvents(true);
	Collider->SetCanEverAffectNavigation(false);
}

void AMazePickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (bShowOnMap)
	{
		Tags.AddUnique(PickupMapTagName);
	}
	else
	{
		Tags.Remove(PickupMapTagName);
	}
}

bool AMazePickup::IsAllowedToucher(const AActor* Other) const
{
	if (!Other || Other == this)
	{
		return false;
	}
	if (!bOnlyPlayers)
	{
		return true;
	}
	const APawn* Pawn = Cast<APawn>(Other);
	return Pawn && Pawn->IsPlayerControlled();
}

void AMazePickup::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);
	if (!bPickedUp && IsAllowedToucher(OtherActor))
	{
		HandleTouched(OtherActor);
	}
}

void AMazePickup::HandleTouched(AActor* ByWhom)
{
	if (bPickUpOnTouch)
	{
		PickUp(ByWhom);
	}
}

bool AMazePickup::PickUp(AActor* ByWhom)
{
	if (bPickedUp || !CanBePickedUp(ByWhom))
	{
		return false;
	}
	bPickedUp = true;
	SetInWorld(false);

	HandlePickedUp(ByWhom);
	ReceivePickedUp(ByWhom);
	OnPickedUp.Broadcast(this, ByWhom);

	if (bDestroyWhenPickedUp)
	{
		Destroy();
	}
	return true;
}

void AMazePickup::PutBack()
{
	if (!bPickedUp || IsActorBeingDestroyed())
	{
		return;
	}
	bPickedUp = false;
	SetInWorld(true);
}

void AMazePickup::SetInWorld(bool bInWorld)
{
	// Hidden actors are also left off the maze map.
	SetActorHiddenInGame(!bInWorld);
	SetActorEnableCollision(bInWorld);
}
