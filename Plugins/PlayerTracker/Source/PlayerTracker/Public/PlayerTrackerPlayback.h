/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PlayerTrackerTypes.h"
#include "Templates/SubclassOf.h"
#include "PlayerTrackerPlayback.generated.h"

class UCameraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPlayerTrackerWidget;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;
class UPlayerTrackerStatusWidget;

/** What the player sees while a recording plays back. */
UENUM(BlueprintType)
enum class EPlayerTrackerView : uint8
{
	/** The camera follows the ghost from above and behind. The player cannot move until playback ends. */
	Follow,
	/** The camera looks straight down on the ghost. The player cannot move until playback ends. */
	TopDown,
	/** The player keeps their own view and can walk about while the ghost replays. */
	PlayerView
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPlayerTrackerPlaybackEvent, const FPlayerTrackEvent&, Event);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FPlayerTrackerPlaybackFinished);

/**
 * Replays a recording in the level: a ghost walks the recorded path leaving a trail, a marker appears at each event,
 * and a window on screen lists the events as they happen.
 *
 * The Play Back node makes one of these for you. Only the part of the recording made in the current level is shown.
 * To change how playback looks, make a Blueprint child of this class and use it with Play Back With Class.
 */
UCLASS(Blueprintable)
class PLAYERTRACKER_API APlayerTrackerPlayback : public AActor
{
	GENERATED_BODY()

public:
	APlayerTrackerPlayback();

