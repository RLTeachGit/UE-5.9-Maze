/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerStatusWidget.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerStatusWidget)

void UPlayerTrackerStatusWidget::ShowTracking()
{
	Label = TEXT("Tracking");
	DotColor = FLinearColor(1.f, 0.1f, 0.1f);
	bBlink = true;
}

void UPlayerTrackerStatusWidget::ShowPlayback()
{
	Label = TEXT("Playback");
	DotColor = FLinearColor(1.f, 0.8f, 0.05f);
	bBlink = false;
}

void UPlayerTrackerStatusWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// Only for looking at. Let clicks and mouse movement pass through to the game.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

int32 UPlayerTrackerStatusWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (Label.IsEmpty())
	{
		return LayerId;
	}

	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FontSize);
	const float Height = FontSize * 2.2f;
	const float Dot = FontSize * 0.8f;
	const float Pad = FontSize * 0.9f;
	const float TextWidth = Label.Len() * FontSize * 0.76f;
	const float Width = Pad + Dot + Pad * 0.6f + TextWidth + Pad;
	// In the middle at the top: the playback window is on the left and a map is often on the right.
	const FVector2f TopLeft((AllottedGeometry.GetLocalSize().X - Width) * 0.5f, Margin);

	// Corners rounded by half the height make the pill; the same on a square makes the dot.
	PillBrush = FSlateRoundedBoxBrush(FLinearColor::White, Height * 0.5f);
	DotBrush = FSlateRoundedBoxBrush(FLinearColor::White, Dot * 0.5f);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Width, Height), FSlateLayoutTransform(TopLeft)),
		&PillBrush, ESlateDrawEffect::None, BackgroundColor);

	FLinearColor Light = DotColor;
	if (bBlink)
	{
		Light.A *= 0.35f + 0.65f * FMath::Abs(FMath::Sin(static_cast<float>(FPlatformTime::Seconds()) * 2.5f));
	}
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2f(Dot, Dot), FSlateLayoutTransform(TopLeft + FVector2f(Pad, (Height - Dot) * 0.5f))),
		&DotBrush, ESlateDrawEffect::None, Light);

	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2f(TextWidth + Pad, Height), FSlateLayoutTransform(TopLeft + FVector2f(Pad + Dot + Pad * 0.6f, (Height - FontSize * 1.45f) * 0.5f))),
		Label, Font, ESlateDrawEffect::None, TextColor);
	return LayerId + 1;
}
