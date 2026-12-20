/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Player/MazeCharacter.h"
#include "LockAndKey/MazePickup.h"
#include "Enemies/MazeEnemy.h"
#include "LockAndKey/MazeLock.h"
#include "LockAndKey/MazeDoorMoverComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "MazeCombatTestTypes.generated.h"

/** Test helper: a player that overrides the events the way a Blueprint child would, and writes down what it is told. */
UCLASS(NotBlueprintable, NotPlaceable, HideDropdown)
class AMazeTestPlayer : public AMazeCharacter
{
	GENERATED_BODY()

public:
	TArray<FString> Told;
	/** Blocks this much of every hit from an enemy, and nothing from anything else. */
	float Shield = 0.f;
	bool bMoveWhenDead = false;

	virtual bool CanMove_Implementation() const override { return bMoveWhenDead || Super::CanMove_Implementation(); }

	virtual float Defend_Implementation(AActor* From, float Damage, const FString& Description) override
	{
		return Cast<AMazeEnemy>(From) ? Shield : 0.f;
	}
	virtual void HitTaken_Implementation(AActor* From, float Damage, float Blocked, float HealthLost, const FString& Description) override
	{
		Told.Add(FString::Printf(TEXT("hit:%s:%.0f:%.0f:%.0f"), *Description, Damage, Blocked, HealthLost));
	}
	virtual void Died_Implementation(AActor* KilledBy) override { Told.Add(TEXT("died")); }
	virtual void Healed_Implementation(float Amount, AActor* From) override { Told.Add(FString::Printf(TEXT("healed:%.0f"), Amount)); }
	virtual void Collect_Implementation(AMazePickup* Pickup) override
	{
		Told.Add(FString::Printf(TEXT("collect:%s:%d:%s"), *Pickup->GetPickupName(), Pickup->Value, *Pickup->SpecialPower));
	}

	FString TakeTold()
	{
		const FString Result = FString::Join(Told, TEXT(" "));
		Told.Reset();
		return Result;
	}
};

/** Test helper: a pickup that decides for itself what it does, here healing by its Value. */
UCLASS(NotBlueprintable, NotPlaceable, HideDropdown)
class AMazeTestPotion : public AMazePickup
{
	GENERATED_BODY()

public:
	virtual void ApplyTo_Implementation(AActor* ByWhom) override
	{
		if (AMazeCharacter* Character = Cast<AMazeCharacter>(ByWhom))
		{
			Character->Heal(Value, this);
		}
	}
};

/** Test helper: a door the way a student would first make one, a plain cube under Visuals, the wrong size and half in the floor. */
UCLASS(NotBlueprintable, NotPlaceable, HideDropdown)
class AMazeTestDoor : public AMazeLock
{
	GENERATED_BODY()

public:
	AMazeTestDoor()
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
		Panel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Panel"));
		Panel->SetupAttachment(Visuals);
		Panel->SetStaticMesh(CubeMesh.Object);
		Panel->SetRelativeScale3D(FVector(0.5, 0.5, 0.5));
	}

	/** The panel's box in the door's own space. */
	FBox GetPanelBox() const
	{
		return Panel->CalcBounds(Panel->GetComponentTransform().GetRelativeTransform(GetActorTransform())).GetBox();
	}
	FVector GetTouchAreaScale() const { return TouchArea->GetComponentScale(); }

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Panel;
};

/** Test helper: hears the delegates. */
UCLASS(HideDropdown)
class UMazeCombatListener : public UObject
{
	GENERATED_BODY()

public:
	TArray<FString> Heard;

	UFUNCTION() void Health(AMazeCharacter* Character, float NewHealth, float Change) { Heard.Add(FString::Printf(TEXT("health:%.0f:%.0f"), NewHealth, Change)); }
	UFUNCTION() void Died(AMazeCharacter* Character, AActor* KilledBy) { Heard.Add(TEXT("died")); }
	UFUNCTION() void Revived(AMazeCharacter* Character) { Heard.Add(TEXT("revived")); }
	UFUNCTION() void Collected(AMazeCharacter* Character, AMazePickup* Pickup) { Heard.Add(TEXT("collected")); }
	UFUNCTION() void ViewChanged(AMazeCharacter* Character, EMazeView NewView) { Heard.Add(FString::Printf(TEXT("view:%d"), (int32)NewView)); }
	UFUNCTION() void Attacked(AMazeEnemy* Enemy, AMazeCharacter* Target, float HealthLost) { Heard.Add(FString::Printf(TEXT("attacked:%.0f"), HealthLost)); }
	UFUNCTION() void EnemyHealth(AMazeEnemy* Enemy, float NewHealth, float Change) { Heard.Add(FString::Printf(TEXT("enemyhealth:%.0f:%.0f"), NewHealth, Change)); }
	UFUNCTION() void EnemyDied(AMazeEnemy* Enemy, AActor* KilledBy) { Heard.Add(TEXT("enemydied")); }
	UFUNCTION() void DoorOpening(UMazeDoorMoverComponent* Mover) { Heard.Add(TEXT("opening")); }
	UFUNCTION() void DoorClosing(UMazeDoorMoverComponent* Mover) { Heard.Add(TEXT("closing")); }
	UFUNCTION() void DoorOpened(UMazeDoorMoverComponent* Mover) { Heard.Add(TEXT("opened")); }
	UFUNCTION() void DoorClosed(UMazeDoorMoverComponent* Mover) { Heard.Add(TEXT("closed")); }
	UFUNCTION() void Landed(AMazeProjectile* Projectile, AMazeCharacter* Target) { Heard.Add(TEXT("landed")); }

	FString TakeHeard()
	{
		const FString Result = FString::Join(Heard, TEXT(" "));
		Heard.Reset();
		return Result;
	}
};
