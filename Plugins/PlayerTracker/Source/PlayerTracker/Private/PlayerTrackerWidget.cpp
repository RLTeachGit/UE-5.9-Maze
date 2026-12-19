/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerWidget.h"
#include "PlayerTrackerPlayback.h"
#include "PlayerTrackerTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerWidget)

FString UPlayerTrackerWidget::DescribeEvent(const FPlayerTrackEvent& Event, int32 MaxLength)
{
	FString Line = FString::Printf(TEXT("%s  %s"), *FPlayerTrackRecording::FormatTime(Event.Time), *Event.Name);
	if (!Event.Details.IsEmpty())
	{
		Line += TEXT(": ") + Event.Details;
	}
	if (MaxLength > 3 && Line.Len() > MaxLength)
	{
		Line = Line.Left(MaxLength - 3) + TEXT("...");
	}
	return Line;
}

void UPlayerTrackerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// The window is only for looking at. Let clicks and mouse movement pass through to the game.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

int32 UPlayerTrackerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (!IsValid(Playback))
	{
		return LayerId;
	}

	const TArray<FPlayerTrackEvent> Events = Playback->GetEventsReached();
	const int32 Shown = FMath::Min(Events.Num(), MaxLines);
	const float Line = FontSize * 1.6f;
	const float Pad = FontSize * 0.9f;
	const float BarHeight = FMath::Max(FontSize * 0.45f, 4.f);
	const FVector2f TopLeft(Margin, Margin);
	const float Height = Pad + Line + BarHeight + Pad * 0.6f + Line * FMath::Max(Shown, 1) + Pad;

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	auto Box = [&](const FVector2f& At, const FVector2f& Size, const FLinearColor& Color, int32 Layer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(TopLeft + At)),
			White, ESlateDrawEffect::None, Color);
	};
	auto Text = [&](const FVector2f& At, const FString& String, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(PanelWidth, Line), FSlateLayoutTransform(TopLeft + At)),
			String, Font, ESlateDrawEffect::None, Color);
	};

	Box(FVector2f::ZeroVector, FVector2f(PanelWidth, Height), BackgroundColor, LayerId);

	// Title on the left, the time on the right.
	const FSlateFontInfo Bold = FCoreStyle::GetDefaultFontStyle("Bold", FontSize);
	const FSlateFontInfo Regular = FCoreStyle::GetDefaultFontStyle("Regular", FontSize);
	const float Start = Playback->GetStartTime();
	const float End = Playback->GetEndTime();
	const float Now = Playback->GetPlaybackTime();
	FString State;
	if (Playback->IsFinished())
	{
		State = TEXT("  Finished");
	}
	else if (Playback->IsPaused())
	{
		State = TEXT("  Paused");
	}
	else if (!FMath::IsNearlyEqual(Playback->PlaybackSpeed, 1.f))
	{
		State = FString::Printf(TEXT("  x%g"), Playback->PlaybackSpeed);
	}
	Text(FVector2f(Pad, Pad * 0.7f), Title + State, Bold, FLinearColor::White);
	const FString Clock = FPlayerTrackRecording::FormatTime(Now) + TEXT(" / ") + FPlayerTrackRecording::FormatTime(End);
	Text(FVector2f(PanelWidth - Pad - Clock.Len() * FontSize * 0.62f, Pad * 0.7f), Clock, Regular, FLinearColor::White);

	// Progress bar.
	const float BarTop = Pad + Line;
	const float BarWidth = PanelWidth - Pad * 2.f;
	const float Fraction = End > Start ? FMath::Clamp((Now - Start) / (End - Start), 0.f, 1.f) : 1.f;
	Box(FVector2f(Pad, BarTop), FVector2f(BarWidth, BarHeight), FLinearColor(1.f, 1.f, 1.f, 0.2f), LayerId + 1);
	Box(FVector2f(Pad, BarTop), FVector2f(BarWidth * Fraction, BarHeight), HighlightColor, LayerId + 2);

	// The events reached so far, newest at the bottom and highlighted.
	const float ListTop = BarTop + BarHeight + Pad * 0.6f;
	const int32 MaxLength = FMath::Max(FMath::FloorToInt32(BarWidth / (FontSize * 0.6f)), 10);
	if (Shown == 0)
	{
		Text(FVector2f(Pad, ListTop), TEXT("No events yet"), Regular, TextColor);
	}
	for (int32 Row = 0; Row < Shown; ++Row)
	{
		const int32 Index = Events.Num() - Shown + Row;
		const bool bNewest = Index == Events.Num() - 1;
		Text(FVector2f(Pad, ListTop + Line * Row), DescribeEvent(Events[Index], MaxLength), bNewest ? Bold : Regular,
			bNewest ? HighlightColor : TextColor);
	}
	return LayerId + 2;
}
