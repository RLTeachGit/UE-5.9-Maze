#include "Map/MazeMapWidget.h"
#include "Maze/MazeActor.h"
#include "Maze/MazeGrid.h"
#include "Map/MazeMapData.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Layout/Clipping.h"
#include "HAL/IConsoleManager.h"

// Console command for trying the map without any Blueprint: press ` in game and type Maze.ShowMap
static FAutoConsoleCommandWithWorld GMazeShowMapCommand(
	TEXT("Maze.ShowMap"),
	TEXT("Add the overhead maze map to the screen."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		UMazeMapWidget::AddMazeMapToViewport(World, nullptr);
	}));

UMazeMapWidget* UMazeMapWidget::AddMazeMapToViewport(UObject* WorldContextObject, AMazeActor* InMaze)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}

	UMazeMapWidget* Widget = CreateWidget<UMazeMapWidget>(World, UMazeMapWidget::StaticClass());
	if (Widget)
	{
		Widget->Maze = InMaze;
		Widget->AddToViewport();
	}
	return Widget;
}

void UMazeMapWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// The map is only for looking at. Let clicks and mouse movement pass through to the game.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool UMazeMapWidget::FindSource(FSource& OutSource) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	if (Maze)
	{
		CachedSourceActor = Maze;
	}
	else if (!CachedSourceActor.IsValid() && World->GetTimeSeconds() >= NextSourceSearchTime)
	{
		// Look for a maze now and then, not every frame.
		NextSourceSearchTime = World->GetTimeSeconds() + 1.0;
		if (const TActorIterator<AMazeActor> MazeIt(World); MazeIt)
		{
			CachedSourceActor = *MazeIt;
		}
		else if (const TActorIterator<AMazeMapData> DataIt(World); DataIt)
		{
			CachedSourceActor = *DataIt;
		}
	}

	if (const AMazeActor* MazeActor = Cast<AMazeActor>(CachedSourceActor.Get()))
	{
		OutSource.Grid = MazeActor->GetDisplayedGrid();
		OutSource.Transform = MazeActor->GetActorTransform();
		OutSource.CellSize = MazeActor->CellSize;
	}
	else if (const AMazeMapData* MapData = Cast<AMazeMapData>(CachedSourceActor.Get()))
	{
		OutSource.Grid = MapData->Grid;
		OutSource.Transform = MapData->GetActorTransform();
		OutSource.CellSize = MapData->CellSize;
	}
	return OutSource.Grid != nullptr && OutSource.Grid->GetNumCells() > 0 && OutSource.CellSize > 0.f;
}

void UMazeMapWidget::UpdateWallLines(const UMazeGrid* Grid) const
{
	const int32 Width = Grid->GetWidth();
	const int32 Height = Grid->GetHeight();
	const int32 Passages = Grid->GetNumPassages();
	if (CachedGrid.Get() == Grid && CachedPassages == Passages && CachedSize == FIntPoint(Width, Height))
	{
		return;
	}
	CachedGrid = Grid;
	CachedPassages = Passages;
	CachedSize = FIntPoint(Width, Height);
	WallLines.Reset();

	// Neighbouring wall pieces in a straight line are joined into one long line, which keeps the
	// number of lines drawn each frame small even for a very large maze.
	// Coordinates are in cell units: cell (x, y) is centred on (x, y), so its corners are at +/- 0.5.

	// Walls that run along X, one row of corners at a time.
	for (int32 Y = 0; Y <= Height; ++Y)
	{
		int32 RunStart = INDEX_NONE;
		for (int32 X = 0; X <= Width; ++X)
		{
			const bool bWall = X < Width && (Y == 0 || Y == Height || Grid->HasWall(FIntPoint(X, Y), EMazeDirection::South));
			if (bWall && RunStart == INDEX_NONE)
			{
				RunStart = X;
			}
			else if (!bWall && RunStart != INDEX_NONE)
			{
				WallLines.Emplace(RunStart - 0.5f, Y - 0.5f);
				WallLines.Emplace(X - 0.5f, Y - 0.5f);
				RunStart = INDEX_NONE;
			}
		}
	}

	// Walls that run along Y, one column of corners at a time.
	for (int32 X = 0; X <= Width; ++X)
	{
		int32 RunStart = INDEX_NONE;
		for (int32 Y = 0; Y <= Height; ++Y)
		{
			const bool bWall = Y < Height && (X == 0 || X == Width || Grid->HasWall(FIntPoint(X, Y), EMazeDirection::West));
			if (bWall && RunStart == INDEX_NONE)
			{
				RunStart = Y;
			}
			else if (!bWall && RunStart != INDEX_NONE)
			{
				WallLines.Emplace(X - 0.5f, RunStart - 0.5f);
				WallLines.Emplace(X - 0.5f, Y - 0.5f);
				RunStart = INDEX_NONE;
			}
		}
	}
}

