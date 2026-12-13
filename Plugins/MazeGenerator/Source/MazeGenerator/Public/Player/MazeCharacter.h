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

/**
 * A first-person player for walking around a maze.
 * It has a capsule collider and walks on the floor, so it cannot fly over or pass through walls.
 *
 * Controls need no setup: WASD or arrow keys to move, mouse to look, Space to jump, and a gamepad's two sticks.
 * To use it, set the level's Game Mode to Maze Game Mode, or set this as the Default Pawn Class in your own game mode.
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

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void NotifyControllerChanged() override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Maze Character")
	TObjectPtr<UCameraComponent> Camera;

private:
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
