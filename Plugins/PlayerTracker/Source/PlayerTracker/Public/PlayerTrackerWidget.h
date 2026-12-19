/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlayerTrackerTypes.h"
#include "PlayerTrackerWidget.generated.h"

class APlayerTrackerPlayback;

/**
 * The window shown during playback. It has the time, a progress bar and a list of the events reached so far,
 * each with its time, name and details.
 *
 * To restyle it, make a Widget Blueprint with this as its parent class and set it as Widget Class on the playback.
 */
UCLASS(Blueprintable)
class PLAYERTRACKER_API UPlayerTrackerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** The playback this window describes. */
	UPROPERTY(BlueprintReadWrite, Category = "Player Tracker", meta = (ExposeOnSpawn = "true"))
	TObjectPtr<APlayerTrackerPlayback> Playback;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString Title = TEXT("Playback");

	/** Width of the window in screen units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "200.0"))
	float PanelWidth = 460.f;

	/** How many events to list. Older ones scroll off the top. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "1", ClampMax = "30"))
	int32 MaxLines = 8;

	/** Gap between the window and the top left of the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "0.0"))
	float Margin = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "6", ClampMax = "40"))
	int32 FontSize = 13;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker|Colours")
	FLinearColor BackgroundColor = FLinearColor(0.f, 0.f, 0.f, 0.65f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker|Colours")
	FLinearColor TextColor = FLinearColor(0.75f, 0.75f, 0.75f);

	/** The newest event and the progress bar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker|Colours")
	FLinearColor HighlightColor = FLinearColor(1.f, 0.8f, 0.05f);

	/** One line of the list: the time, the name and the details, cut short if it is very long. */
	UFUNCTION(BlueprintPure, Category = "Player Tracker")
	static FString DescribeEvent(const FPlayerTrackEvent& Event, int32 MaxLength = 60);

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};
