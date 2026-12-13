/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MazePickup.generated.h"

class USphereComponent;
class AMazePickup;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazePickedUp, AMazePickup*, Pickup, AActor*, ByWhom);

/**
 * Something the player collects by touching it. Make a Blueprint child, give it a mesh,
 * and use the Picked Up event to decide what collecting it does (score, health, sound...).
 * Maze Key is a pickup that also opens locks.
 *
 * Touching works with ANY collider on the actor that generates overlap events, so a child
 * Blueprint can add its own box or capsule instead of using the default sphere.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazePickup : public AActor
{
	GENERATED_BODY()

public:
	AMazePickup();

	/** Collect this when something touches it. Turn off to collect it yourself by calling Pick Up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	bool bPickUpOnTouch = true;

	/** Only react to pawns controlled by a player. Turn off to let anything (AI, physics objects) touch it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	bool bOnlyPlayers = true;

	/** Remove the actor from the level once collected. When off, it is hidden and can be brought back with Put Back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	bool bDestroyWhenPickedUp = true;

	/** Show this on the maze map (it is given the show_on_map tag) until it is collected. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	bool bShowOnMap = true;

	/** Collect this now. Returns false if it was already collected or Can Be Picked Up said no. */
	UFUNCTION(BlueprintCallable, Category = "Pickup")
	bool PickUp(AActor* ByWhom);

	/** Put a collected pickup back in the level, visible and touchable again. Does nothing if it was destroyed. */
	UFUNCTION(BlueprintCallable, Category = "Pickup")
	void PutBack();

	UFUNCTION(BlueprintPure, Category = "Pickup")
	bool IsPickedUp() const { return bPickedUp; }

	/** Override to refuse a pickup, for example when the player's inventory is full. */
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "Pickup")
	bool CanBePickedUp(AActor* ByWhom) const;
	virtual bool CanBePickedUp_Implementation(AActor* ByWhom) const { return true; }

	/** Fires when this is collected. */
	UPROPERTY(BlueprintAssignable, Category = "Pickup")
	FOnMazePickedUp OnPickedUp;

	/** Blueprint event version of On Picked Up, for Blueprint children. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Pickup", meta = (DisplayName = "Picked Up"))
	void ReceivePickedUp(AActor* ByWhom);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void NotifyActorBeginOverlap(AActor* OtherActor) override;

protected:
	/** Is this an actor we should react to when it touches us? */
	bool IsAllowedToucher(const AActor* Other) const;

	/** Called when something allowed touches the pickup. Keys override this to work as triggers. */
	virtual void HandleTouched(AActor* ByWhom);

	/** C++ hook that runs just before the Picked Up events. Keys use it to join the Key Ring. */
	virtual void HandlePickedUp(AActor* ByWhom) {}

	void SetInWorld(bool bInWorld);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<USceneComponent> SceneRoot;

	/** The default touch area. Resize it, or add your own collider in a Blueprint child. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<USphereComponent> Collider;

private:
	bool bPickedUp = false;
};
