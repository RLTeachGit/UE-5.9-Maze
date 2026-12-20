/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Engine/EngineTypes.h"
#include "MazeDoorMoverComponent.generated.h"

class AMazeLock;
class UPrimitiveComponent;
class UMazeDoorMoverComponent;

/** How a Maze Door Mover opens the thing it hangs under. */
UENUM(BlueprintType)
enum class EMazeDoorMode : uint8
{
	/** Swing round a hinge, like a room door. */
	Rotate,
	/** Slide out of the way, like a lift door or a portcullis. */
	Slide,
	/** Shrink away to nothing. */
	Scale
};

/** A direction to slide in. Left and right are as seen from inside the room, looking out through the doorway. */
UENUM(BlueprintType)
enum class EMazeDoorDirection : uint8
{
	Up,
	Down,
	Left,
	Right,
	/** Out of the room, along the door's forward (X) direction. */
	Forward,
	/** Into the room. */
	Back
};

/** A place on the door: where its hinge is, or where it shrinks towards. Left and right are as seen from inside the room. */
UENUM(BlueprintType)
enum class EMazeDoorSide : uint8
{
	/** The middle of the door. */
	Centre,
	Left,
	Right,
	Top,
	Bottom,
	/** Wherever this component has been moved to in the Blueprint. */
	ThisComponent UMETA(DisplayName = "Where This Component Is")
};

/** The line a rotating door turns round. */
UENUM(BlueprintType)
enum class EMazeDoorAxis : uint8
{
	/** Through the wall. A door turning round this spins like a wheel. */
	X,
	/** Across the doorway. With the hinge at the top, this lifts like a garage door. */
	Y,
	/** Straight up. This is an ordinary door. */
	Z
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnMazeDoorMoved, UMazeDoorMoverComponent*, Mover);

/**
 * Opens and closes a door. Add it below your door mesh in a Blueprint and it moves that mesh: swinging it,
 * sliding it or shrinking it away. Closing is the same movement backwards.
 *
 * It tells its actor when it sets off and when it has finished: select the component and add the
 * On Started Opening, On Opened, On Started Closing or On Closed event.
 * On a Maze Lock nothing needs wiring at all: it opens when the lock is unlocked and closes when it is locked.
 *
 * One mover per mesh. To move two meshes, for example a pair of doors, give each mesh its own mover.
 */
