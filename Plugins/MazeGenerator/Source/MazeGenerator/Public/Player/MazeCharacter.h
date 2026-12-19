/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Player/MazeInputSettings.h"
#include "MazeCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;
class AMazeCharacter;
class AMazePickup;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMazeHealthChanged, AMazeCharacter*, Character, float, NewHealth, float, Change);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeCharacterDied, AMazeCharacter*, Character, AActor*, KilledBy);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMazeCharacterRevived, AMazeCharacter*, Character);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeCollected, AMazeCharacter*, Character, AMazePickup*, Pickup);

/**
 * A first-person player for walking around a maze.
 * It has a capsule collider and walks on the floor, so it cannot fly over or pass through walls.
 *
 * Controls need no setup: WASD or arrow keys to move, mouse to look, Space to jump, and a gamepad's two sticks.
 * To use it, set the level's Game Mode to Maze Game Mode, or set this as the Default Pawn Class in your own game mode.
 *
 * Other things in the level tell the player what they do to it, so the player never needs to know what kinds
 * of enemy or pickup exist:
 *  - an enemy, a missile or a trap calls Take Hit with the damage it inflicts,
 *  - a pickup calls Collect with itself, or Heal, or whatever else it is for.
 * The player only decides its own side: Defend says how much of a hit is blocked. Make a Blueprint child and
 * override Defend, Hit Taken, Collect, Healed or Died to change what happens. Left alone, each prints a message.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AMazeCharacter();

	/** Walking speed in units per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character", meta = (ClampMin = "0.0"))
	float WalkSpeed = 600.f;

	/** Whether Space makes the character jump. A normal jump is far too low to clear a maze wall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character")
	bool bAllowJump = true;

	/**
	 * Take the look settings from Project Settings > Plugins > Maze Generator, so every level uses the same ones.
	 * Untick to give this character its own in Look below.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character")
	bool bUseProjectLookSettings = true;

	/** This character's own look settings. Only used when Use Project Look Settings is off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character", meta = (EditCondition = "!bUseProjectLookSettings"))
	FMazeLookSettings Look;

	/** The look settings in use: the project's, or this character's own. */
	UFUNCTION(BlueprintPure, Category = "Maze Character")
	const FMazeLookSettings& GetLookSettings() const;

	/** Changes the look settings while the game is running, for example from an options menu. */
	UFUNCTION(BlueprintCallable, Category = "Maze Character")
	void SetLookSettings(const FMazeLookSettings& NewSettings);

	// ----- Health, hits and pickups ---------------------------------------------------------------------

	/** Health as a percentage. It starts at 100 and may go above it. At 0 the character has died. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|Health", meta = (ClampMin = "0.0"))
	float Health = 100.f;

	/** The most health Heal can give. 0 means no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|Health", meta = (ClampMin = "0.0"))
	float MaxHealth = 0.f;

	/**
	 * How many points of every hit are blocked, from 0 (none) to 1000 (everything).
	 * Set it whenever you like, for example when a shield is picked up. Override Defend for anything cleverer.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|Health", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float Defence = 0.f;

	/**
	 * How many points of damage take away 1 of health. Damage runs from 0 to 1000, so at 10 a hit of 1000
	 * that is not blocked takes 100 health. Raise it to make the player tougher.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|Health", meta = (ClampMin = "0.01"))
	float DamagePerHealthPoint = 10.f;

	/** Print a message on screen for hits, pickups, healing and dying when the event has not been overridden. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|Health")
	bool bPrintMessages = true;

	/**
	 * Tell this character it has been hit. Enemies, missiles and traps call this with their own numbers.
	 * Damage is from 0 to 1000. Description says what it was, such as "Bite" or "Fireball".
	 * Defend is asked how much is blocked, the rest comes off Health, then Hit Taken runs (and Died at 0).
	 * Returns the health lost.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|Health")
	float TakeHit(AActor* From, float Damage, const FString& Description);

	/**
	 * How many points of this hit are blocked. Override it to use a shield, dodge, or defend only against some
	 * attackers. Left alone it returns Defence. Anything from 0 to the damage itself counts.
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "Maze Character|Health")
	float Defend(AActor* From, float Damage, const FString& Description);
	virtual float Defend_Implementation(AActor* From, float Damage, const FString& Description);

	/** Runs after every hit, with what was blocked and what was lost. Left alone it prints a message. */
	UFUNCTION(BlueprintNativeEvent, Category = "Maze Character|Health")
	void HitTaken(AActor* From, float Damage, float Blocked, float HealthLost, const FString& Description);
	virtual void HitTaken_Implementation(AActor* From, float Damage, float Blocked, float HealthLost, const FString& Description);

	/** Runs once when Health reaches 0. Left alone it prints a message. */
	UFUNCTION(BlueprintNativeEvent, Category = "Maze Character|Health")
	void Died(AActor* KilledBy);
	virtual void Died_Implementation(AActor* KilledBy);

	/** Give health back. A health pickup calls this. Returns the health actually gained. */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|Health")
	float Heal(float Amount, AActor* From = nullptr);

	/** Runs after Heal. Left alone it prints a message. */
	UFUNCTION(BlueprintNativeEvent, Category = "Maze Character|Health")
	void Healed(float Amount, AActor* From);
	virtual void Healed_Implementation(float Amount, AActor* From);

	/**
	 * A pickup tells this character it has been collected. The pickup carries its own name, Value and Special Power.
	 * Override it to add to a score or an inventory. Left alone it prints what was picked up.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Maze Character|Health")
	void Collect(AMazePickup* Pickup);
	virtual void Collect_Implementation(AMazePickup* Pickup);

	/**
	 * Health as a number from 0 to 1, ready for a Progress Bar's Percent in a widget.
	 * 1 is Max Health, or 100 when Max Health is 0. Health above that still shows as 1.
	 */
	UFUNCTION(BlueprintPure, Category = "Maze Character|Health")
	float GetHealthFraction() const;

	/** True from the moment Health reaches 0 until Revive is called. Read it anywhere; it is set for you. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Maze Character|Health")
	bool bIsDead = false;

	bool IsDead() const { return bIsDead; }

	/**
	 * Set Health directly, for example from a trap or a cheat. Reaching 0 this way kills the character just as a hit does.
	 * It does not bring a dead character back: use Revive for that.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|Health")
	void SetHealth(float NewHealth, AActor* From = nullptr);

	/**
	 * Bring the character back to life. Anything may call this: a checkpoint, a button, a timer, the level.
	 * Health goes back to what it was when the game started, or to New Health if you give one above 0.
	 * Is Dead becomes false, so the character can walk again, and Revived runs. It also works on a living
	 * character, as a way to reset its health.
	 */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|Health")
	void Revive(float NewHealth = 0.f);

	/** Runs after Revive. Left alone it prints a message. Override to move the player to a checkpoint, for example. */
	UFUNCTION(BlueprintNativeEvent, Category = "Maze Character|Health")
	void Revived();
	virtual void Revived_Implementation();

	/**
	 * May the character walk and jump right now? Looking around is always allowed.
	 * Left alone it says no while Is Dead is true. Override it to change the rule, for example to let a ghost
	 * keep walking, or to freeze the player during a cut scene.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "Maze Character")
	bool CanMove() const;
	virtual bool CanMove_Implementation() const;

	/** Walk in a direction, if Can Move allows it. The keys and the stick use this. */
	UFUNCTION(BlueprintCallable, Category = "Maze Character")
	void Walk(FVector Direction, float Amount = 1.f);

	/** Fires whenever Health changes. Change is negative for a hit. */
	UPROPERTY(BlueprintAssignable, Category = "Maze Character|Health")
	FOnMazeHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Maze Character|Health")
	FOnMazeCharacterDied OnDied;

	UPROPERTY(BlueprintAssignable, Category = "Maze Character|Health")
	FOnMazeCharacterRevived OnRevived;

	/** Fires when a pickup calls Collect. */
	UPROPERTY(BlueprintAssignable, Category = "Maze Character|Health")
	FOnMazeCollected OnCollected;

	/** Puts a line on screen and in the Output Log when Print Messages is on. */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|Health")
	void PrintMessage(const FString& Message, FLinearColor Color = FLinearColor::White) const;

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void NotifyControllerChanged() override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Character")
	TObjectPtr<UCameraComponent> Camera;

private:
	/** Makes the character dead: stops it where it stands and runs Died. */
	void Die(AActor* KilledBy);

	/** Health when the game started, which Revive goes back to. */
	float StartingHealth = 100.f;

	/** Builds the input actions and key mappings in code, so the plugin needs no input assets. */
	void CreateInput();
	void AddInputMapping();

	/** Sets how far up and down this player can look. */
	void ApplyLookLimits();

	/** Turns the view by a number of degrees, keeping within the look limits. */
	void TurnView(double YawDegrees, double PitchDegrees);

	void OnForward(const FInputActionValue& Value);
	void OnBack(const FInputActionValue& Value);
	void OnLeft(const FInputActionValue& Value);
	void OnRight(const FInputActionValue& Value);
	void OnMoveStick(const FInputActionValue& Value);
	void OnMouseLook(const FInputActionValue& Value);
	void OnLookStick(const FInputActionValue& Value);
	void OnJumpPressed(const FInputActionValue& Value);
	void OnJumpReleased(const FInputActionValue& Value);

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> MappingContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ForwardAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BackAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LeftAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> RightAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveStickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MouseLookAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookStickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
};