	/** The recording to replay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback")
	FPlayerTrackRecording Recording;

	/** 1 is the speed it was recorded at, 2 is twice as fast. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback", meta = (ClampMin = "0.05", UIMax = "8.0"))
	float PlaybackSpeed = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback")
	EPlayerTrackerView View = EPlayerTrackerView::Follow;

	/** Start again from the beginning when the end is reached. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback")
	bool bLoop = false;

	/** Remove the ghost, trail and window a few seconds after the end, and give the player their view back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback")
	bool bCloseWhenFinished = true;

	/** How long to wait at the end before closing, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback", meta = (ClampMin = "0.0", EditCondition = "bCloseWhenFinished"))
	float CloseDelay = 4.f;

	/** Show events the tracker added itself, such as "Tracking started". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback")
	bool bShowAutomaticEvents = true;

	/** Show the window that lists the events. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	bool bShowWindow = true;

	/** Show a Playback pill at the top of the screen while this plays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	bool bShowStatus = true;

	/** The pill to use. Leave empty for the built-in one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	TSubclassOf<UPlayerTrackerStatusWidget> StatusWidgetClass;

	/**
	 * When one map shows different layouts at different times, follow the run through all of them, changing the
	 * layout as the ghost goes. This needs the actor that carries the tracker_area: tag to have a ShowTrackerArea
	 * function; the Maze Generator plugin's Room Level has one. Without it, or with this off, only the part of the
	 * run made in the layout that is showing now is played.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback")
	bool bFollowAreas = true;

	/** The level and area playback is showing now, as in Level_1:Floor2. */
	UFUNCTION(BlueprintPure, Category = "Playback")
	FName GetShownArea() const { return ShownArea; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	bool bShowTrail = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	bool bShowEventMarkers = true;

	/** How far the camera is from the ghost in the Follow and Top Down views. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look", meta = (ClampMin = "100.0"))
	float CameraDistance = 900.f;

	/** How far above or below the recorded position the trail is drawn. The default puts it near a character's feet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	float TrailHeightOffset = -70.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look", meta = (ClampMin = "1.0"))
	float TrailThickness = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	FLinearColor GhostColor = FLinearColor(0.1f, 0.75f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	FLinearColor TrailColor = FLinearColor(0.1f, 0.75f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	FLinearColor EventColor = FLinearColor(1.f, 0.8f, 0.05f);

	/**
	 * In the Follow and Top Down views, anything with this tag is hidden so it does not block the view, and shown again afterwards.
	 * Give the tag to a roof or ceiling: either as an actor tag or as a component tag.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	FName HideTag = TEXT("hide_in_playback");

	/**
	 * In the Follow and Top Down views, a component with this tag is hidden while it is higher than the ghost, and
	 * shown once the ghost is level with it or above. Give the tag to the parts of an upper floor, placed at that
	 * floor's height, so the floors over the ghost's head do not block the view. The Maze Generator plugin's Room
	 * Level does this for its upper floors.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	FName HideAboveTag = TEXT("hide_above_in_playback");

	/** The window to show. Make a Widget Blueprint child of Player Tracker Widget to restyle it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback|Look")
	TSubclassOf<UPlayerTrackerWidget> WidgetClass;

	/** Samples further apart than this many seconds are not joined: the ghost waits, then jumps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Playback", AdvancedDisplay, meta = (ClampMin = "0.1"))
	float MaxGap = 1.f;

	/** Fires as the ghost reaches each event. */
	UPROPERTY(BlueprintAssignable, Category = "Playback")
	FPlayerTrackerPlaybackEvent OnPlaybackEvent;

	/** Fires when the end is reached. */
	UPROPERTY(BlueprintAssignable, Category = "Playback")
	FPlayerTrackerPlaybackFinished OnPlaybackFinished;

	/** Start replaying Recording from the beginning. */
	UFUNCTION(BlueprintCallable, Category = "Playback")
	void Play();

	UFUNCTION(BlueprintCallable, Category = "Playback")
	void SetPaused(bool bNewPaused) { bPaused = bNewPaused; }

	UFUNCTION(BlueprintPure, Category = "Playback")
	bool IsPaused() const { return bPaused; }

	/** Stop, remove everything and give the player their view back. */
	UFUNCTION(BlueprintCallable, Category = "Playback")
	void StopPlayback();

	/** Jump to a time, in seconds since tracking started. */
	UFUNCTION(BlueprintCallable, Category = "Playback")
	void SetPlaybackTime(float NewTime);

	UFUNCTION(BlueprintPure, Category = "Playback")
	float GetPlaybackTime() const { return Time; }

	UFUNCTION(BlueprintPure, Category = "Playback")
	float GetStartTime() const { return StartTime; }

	UFUNCTION(BlueprintPure, Category = "Playback")
	float GetEndTime() const { return EndTime; }

	UFUNCTION(BlueprintPure, Category = "Playback")
	bool IsFinished() const { return bFinished; }

	/** The events in this level that the ghost has reached so far, oldest first. */
	UFUNCTION(BlueprintPure, Category = "Playback")
	TArray<FPlayerTrackEvent> GetEventsReached() const;

	UFUNCTION(BlueprintPure, Category = "Playback")
	FVector GetGhostLocation() const;

	/** Moves playback on. Called every frame; call it yourself only for testing. */
	UFUNCTION(BlueprintCallable, Category = "Playback")
	void AdvancePlayback(float DeltaSeconds);

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Playback|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Moves along the path. The body and nose hang from it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Playback|Components")
	TObjectPtr<USceneComponent> Ghost;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Playback|Components")
	TObjectPtr<UStaticMeshComponent> GhostBody;

	/** Points the way the player was facing. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Playback|Components")
	TObjectPtr<UStaticMeshComponent> GhostNose;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Playback|Components")
	TObjectPtr<UInstancedStaticMeshComponent> Trail;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Playback|Components")
	TObjectPtr<UCameraComponent> Camera;

private:
	void BuildEventMarkers();
	void Refresh(bool bAnnounceEvents);
	void UpdateTrail();
	void UpdateCamera();
	void TakeView();
	void RestoreView();
	void Tint(UStaticMeshComponent* Component, const FLinearColor& Color) const;

	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ShapeMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> EventMarkers;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextRenderComponent>> EventLabels;
	UPROPERTY(Transient) TObjectPtr<UPlayerTrackerWidget> Widget;
	UPROPERTY(Transient) TObjectPtr<UPlayerTrackerStatusWidget> StatusWidget;

	// Following a run through a map's layouts.
	void ShowAreaAt(float AtTime);
	void RestoreArea();
	TWeakObjectPtr<AActor> AreaActor;
	bool bFollowing = false;
	bool bChangedArea = false;
	bool bWarnedArea = false;
	FName ShownArea;
	int32 SegmentStart = 0;

	/** The part of the recording made in this level. */
	TArray<FPlayerTrackSample> Path;
	TArray<FPlayerTrackEvent> Events;

	void HideTagged();
	/** Hide what is tagged Hide Above Tag and higher than the ghost; show the rest of it. */
	void UpdateHiddenAbove();
	/** Components this has hidden for being above the ghost. */
	TArray<TWeakObjectPtr<USceneComponent>> HiddenAbove;
	/** Components tagged Hide Above Tag, looked for now and then. */
	TArray<TWeakObjectPtr<USceneComponent>> AboveCandidates;
	double NextAboveSearchTime = 0.0;
	void ShowHidden();
	TArray<TWeakObjectPtr<AActor>> HiddenActors;
	TArray<TWeakObjectPtr<USceneComponent>> HiddenComponents;

	TWeakObjectPtr<AActor> PreviousViewTarget;
	bool bTookView = false;
	bool bPlaying = false;
	bool bPaused = false;
	bool bFinished = false;
	float Time = 0.f;
	float StartTime = 0.f;
	float EndTime = 0.f;
	float FinishedFor = 0.f;
	int32 EventsReached = 0;

	// Trail building state.
	int32 TrailNext = 0;
	bool bHaveTrailPoint = false;
	FVector TrailPoint = FVector::ZeroVector;
	float TrailPointTime = 0.f;
};
