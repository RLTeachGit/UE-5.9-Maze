/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "PlayerTrackerStatusWidget.generated.h"

/**
 * A small pill at the top of the screen that says what the Player Tracker is doing: Tracking while a run is
 * being recorded, Playback while one is being replayed.
 *
 * To restyle it, make a Widget Blueprint with this as its parent class.
 */
UCLASS(Blueprintable)
class PLAYERTRACKER_API UPlayerTrackerStatusWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** The word in the pill. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	FString Label = TEXT("Tracking");

	/** The colour of the dot beside the word. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker|Colours")
	FLinearColor DotColor = FLinearColor(1.f, 0.1f, 0.1f);

	/** The dot fades in and out, like a recording light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker")
	bool bBlink = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker|Colours")
	FLinearColor BackgroundColor = FLinearColor(0.f, 0.f, 0.f, 0.7f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker|Colours")
	FLinearColor TextColor = FLinearColor::White;

	/** Gap between the pill and the top of the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "0.0"))
	float Margin = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Player Tracker", meta = (ClampMin = "6", ClampMax = "40"))
	int32 FontSize = 13;

	/** Sets the word and the dot for tracking or for playback. */
	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void ShowTracking();

	UFUNCTION(BlueprintCallable, Category = "Player Tracker")
	void ShowPlayback();

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	// Kept here because what is drawn refers to them until the frame is on screen.
	mutable FSlateBrush PillBrush;
	mutable FSlateBrush DotBrush;
};