void UMazeMapWidget::UpdateTaggedActors() const
{
	const UWorld* World = GetWorld();
	if (!World || World->GetTimeSeconds() < NextTagSearchTime)
	{
		return;
	}
	// Searching every actor is slow, so only do it twice a second.
	NextTagSearchTime = World->GetTimeSeconds() + 0.5;

	TaggedActors.Reset();
	if (!MapTag.IsNone())
	{
		TArray<AActor*> Found;
		UGameplayStatics::GetAllActorsWithTag(World, MapTag, Found);
		TaggedActors.Append(Found);
	}
}

int32 UMazeMapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FSource Source;
	if (!FindSource(Source))
	{
		return LayerId;
	}
	const UMazeGrid* Grid = Source.Grid;
	UpdateWallLines(Grid);

	// ---- Where the map goes on screen.
	const FVector2f Available = FVector2f(AllottedGeometry.GetLocalSize());
	const float Size = FMath::Min3(MapSize, Available.X, Available.Y);
	if (Size < 10.f)
	{
		return LayerId;
	}
	FVector2f TopLeft(Margin, Margin);
	switch (Corner)
	{
	case EMazeMapCorner::TopRight:    TopLeft = FVector2f(Available.X - Size - Margin, Margin); break;
	case EMazeMapCorner::BottomLeft:  TopLeft = FVector2f(Margin, Available.Y - Size - Margin); break;
	case EMazeMapCorner::BottomRight: TopLeft = FVector2f(Available.X - Size - Margin, Available.Y - Size - Margin); break;
	case EMazeMapCorner::Centre:      TopLeft = (Available - FVector2f(Size)) * 0.5f; break;
	default: break;
	}
	TopLeft.X = FMath::Clamp(TopLeft.X, 0.f, FMath::Max(Available.X - Size, 0.f));
	TopLeft.Y = FMath::Clamp(TopLeft.Y, 0.f, FMath::Max(Available.Y - Size, 0.f));
	const FVector2f MapCentre = TopLeft + FVector2f(Size * 0.5f);

	// ---- The player, in cell units.
	const APawn* PlayerPawn = GetOwningPlayerPawn();
	auto WorldToCells = [&Source](const FVector& WorldLocation)
	{
		const FVector Local = Source.Transform.InverseTransformPosition(WorldLocation);
		return FVector2f(Local.X / Source.CellSize, Local.Y / Source.CellSize);
	};

	// ---- Scale and centre of the view.
	const float Padding = 8.f;
	FVector2f ViewCentre((Grid->GetWidth() - 1) * 0.5f, (Grid->GetHeight() - 1) * 0.5f);
	float PixelsPerCell = (Size - Padding * 2.f) / FMath::Max(Grid->GetWidth(), Grid->GetHeight());
	if (CellsVisible > 0.f)
	{
		PixelsPerCell = Size / CellsVisible;
		if (PlayerPawn)
		{
			ViewCentre = WorldToCells(PlayerPawn->GetActorLocation());
		}
	}

	// Seen from above in Unreal, +X points up the screen and +Y points right.
	// Drawing it any other way would mirror the map, swapping left and right turns.
	auto CellsToScreen = [&](const FVector2f& Cells)
	{
		return MapCentre + FVector2f(Cells.Y - ViewCentre.Y, -(Cells.X - ViewCentre.X)) * PixelsPerCell;
	};

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FPaintGeometry WholeGeometry = AllottedGeometry.ToPaintGeometry();
	auto DrawSquare = [&](const FVector2f& Centre, float SquareSize, const FLinearColor& Colour)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(FVector2f(SquareSize), FSlateLayoutTransform(Centre - FVector2f(SquareSize * 0.5f))),
			White, ESlateDrawEffect::None, Colour);
	};

	// ---- Background, then keep everything else inside the map square.
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
		AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(TopLeft)), White, ESlateDrawEffect::None, BackgroundColor);
	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry.MakeChild(FVector2f(Size), FSlateLayoutTransform(TopLeft))));
	++LayerId;

	// ---- Walls.
	TArray<FVector2f> Line;
	Line.SetNum(2);
	for (int32 Index = 0; Index + 1 < WallLines.Num(); Index += 2)
	{
		Line[0] = CellsToScreen(WallLines[Index]);
		Line[1] = CellsToScreen(WallLines[Index + 1]);
		// Skip lines that are entirely off the map when zoomed in.
		if (FMath::Max(Line[0].X, Line[1].X) < TopLeft.X || FMath::Min(Line[0].X, Line[1].X) > TopLeft.X + Size ||
			FMath::Max(Line[0].Y, Line[1].Y) < TopLeft.Y || FMath::Min(Line[0].Y, Line[1].Y) > TopLeft.Y + Size)
		{
			continue;
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, WholeGeometry, Line, ESlateDrawEffect::None, WallColor, true, WallThickness);
	}
	++LayerId;

	// ---- Start and end cells.
	if (bShowStartAndEnd)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(FMath::RoundToInt32(MarkerSize * 0.7f), 6));
		auto DrawLabelled = [&](FIntPoint Cell, const FLinearColor& Colour, const TCHAR* Letter)
		{
			const FVector2f Centre = CellsToScreen(FVector2f(Cell.X, Cell.Y));
			const float Box = MarkerSize * 1.4f;
			DrawSquare(Centre, Box, Colour);
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
				AllottedGeometry.ToPaintGeometry(FVector2f(Box), FSlateLayoutTransform(Centre - FVector2f(Box * 0.28f, Box * 0.48f))),
				FString(Letter), Font, ESlateDrawEffect::None, FLinearColor::Black);
		};
		DrawLabelled(Grid->StartCell, StartColor, TEXT("S"));
		DrawLabelled(Grid->EndCell, EndColor, TEXT("E"));
	}
	LayerId += 2;

	// ---- Actors tagged show_on_map.
	if (bShowTaggedActors)
	{
		UpdateTaggedActors();
		for (const TWeakObjectPtr<AActor>& Tagged : TaggedActors)
		{
			if (const AActor* Actor = Tagged.Get())
			{
				if (Actor != PlayerPawn && !Actor->IsHidden())
				{
					DrawSquare(CellsToScreen(WorldToCells(Actor->GetActorLocation())), MarkerSize * 0.8f, TaggedActorColor);
				}
			}
		}
	}
	++LayerId;

	// ---- The player: an arrow pointing the way they are facing.
	if (bShowPlayer && PlayerPawn)
	{
		const FVector2f Position = CellsToScreen(WorldToCells(PlayerPawn->GetActorLocation()));
		const FVector LocalForward = Source.Transform.InverseTransformVectorNoScale(PlayerPawn->GetActorForwardVector());
		FVector2f Forward(LocalForward.Y, -LocalForward.X);   // Same axis swap as CellsToScreen.
		if (!Forward.Normalize())
		{
			Forward = FVector2f(0.f, -1.f);
		}
		const FVector2f Side(-Forward.Y, Forward.X);
		const float Radius = MarkerSize * 0.9f;

		TArray<FVector2f> Arrow;
		Arrow.Add(Position + Forward * Radius);
		Arrow.Add(Position - Forward * Radius * 0.7f + Side * Radius * 0.7f);
		Arrow.Add(Position - Forward * Radius * 0.25f);
		Arrow.Add(Position - Forward * Radius * 0.7f - Side * Radius * 0.7f);
		Arrow.Add(Position + Forward * Radius);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, WholeGeometry, Arrow, ESlateDrawEffect::None, PlayerColor, true, 3.f);
	}

	OutDrawElements.PopClip();
	return LayerId + 1;
}
