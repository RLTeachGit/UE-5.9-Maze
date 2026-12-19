/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MazeEnemy.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UWidgetComponent;
class UMaterialInterface;
class UMazeEnemyStatusWidget;
class AMazeCharacter;
class AMazeEnemy;
class AMazeProjectile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMazeEnemyAttacked, AMazeEnemy*, Enemy, AMazeCharacter*, Target, float, HealthLost);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMazeEnemyHealthChanged, AMazeEnemy*, Enemy, float, NewHealth, float, Change);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeEnemyDied, AMazeEnemy*, Enemy, AActor*, KilledBy);

/**
 * A base class for enemies. Put Blueprint children of it in Enemy Classes on a Room Level or Level Setup.
 *
 * An enemy tells the player what it inflicts: when it touches a Maze Character it calls Take Hit on it with
 * its own Attack Power and Attack Description. The player does not need to know what kind of enemy this is.
 * So a new kind of enemy is a new Blueprint child with different numbers, and the player is left alone.
 *
 * It is a Character, so it walks, works with AI Move To, and can be given a mesh in a Blueprint child.
 * It can also fire a Maze Projectile, which tells the player about its own damage when it lands.
 *
 * An enemy can be hit too, in the same way as the player: whatever hits it calls Take Hit on it with a damage
 * from 0 to 1000. Override Defend, Hit Taken or Died in a Blueprint child to change what happens.
 *
 * Until you give it a mesh it is a red capsule. Its name and a health bar float above it.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	AMazeEnemy();

	/** The name shown above it and used in messages. Leave empty to use the class name, such as Rat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	FString EnemyName;

	/** Enemy Name, or the class name when that is empty. */
	UFUNCTION(BlueprintPure, Category = "Enemy")
	FString GetEnemyName() const;

	// ----- Health ---------------------------------------------------------------------------------------

	/** Health now. At 0 the enemy has died. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Health", meta = (ClampMin = "0.0"))
	float Health = 100.f;

	/** A full health bar. Heal never goes above it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Health", meta = (ClampMin = "1.0"))
	float MaxHealth = 100.f;

	/** How many points of every hit are blocked, from 0 (none) to 1000 (everything). Override Defend for anything cleverer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Health", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float Defence = 0.f;

	/** How many points of damage take away 1 of health. At 10, a hit of 1000 that is not blocked takes 100. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Health", meta = (ClampMin = "0.01"))
	float DamagePerHealthPoint = 10.f;

	/** Remove the enemy from the level when it dies. Turn off to play your own ending in Died. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Health")
	bool bDestroyWhenDead = true;

	/** Print a message on screen for hits and dying when the event has not been overridden. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Health")
	bool bPrintMessages = true;

	/**
	 * Tell this enemy it has been hit. Whatever hits it calls this with its own numbers: damage from 0 to 1000
	 * and a description such as "Sword". Defend is asked how much is blocked, the rest comes off Health,
	 * then Hit Taken runs (and Died at 0). Returns the health lost.
	 */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Health")
	float TakeHit(AActor* From, float Damage, const FString& Description);

	/** How many points of this hit are blocked. Left alone it returns Defence. */
	UFUNCTION(BlueprintNativeEvent, Category = "Enemy|Health")
	float Defend(AActor* From, float Damage, const FString& Description);
	virtual float Defend_Implementation(AActor* From, float Damage, const FString& Description);

	/** Runs after every hit. Left alone it prints a message. */
	UFUNCTION(BlueprintNativeEvent, Category = "Enemy|Health")
	void HitTaken(AActor* From, float Damage, float Blocked, float HealthLost, const FString& Description);
	virtual void HitTaken_Implementation(AActor* From, float Damage, float Blocked, float HealthLost, const FString& Description);

	/** Runs once when Health reaches 0. Left alone it prints a message. The enemy is then removed if Destroy When Dead is on. */
	UFUNCTION(BlueprintNativeEvent, Category = "Enemy|Health")
	void Died(AActor* KilledBy);
	virtual void Died_Implementation(AActor* KilledBy);

	/** Give health back, up to Max Health. Returns the health actually gained. */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Health")
	float Heal(float Amount);

	UFUNCTION(BlueprintPure, Category = "Enemy|Health")
	bool IsDead() const { return bDead; }

	/** Health as a part of Max Health, from 0 to 1. What the health bar shows. */
	UFUNCTION(BlueprintPure, Category = "Enemy|Health")
	float GetHealthFraction() const;

	/** Fires whenever Health changes. Change is negative for a hit. */
	UPROPERTY(BlueprintAssignable, Category = "Enemy|Health")
	FOnMazeEnemyHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Enemy|Health")
	FOnMazeEnemyDied OnDied;

	// ----- Look -----------------------------------------------------------------------------------------

	/** Show the plain capsule body. Turn off once you have given the enemy a mesh of its own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Look")
	bool bShowDefaultBody = true;

	/** The colour of the plain capsule body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Look")
	FLinearColor BodyColor = FLinearColor(0.85f, 0.05f, 0.05f);

	/** Show the name and health bar above the enemy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Look")
	bool bShowStatus = true;

	/** The widget that draws the name and health bar. Change it to a Widget Blueprint based on Maze Enemy Status Widget to restyle them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Look")
	TSubclassOf<UMazeEnemyStatusWidget> StatusWidgetClass;

	/** How far above the middle of the enemy the name and bar float. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Look")
	float StatusHeight = 125.f;

	/** Brings the body, name and bar up to date. Call it after changing Enemy Name, Health or the look settings yourself. */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Look")
	void RefreshLook();

	// ----- Attacking ------------------------------------------------------------------------------------

	/** The damage one attack inflicts, from 0 to 1000. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float AttackPower = 100.f;

	/** What the attack is called in messages, such as "Bite". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	FString AttackDescription = TEXT("Attack");

	/** Attack by itself when it touches the player. Turn off to attack only when your Blueprint calls Attack. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	bool bAttackOnTouch = true;

	/** Seconds between touch attacks while it stays in contact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy", meta = (ClampMin = "0.05"))
	float AttackCooldown = 1.f;

	/** Only attack characters controlled by a player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	bool bOnlyAttackPlayers = true;

	/** What Fire launches. Make a Blueprint child of Maze Projectile to give it its own look and damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	TSubclassOf<AMazeProjectile> ProjectileClass;

	/**
	 * Attack this character now: tells it to Take Hit with this enemy's Attack Power and Attack Description.
	 * Returns the health the target lost. Does not wait for the cooldown.
	 */
	UFUNCTION(BlueprintCallable, Category = "Enemy")
	float Attack(AMazeCharacter* Target);

	/**
	 * Launch a projectile of Projectile Class towards the target (straight ahead if there is none).
	 * The projectile carries its own damage and tells the player when it lands. Returns the projectile.
	 */
	UFUNCTION(BlueprintCallable, Category = "Enemy")
	AMazeProjectile* Fire(AActor* Target);

	/** The first Maze Character that this enemy is touching and may attack, or none. */
	UFUNCTION(BlueprintPure, Category = "Enemy")
	AMazeCharacter* GetTouchedTarget() const;

	/** Runs after each attack, for sounds, animation and so on. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy", meta = (DisplayName = "Attack Landed"))
	void ReceiveAttackLanded(AMazeCharacter* Target, float HealthLost);

	UPROPERTY(BlueprintAssignable, Category = "Enemy")
	FOnMazeEnemyAttacked OnAttacked;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The plain body: a cylinder with a ball at each end, the size of the collision capsule. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<UStaticMeshComponent> BodyTop;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<UStaticMeshComponent> BodyBottom;

	/** Holds the name and health bar. It turns to face the player. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<UWidgetComponent> Status;

	/** Touching this is what counts as touching the enemy. A little bigger than the capsule. Resize it to change the reach. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<USphereComponent> AttackArea;

	/** A movable point to hang meshes on that are not the character's own mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<USceneComponent> Visuals;

private:
	UFUNCTION()
	void HandleAreaOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	bool MayAttack(const AMazeCharacter* Target) const;

	/** Attacks whoever is being touched, then waits for the cooldown and tries again while still in contact. */
	void TouchAttack();

	void PrintMessage(const FString& Message, FLinearColor Color) const;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BodyMaterial;

	FTimerHandle CooldownTimer;
	bool bDead = false;
};
