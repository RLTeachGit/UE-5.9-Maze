/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "MazeEnemyStatusWidget.generated.h"

/**
 * The name and health bar that floats above a Maze Enemy.
 * To restyle it, make a Widget Blueprint with this as its parent, change the colours, and set it as the
 * enemy's Status Widget Class.
 */
UCLASS(Blueprintable)
class MAZEGENERATOR_API UMazeEnemyStatusWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** The name written above the bar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Status")
	FString Label;

	/** How full the bar is, from 0 (empty) to 1 (full). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Status", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Fraction = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Status")
	FLinearColor TextColor = FLinearColor::White;

	/** The bar's colour when full. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Status")
	FLinearColor FullColor = FLinearColor(0.15f, 0.85f, 0.2f);

	/** The bar's colour when nearly empty. In between, the two are mixed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Status")
	FLinearColor EmptyColor = FLinearColor(0.9f, 0.1f, 0.1f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Status")
	FLinearColor BackColor = FLinearColor(0.f, 0.f, 0.f, 0.7f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Status", meta = (ClampMin = "6"))
	int32 FontSize = 16;

	/** The bar's colour for a fraction. */
	UFUNCTION(BlueprintPure, Category = "Enemy Status")
	FLinearColor GetBarColor() const;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	// Kept here because what is drawn refers to it until the frame is on screen.
	mutable FSlateBrush BarBrush;
};
