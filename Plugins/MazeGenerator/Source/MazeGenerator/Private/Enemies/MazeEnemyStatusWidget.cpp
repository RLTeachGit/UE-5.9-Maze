/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Enemies/MazeEnemyStatusWidget.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

FLinearColor UMazeEnemyStatusWidget::GetBarColor() const
{
	return FMath::Lerp(EmptyColor, FullColor, FMath::Clamp(Fraction, 0.f, 1.f));
}

int32 UMazeEnemyStatusWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FontSize);
	const float BarHeight = FMath::Max(6.f, Size.Y * 0.28f);
	const float BarTop = Size.Y - BarHeight;

	if (!Label.IsEmpty())
	{
		float TextWidth = Label.Len() * FontSize * 0.7f;
		if (FSlateApplication::IsInitialized())
		{
			TextWidth = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Label, Font).X;
		}
		const FVector2f At(FMath::Max(0.f, (Size.X - TextWidth) * 0.5f), FMath::Max(0.f, BarTop - FontSize * 1.6f));
		// A dark copy just behind keeps the name readable against a pale wall.
		FSlateDrawElement::MakeText(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(At + FVector2f(1.5f, 1.5f))),
			Label, Font, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.8f));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(At)),
			Label, Font, ESlateDrawEffect::None, TextColor);
	}

	BarBrush = FSlateRoundedBoxBrush(FLinearColor::White, BarHeight * 0.3f);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, BarHeight), FSlateLayoutTransform(FVector2f(0.f, BarTop))),
		&BarBrush, ESlateDrawEffect::None, BackColor);
	const float Inset = 2.f;
	const float Full = FMath::Max(0.f, Size.X - Inset * 2.f) * FMath::Clamp(Fraction, 0.f, 1.f);
	if (Full > 0.5f)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(Full, BarHeight - Inset * 2.f), FSlateLayoutTransform(FVector2f(Inset, BarTop + Inset))),
			&BarBrush, ESlateDrawEffect::None, GetBarColor());
	}
	return LayerId + 2;
}
