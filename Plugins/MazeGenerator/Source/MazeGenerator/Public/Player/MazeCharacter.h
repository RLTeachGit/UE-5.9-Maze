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
class USpringArmComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialParameterCollection;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;
class AMazeCharacter;
class AMazePickup;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnMazeHealthChanged, AMazeCharacter*, Character, float, NewHealth, float, Change);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeCharacterDied, AMazeCharacter*, Character, AActor*, KilledBy);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMazeCharacterRevived, AMazeCharacter*, Character);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeCollected, AMazeCharacter*, Character, AMazePickup*, Pickup);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMazeViewChanged, AMazeCharacter*, Character, EMazeView, NewView);

/**
 * The player for walking around a maze, seen in first person, third person, top down or isometric.
 * It has a capsule collider and walks on the floor, so it cannot fly over or pass through walls.
 *
 * Controls need no setup: WASD or arrow keys to move, mouse to look, Space to jump, and a gamepad's two sticks.
 * V moves to the next view, and Q and E turn the top down and isometric views.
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

	// ----- View -----------------------------------------------------------------------------------------

	/**
	 * Take the view from Project Settings > Plugins > Maze Generator, so every level starts the same way.
	 * Untick to give this character its own View below.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	bool bUseProjectView = true;

	/** How this character sees the game. Only used when Use Project View is off. Set View changes it while playing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (EditCondition = "!bUseProjectView"))
	EMazeView View = EMazeView::FirstPerson;

	/** Let the V key (or clicking in the right stick) move to the next view while playing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	bool bAllowViewSwitching = true;

	/** Third person: how far behind the player the camera sits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (ClampMin = "50.0", UIMax = "1500.0"))
	float ThirdPersonDistance = 350.f;

	/** Third person: how high above the middle of the player the camera looks from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (UIMin = "0.0", UIMax = "300.0"))
	float ThirdPersonHeight = 80.f;

	/** Top down: how high above the player the camera is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (ClampMin = "200.0", UIMax = "5000.0"))
	float TopDownHeight = 1400.f;

	/** Top down: which way is up the screen, in degrees. 0 is along the level's X. Q and E add or take away 90. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	float TopDownTurn = 0.f;

	/** Isometric: how far from the player the camera is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (ClampMin = "200.0", UIMax = "6000.0"))
	float IsometricDistance = 2200.f;

	/** Isometric: how steeply the camera looks down, in degrees. 90 is straight down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (ClampMin = "10.0", ClampMax = "89.0"))
	float IsometricAngle = 50.f;

	/** Isometric: which side the camera looks from, in degrees. Q and E add or take away 90. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	float IsometricTurn = 45.f;

	/** Isometric: the camera's field of view. A narrow one makes far walls look the same size as near ones. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (ClampMin = "5.0", ClampMax = "120.0"))
	float IsometricFieldOfView = 35.f;

	/**
	 * In every view but first person, hide the roof and any floor above the player's head, so the camera can see
	 * down to the player. A Room Level's roof and upper floors are already tagged; for a level built by hand, tag
	 * a roof or ceiling hide_in_playback and each part of an upper floor hide_above_in_playback (the same tags the
	 * Player Tracker uses). Hidden parts still block, so nothing falls through.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	bool bHideWhatIsAbove = true;

	/**
	 * In every view but first person, cut a soft hole in any wall between the camera and the player, so the player
	 * and the enemies near it are always in view. Works on walls whose material uses MF_MazeSeeThrough: a Room
	 * Level's and a Maze's walls do unless you give them a Wall Material of your own.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	bool bSeeThroughWalls = true;

	/** How big the hole is: its radius where the player stands. It narrows towards the camera, so it looks the same size on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View", meta = (ClampMin = "20.0", UIMax = "600.0"))
	float SeeThroughSize = 100.f;

	/** Show the plain body in the views from outside. Turn off once you have given the player a mesh of its own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	bool bShowDefaultBody = true;

	/** The colour of the plain body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Maze Character|View")
	FLinearColor BodyColor = FLinearColor(0.08f, 0.3f, 0.9f);

	/** The view in use: the project's, or this character's own, or the last one Set View chose. */
	UFUNCTION(BlueprintPure, Category = "Maze Character|View")
	EMazeView GetView() const;

	/** Change the view, for example from an options menu. The camera, the keys and the body all follow. */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|View")
	void SetView(EMazeView NewView);

	/** Move to the next view: first person, third person, top down, isometric, then round again. The V key calls this. */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|View")
	void NextView();

	/** Turn the top down or isometric view by 90 degrees to the left (Q) or right (E). */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|View")
	void TurnViewAround(bool bClockwise);

	/** Brings the camera and body up to date. Call it after changing the view settings or Body Color yourself. */
	UFUNCTION(BlueprintCallable, Category = "Maze Character|View")
	void RefreshView();

	/**
	 * Which way "forward" is for walking in the view in use: where you look in first person, away from the
	 * camera in third person, up the screen from above. Flat, and one long.
	 */
	UFUNCTION(BlueprintPure, Category = "Maze Character|View")
	FVector GetWalkForward() const;

	/** Fires when the view changes. */
	UPROPERTY(BlueprintAssignable, Category = "Maze Character|View")
	FOnMazeViewChanged OnViewChanged;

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
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Hides the roof and the floors above the player's head, or shows them again in first person. Runs by itself a few times a second. */
	void UpdateHiddenAbove();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Character")
	TObjectPtr<UCameraComponent> Camera;

	/** Holds the camera behind or above the player in the views from outside. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Character|View")
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** Holds the plain body. Add your own mesh under it, or anywhere, and untick Show Default Body. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Character|View")
	TObjectPtr<USceneComponent> Visuals;

	UPROPERTY(VisibleAnywhere, Category = "Maze Character|View")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Maze Character|View")
	TObjectPtr<UStaticMeshComponent> BodyTop;

	UPROPERTY(VisibleAnywhere, Category = "Maze Character|View")
	TObjectPtr<UStaticMeshComponent> BodyBottom;

	/** A dark band at eye height, so you can see which way the player faces from above. */
	UPROPERTY(VisibleAnywhere, Category = "Maze Character|View")
	TObjectPtr<UStaticMeshComponent> Visor;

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
	void OnNextView(const FInputActionValue& Value);
	void OnTurnLeft(const FInputActionValue& Value);
	void OnTurnRight(const FInputActionValue& Value);

	/** How high the eyes are above the middle of the capsule, and the field of view in every view but isometric. */
	static constexpr float EyeHeight = 64.f;
	static constexpr float FirstPersonFieldOfView = 90.f;

	/** Which way "right" is for walking in the view in use. */
	FVector GetWalkRight() const;

	/** True in the top down and isometric views, where the camera stays still and the player walks across the screen. */
	bool IsViewFromAbove() const;

	/**
	 * True while the game is seen through this character's own camera. Something else may take the view for a
	 * while, such as the Player Tracker's playback; then the holes and hiding are paused, as they belong to this camera.
	 * A Maze Character the player is not looking through, such as a spare one placed in the level, answers false.
	 */
	bool IsSeenThroughMe() const;

	/** Tells the wall material where the camera and the player are, or that the hole is off. */
	void UpdateSeeThrough(bool bOn);

	/** True while this character has the hole on, so only it turns the hole off again. */
	bool bOwnsSeeThrough = false;

	/** The values the wall material reads: MPC_MazeView in the plugin's Materials folder. */
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> ViewCollection;

	/** Shows everything Update Hidden Above hid. */
	void ShowHiddenAbove();

	/** Parts tagged as a roof or an upper floor, found now and then rather than every time. */
	TArray<TWeakObjectPtr<USceneComponent>> RoofParts;
	TArray<TWeakObjectPtr<USceneComponent>> FloorParts;
	double NextPartSearchTime = 0.0;

	/** What this character hid, so only those are shown again. Hidden In Game is used, which the Player Tracker leaves alone. */
	TSet<TWeakObjectPtr<USceneComponent>> HiddenByView;

	FTimerHandle HiddenAboveTimer;

	/** The view the camera was last set up for, so a change can be noticed. */
	EMazeView AppliedView = EMazeView::FirstPerson;
	bool bViewApplied = false;

	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BodyMaterial;

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> MappingContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ForwardAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BackAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LeftAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> RightAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveStickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MouseLookAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookStickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> NextViewAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TurnLeftAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TurnRightAction;
};