UCLASS(ClassGroup = "Maze", meta = (BlueprintSpawnableComponent, DisplayName = "Maze Door Mover"))
class MAZEGENERATOR_API UMazeDoorMoverComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UMazeDoorMoverComponent();

	/** How the door opens. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	EMazeDoorMode Mode = EMazeDoorMode::Rotate;

	/** Seconds to open or close. 0 is instant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door", meta = (ClampMin = "0", UIMax = "5"))
	float Duration = 1.f;

	/** Start and stop gently. Off, the door moves at a steady speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bSmooth = true;

	/** Be open when the game starts. On a Maze Lock that Follow Lock is watching, the lock decides instead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bStartOpen = false;

	/** On a Maze Lock: open when it is unlocked and close when it is locked, with nothing to wire up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bFollowLock = true;

	/** Let things pass through the door while it is fully open. A door that has shrunk away never blocks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door")
	bool bNoCollisionWhenOpen = false;

	// ---- Rotate ----

	/** The line the door turns round. Z is an ordinary door. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Rotate", meta = (EditCondition = "Mode == EMazeDoorMode::Rotate"))
	EMazeDoorAxis Axis = EMazeDoorAxis::Z;

	/** How far it turns, in degrees. With the hinge on the left, 90 swings into the room. Use a minus number to swing the other way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Rotate", meta = (EditCondition = "Mode == EMazeDoorMode::Rotate", ClampMin = "-360", ClampMax = "360"))
	float Angle = 90.f;

	/** Where the hinge is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Rotate", meta = (EditCondition = "Mode == EMazeDoorMode::Rotate"))
	EMazeDoorSide Hinge = EMazeDoorSide::Left;

	/**
	 * Swing away from whoever opens the door, so it never opens into them. When this decides the direction,
	 * the sign of Angle is ignored. Used when a Maze Lock is unlocked by someone, and by Open Away From.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Rotate", meta = (EditCondition = "Mode == EMazeDoorMode::Rotate"))
	bool bOpenAwayFromOpener = true;

	// ---- Slide ----

	/** Which way it slides. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Slide", meta = (EditCondition = "Mode == EMazeDoorMode::Slide"))
	EMazeDoorDirection Direction = EMazeDoorDirection::Up;

	/** How far it slides. 0 slides by the door's own size, which is just enough to clear the doorway. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Slide", meta = (EditCondition = "Mode == EMazeDoorMode::Slide", ClampMin = "0"))
	float Distance = 0.f;

	// ---- Scale ----

	/** Shrink through the wall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Scale", meta = (EditCondition = "Mode == EMazeDoorMode::Scale", DisplayName = "Shrink X (Thickness)"))
	bool bShrinkX = false;

	/** Shrink across the doorway. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Scale", meta = (EditCondition = "Mode == EMazeDoorMode::Scale", DisplayName = "Shrink Y (Width)"))
	bool bShrinkY = false;

	/** Shrink downwards or upwards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Scale", meta = (EditCondition = "Mode == EMazeDoorMode::Scale", DisplayName = "Shrink Z (Height)"))
	bool bShrinkZ = true;

	/** The place that stays still while the rest shrinks towards it. Bottom sinks into the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Scale", meta = (EditCondition = "Mode == EMazeDoorMode::Scale"))
	EMazeDoorSide ShrinkTowards = EMazeDoorSide::Centre;

	// ---- Doing it ----

	/** Start opening. Does nothing if it is already open. */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void Open();

	/**
	 * Start opening, swinging away from an actor so the door does not open into them.
	 * Only a rotating door that is shut can choose its direction; otherwise this is the same as Open.
	 */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void OpenAwayFrom(AActor* Opener);

	/** Start closing. Does nothing if it is already closed. */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void Close();

	/** Open if it is closed or closing, close if it is open or opening. */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void Toggle();

	/** Jump straight to a position: 0 is closed, 1 is open. No events fire. */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void SetOpenAmount(float Amount);

	/** 0 is closed, 1 is open. */
	UFUNCTION(BlueprintPure, Category = "Door")
	float GetOpenAmount() const { return OpenAmount; }

	/** True once it has finished opening. */
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsOpen() const { return OpenAmount >= 1.f; }

	/** True once it has finished closing, and before it has ever moved. */
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsClosed() const { return OpenAmount <= 0.f; }

	/** True while it is on its way. */
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsMoving() const { return bMoving; }

	/** The component being moved: the one this hangs under. */
	UFUNCTION(BlueprintPure, Category = "Door")
	USceneComponent* GetDoor() const { return GetAttachParent(); }

	/** Fires the moment the door starts to open, including when it turns round half way through closing. Good for a sound. */
	UPROPERTY(BlueprintAssignable, Category = "Door")
	FOnMazeDoorMoved OnStartedOpening;

	/** Fires the moment the door starts to close, including when it turns round half way through opening. */
	UPROPERTY(BlueprintAssignable, Category = "Door")
	FOnMazeDoorMoved OnStartedClosing;

	/** Fires when the door has finished opening. */
	UPROPERTY(BlueprintAssignable, Category = "Door")
	FOnMazeDoorMoved OnOpened;

	/** Fires when the door has finished closing. */
	UPROPERTY(BlueprintAssignable, Category = "Door")
	FOnMazeDoorMoved OnClosed;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleUnlocked(AMazeLock* Lock, FName KeyId, AActor* ByWhom);

	UFUNCTION()
	void HandleLocked(AMazeLock* Lock);

	/** Puts the door where it starts, the first time anything is asked of it. */
	void EnsureStarted();
	/** Remembers where the closed door is, and works out the hinge from it. */
	void CaptureClosed();
	void MoveTowards(bool bOpen, float NewTurnSign = 1.f);
	/** Puts the door at a position between closed (0) and open (1). */
	void Apply(float Amount);
	FVector FindSide(EMazeDoorSide Side) const;

	float OpenAmount = 0.f;
	bool bMoving = false;
	bool bOpening = false;
	bool bStarted = false;

	/** The closed door, in the space of whatever it is attached to. */
	FTransform Closed = FTransform::Identity;
	/** The space the door moves in, as it was when the door was last measured. */
	FTransform ClosedSpaceToWorld = FTransform::Identity;
	/** 1 to turn the way Angle says, -1 to turn the other way. Chosen when the door sets off from closed. */
	float TurnSign = 1.f;
	FBox ClosedBox = FBox(ForceInit);
	FVector Pivot = FVector::ZeroVector;
	bool bHasClosed = false;

	/** Collision that was switched off while the door is open, to put back when it closes. */
	TMap<TWeakObjectPtr<UPrimitiveComponent>, TEnumAsByte<ECollisionEnabled::Type>> SavedCollision;
	/** Parts hidden while the door has shrunk away, to show again when it comes back. */
	TArray<TWeakObjectPtr<USceneComponent>> HiddenParts;
	bool bPassable = false;
	bool bHidden = false;
};
