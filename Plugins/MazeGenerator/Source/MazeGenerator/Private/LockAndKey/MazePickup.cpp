/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazePickup.h"
#include "Player/MazeCharacter.h"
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

	// The root is the actor's origin and cannot be moved in a Blueprint child. This can.
	Visuals = CreateDefaultSubobject<USceneComponent>(TEXT("Visuals"));
	Visuals->SetupAttachment(SceneRoot);

	Collider = CreateDefaultSubobject<USphereComponent>(TEXT("Collider"));
	// On Visuals, so lifting the model off the floor lifts the touch area with it.
	Collider->SetupAttachment(Visuals);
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
	ApplyTo(ByWhom);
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

FString AMazePickup::GetPickupName() const
{
	if (!PickupName.IsEmpty())
	{
		return PickupName;
	}
	FString Name = GetClass()->GetName();
	Name.RemoveFromEnd(TEXT("_C"));
	return Name;
}

void AMazePickup::ApplyTo_Implementation(AActor* ByWhom)
{
	if (AMazeCharacter* Character = Cast<AMazeCharacter>(ByWhom))
	{
		Character->Collect(this);
	}
}
