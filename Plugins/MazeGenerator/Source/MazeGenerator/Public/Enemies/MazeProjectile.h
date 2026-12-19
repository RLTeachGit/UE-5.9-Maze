/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MazeProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class AMazeCharacter;
class AMazeProjectile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeProjectileHit, AMazeProjectile*, Projectile, AMazeCharacter*, Target);

/**
 * Something an enemy fires: a missile, a fireball, an arrow.
 *
 * It flies straight ahead. When it reaches a Maze Character it tells that character to Take Hit with this
 * projectile's own Damage and Description, then disappears. It also disappears when it hits a wall.
 * Make a Blueprint child to give it its own look and numbers, and set it as an enemy's Projectile Class.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeProjectile : public AActor
{
	GENERATED_BODY()

public:
	AMazeProjectile();

	/** The damage it inflicts when it lands, from 0 to 1000. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float Damage = 100.f;

	/** What it is called in messages, such as "Fireball". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	FString Description = TEXT("Missile");

	/** Flying speed in units per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile", meta = (ClampMin = "0.0"))
	float Speed = 1500.f;

	/** Seconds before it disappears if it hits nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile", meta = (ClampMin = "0.1"))
	float LifeTime = 5.f;

	/** Only hit characters controlled by a player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	bool bOnlyHitPlayers = true;

	/**
	 * What this projectile does to the character it reached. The projectile decides, not the player.
	 * Left alone it tells the character to Take Hit with Damage and Description. Override it in a Blueprint
	 * child for something else, such as a dart that slows the player.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Projectile")
	void ApplyTo(AMazeCharacter* Target);
	virtual void ApplyTo_Implementation(AMazeCharacter* Target);

	/** Fires when it reaches a character, just before it disappears. */
	UPROPERTY(BlueprintAssignable, Category = "Projectile")
	FOnMazeProjectileHit OnHitCharacter;

	virtual void NotifyActorBeginOverlap(AActor* OtherActor) override;

protected:
	virtual void BeginPlay() override;

	/** The part that hits things. Also the root, so it is what moves. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USphereComponent> Collider;

	/** A movable point to hang your own meshes and effects on. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USceneComponent> Visuals;

	/** A small ball so it can be seen. Change the mesh, or hide it, in a Blueprint child. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> Ball;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> Movement;

private:
	UFUNCTION()
	void HandleStopped(const FHitResult& ImpactResult);

	bool bLanded = false;
};
