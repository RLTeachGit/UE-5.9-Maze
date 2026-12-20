/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "LockAndKey/MazeLock.h"
#include "MazeDoor.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMazeDoorMoverComponent;

/** How a Maze Door opens. */
UENUM(BlueprintType)
enum class EMazeDoorOpening : uint8
{
	/** Swings on its hinges. */
	Swing,
	/** Slides sideways into the wall, towards the side the hinges would be on. It has no hinges. */
	SlideSideways,
	/** Slides straight up, like a shutter. It has no hinges. */
	SlideUp,
	/** Leaves the Mover component alone, so you can set it up yourself. */
	Custom UMETA(DisplayName = "Custom (set up the Mover yourself)")
};

/** Whether a Maze Door is one door or a pair. */
UENUM(BlueprintType)
enum class EMazeDoorLeaves : uint8
{
	/** One door across the whole doorway. */
	Single,
	/** A pair of doors that meet in the middle. */
	Double,
	/** A pair in a wide doorway, one door in a narrow one. See Double From Width. */
	DoubleIfWide UMETA(DisplayName = "Double If Wide")
};

/**
 * A ready-made door: a painted steel door in a frame, with a glass window, a handle and hinges.
 * It is a Maze Lock, so it stays shut until the right key is used, then swings open by itself.
 *
 * Use it as it is (set it as a Room Level's Door Class, or drag it into a doorway), or make a Blueprint
 * child to change its colours, its window and its Key Id. It is built from stretched cubes, so it has no
 * mesh of its own to import. Give it a Glass Material to see the pane; without one the window is an open hole
 * that still stops the player.
 *
 * A Room Level sizes it to each doorway. Every part is laid out again at the new size, so the frame, handle
 * and window keep their proportions however wide the doorway is.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API AMazeDoor : public AMazeLock
{
	GENERATED_BODY()

public:
	AMazeDoor();

	// ---- Size ----

	/** Width of the opening the door fills, frame included. A Room Level sets this for you. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Size", meta = (ClampMin = "20"))
	float DoorWidth = 100.f;

	/** Height of the opening the door fills, frame included. A Room Level sets this for you. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Size", meta = (ClampMin = "20"))
	float DoorHeight = 220.f;

	/** How deep the frame is: the thickness of the wall it sits in. A Room Level sets this for you. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Size", meta = (ClampMin = "1"))
	float FrameDepth = 25.f;

	/** Width of the frame's bars. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Size", meta = (ClampMin = "0", UIMax = "20"))
	float FrameWidth = 5.f;

	/** Thickness of the door itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Size", meta = (ClampMin = "1", UIMax = "20"))
	float LeafThickness = 5.f;

	// ---- Window ----

	/** Cut a window in the door. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Window")
	bool bWindow = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Window", meta = (EditCondition = "bWindow", ClampMin = "5"))
	float WindowWidth = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Window", meta = (EditCondition = "bWindow", ClampMin = "5"))
	float WindowHeight = 45.f;

	/** Height of the bottom of the window above the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Window", meta = (EditCondition = "bWindow", ClampMin = "0"))
	float WindowBottom = 140.f;

	/** What the pane is made of. Use a translucent material. With none, the pane is not drawn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Window", meta = (EditCondition = "bWindow"))
	TObjectPtr<UMaterialInterface> GlassMaterial;

	/** The pane stops the player and missiles, whether or not it is drawn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Window", meta = (EditCondition = "bWindow"))
	bool bGlassBlocks = true;

	// ---- Look ----

	/** Colour of the door. Colours look a good deal lighter in a brightly lit level than they do in the colour picker. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look")
	FLinearColor DoorColor = FLinearColor(0.045f, 0.05f, 0.06f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look")
	FLinearColor FrameColor = FLinearColor(0.03f, 0.034f, 0.042f);

	/** Colour of the handle, hinges and the plate along the bottom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look")
	FLinearColor MetalColor = FLinearColor(0.22f, 0.22f, 0.24f);

	/** One door, or a pair that meet in the middle. A pair swings from both sides, or slides apart. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look")
	EMazeDoorLeaves Leaves = EMazeDoorLeaves::Single;

	/** With Double If Wide: the doorway width from which the door becomes a pair. 150 gives a pair in a doorway two tiles wide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look", meta = (EditCondition = "Leaves == EMazeDoorLeaves::DoubleIfWide", ClampMin = "40"))
	float DoubleFromWidth = 150.f;

	/** How the door opens: swinging on its hinges, or sliding sideways or upwards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look")
	EMazeDoorOpening Opening = EMazeDoorOpening::Swing;

	/**
	 * Put the hinges on the left, as seen from inside the room. Off puts them on the right. The handle goes on the other side.
	 * A door that slides sideways slides towards this side. A pair of doors ignores this: each is hinged on its own side.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look")
	bool bHingeOnLeft = true;

	/**
	 * Swing into the room. Off swings out of it. This is only used when nobody in particular opened the door:
	 * when someone unlocks it, it swings away from them (see Open Away From Opener on the Mover).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look")
	bool bOpensIntoRoom = true;

	/** Height of the handle above the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Look", meta = (ClampMin = "0"))
	float HandleHeight = 100.f;

	/**
	 * Lay the door out again to fill an opening: X is the thickness of the wall, Y the width, Z the height.
	 * This is what Get Doorway Size on a Room Level returns. Nothing is stretched.
	 */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void SetOpeningSize(FVector OpeningSize);

	/** Lay the door out again after changing a setting from a Blueprint. */
	UFUNCTION(BlueprintCallable, Category = "Door")
	void RebuildDoor();

	/** True if it is a pair of doors at the size it is now. */
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsDouble() const;

	/** The second door of a pair: the one on the right, as seen from inside the room. It has no parts when the door is single. */
	UFUNCTION(BlueprintPure, Category = "Door")
	USceneComponent* GetSecondLeaf() const { return SecondLeaf; }

	/** Opens and closes the second door of a pair. */
	UFUNCTION(BlueprintPure, Category = "Door")
	UMazeDoorMoverComponent* GetSecondMover() const { return SecondMover; }

	/** The part that swings: the door itself, without its frame. Of a pair, the one on the left as seen from inside the room. */
	UFUNCTION(BlueprintPure, Category = "Door")
	USceneComponent* GetLeaf() const { return Leaf; }

	/** Opens and closes the door. Change how on this component: slide or shrink instead of swing, speed, and so on. */
	UFUNCTION(BlueprintPure, Category = "Door")
	UMazeDoorMoverComponent* GetMover() const { return Mover; }

	/**
	 * Asked by a hunter (from the Hunter plugin) that a door is in the way of: may it pass? A locked door says
	 * no. An unlocked one says yes, and opens away from the hunter if it is shut. The name is agreed with the
	 * Hunter plugin, so neither plugin needs the other. Override it in a door Blueprint for your own rules:
	 * only guards may pass, say, or a door that never lets hunters through.
	 */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Door")
	bool HunterCanPass(AActor* Hunter);

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	/** The frame round the door. It stays where it is. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UInstancedStaticMeshComponent> FrameParts;

	/** The hinges, on the frame. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UInstancedStaticMeshComponent> HingeParts;

	/** Everything that swings hangs on this. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<USceneComponent> Leaf;

	/** The painted panels of the door and the trim round the window. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UInstancedStaticMeshComponent> LeafParts;

	/** The handle and the plate along the bottom. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UInstancedStaticMeshComponent> MetalParts;

	/** The pane in the window. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UStaticMeshComponent> Glass;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UMazeDoorMoverComponent> Mover;

	// ---- The second door of a pair. These have no parts when the door is single.

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<USceneComponent> SecondLeaf;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UInstancedStaticMeshComponent> SecondLeafParts;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UInstancedStaticMeshComponent> SecondMetalParts;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UStaticMeshComponent> SecondGlass;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UMazeDoorMoverComponent> SecondMover;

private:
	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> PaintMaterial;
};
