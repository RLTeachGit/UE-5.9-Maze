/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Map/MazeMapWidget.h"
#include "Maze/MazeActor.h"
#include "Maze/MazeGrid.h"
#include "Map/MazeMapData.h"
#include "Rooms/RoomLevelActor.h"
#include "Rooms/RoomLayout.h"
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
	else if (RoomLevel)
	{
		CachedSourceActor = RoomLevel;
	}
	else if (!CachedSourceActor.IsValid() && World->GetTimeSeconds() >= NextSourceSearchTime)
	{
		// Look for a maze now and then, not every frame.
		NextSourceSearchTime = World->GetTimeSeconds() + 1.0;
		if (const TActorIterator<AMazeActor> MazeIt(World); MazeIt)
		{
			CachedSourceActor = *MazeIt;
		}
		else if (const TActorIterator<ARoomLevelActor> RoomsIt(World); RoomsIt)
		{
			CachedSourceActor = *RoomsIt;
		}
		else if (const TActorIterator<AMazeMapData> DataIt(World); DataIt)
		{
			CachedSourceActor = *DataIt;
		}
	}

	// The start and end of a level with floors are kept by its ground floor's plan, whichever floor is drawn.
	FIntPoint StartOverride = FIntPoint::ZeroValue;
	FIntPoint EndOverride = FIntPoint::ZeroValue;
	bool bOverride = false;
	if (const AMazeActor* MazeActor = Cast<AMazeActor>(CachedSourceActor.Get()))
	{
		OutSource.Grid = MazeActor->GetDisplayedGrid();
		OutSource.Transform = MazeActor->GetActorTransform();
		OutSource.CellSize = MazeActor->CellSize;
	}
	else if (const ARoomLevelActor* Rooms = Cast<ARoomLevelActor>(CachedSourceActor.Get()))
	{
		OutSource.Layout = Rooms->GetLayout();
		OutSource.Transform = Rooms->GetActorTransform();
		OutSource.CellSize = Rooms->TileSize;
		OutSource.bThinWalls = Rooms->HasThinWalls();
		OutSource.FloorStep = Rooms->GetFloorHeight(1);
	}
	else if (const AMazeMapData* MapData = Cast<AMazeMapData>(CachedSourceActor.Get()))
	{
		OutSource.Grid = MapData->Grid;
		OutSource.Layout = MapData->Grid ? nullptr : MapData->RoomLayout.Get();
		OutSource.Transform = MapData->GetActorTransform();
		OutSource.CellSize = MapData->CellSize;
		OutSource.bThinWalls = MapData->bThinWalls;
		OutSource.FloorStep = MapData->FloorHeight;
	}

	if (const URoomLayout* Whole = OutSource.Grid ? nullptr : OutSource.Layout; Whole && Whole->GetNumFloors() > 1 && OutSource.FloorStep > 1.f)
	{
		// The map shows one floor at a time: the one the player's feet are on.
		const APawn* Pawn = GetOwningPlayerPawn();
		OutSource.NumFloors = Whole->GetNumFloors();
		OutSource.Floor = Pawn ? OutSource.FloorAt(Pawn->GetActorLocation() - FVector(0.0, 0.0, Pawn->GetSimpleCollisionHalfHeight())) : Whole->StartFloor;
		OutSource.Layout = Whole->GetFloor(OutSource.Floor);
		OutSource.Below = OutSource.Floor > 0 ? Whole->GetFloor(OutSource.Floor - 1) : nullptr;
		OutSource.bStartHere = Whole->StartFloor == OutSource.Floor;
		OutSource.bEndHere = Whole->EndFloor == OutSource.Floor;
		StartOverride = Whole->StartTile;
		EndOverride = Whole->EndTile;
		bOverride = true;
	}

	if (OutSource.Grid)
	{
		OutSource.Size = FIntPoint(OutSource.Grid->GetWidth(), OutSource.Grid->GetHeight());
		OutSource.Start = OutSource.Grid->StartCell;
		OutSource.End = OutSource.Grid->EndCell;
		OutSource.Revision = OutSource.Grid->GetNumPassages();
	}
	else if (OutSource.Layout)
	{
		OutSource.Size = FIntPoint(OutSource.Layout->GetWidth(), OutSource.Layout->GetHeight());
		OutSource.Start = bOverride ? StartOverride : OutSource.Layout->StartTile;
		OutSource.End = bOverride ? EndOverride : OutSource.Layout->EndTile;
		OutSource.Revision = OutSource.Layout->GetRevision();
	}
	return OutSource.Size.X > 0 && OutSource.Size.Y > 0 && OutSource.CellSize > 0.f;
}

void UMazeMapWidget::UpdateWallLines(const FSource& Source) const
{
	const UMazeGrid* Grid = Source.Grid;
	const URoomLayout* Layout = Source.Layout;
	const UObject* Key = Grid ? static_cast<const UObject*>(Grid) : static_cast<const UObject*>(Layout);
	const int32 Width = Source.Size.X;
	const int32 Height = Source.Size.Y;
	const bool bThinWalls = Layout && !Grid && Source.bThinWalls;
	if (CachedGrid.Get() == Key && CachedPassages == Source.Revision && CachedSize == Source.Size && bCachedThinWalls == bThinWalls)
	{
		return;
	}
	bCachedThinWalls = bThinWalls;
	CachedGrid = Key;
	CachedPassages = Source.Revision;
	CachedSize = Source.Size;
	WallLines.Reset();

	if (bThinWalls)
	{
		// One line through the middle of the wall tiles, with a gap at each doorway.
		// Each tile has two halves along a line; a half is drawn if the wall carries on that way.
		const auto IsSolid = [Layout](FIntPoint Tile)
		{
			return Layout->IsWall(Tile) || Layout->GetTile(Tile) == ERoomTile::Window;
		};
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const bool bAlongX = Pass == 0;
			const int32 Lines = bAlongX ? Height : Width;
			const int32 Length = bAlongX ? Width : Height;
			for (int32 Line = 0; Line < Lines; ++Line)
			{
				int32 RunStart = INDEX_NONE;
				for (int32 Half = 0; Half <= Length * 2; ++Half)
				{
					bool bWall = false;
					if (Half < Length * 2)
					{
						const int32 Along = Half / 2;
						const int32 Step = (Half % 2 == 0) ? -1 : 1;
						const FIntPoint Tile = bAlongX ? FIntPoint(Along, Line) : FIntPoint(Line, Along);
						const FIntPoint Next = bAlongX ? FIntPoint(Along + Step, Line) : FIntPoint(Line, Along + Step);
						bWall = IsSolid(Tile) && Layout->IsWallLine(Next);
					}
					if (bWall && RunStart == INDEX_NONE)
					{
						RunStart = Half;
					}
					else if (!bWall && RunStart != INDEX_NONE)
					{
						const float From = RunStart * 0.5f - 0.5f;
						const float To = Half * 0.5f - 0.5f;
						WallLines.Emplace(bAlongX ? FVector2f(From, Line) : FVector2f(Line, From));
						WallLines.Emplace(bAlongX ? FVector2f(To, Line) : FVector2f(Line, To));
						RunStart = INDEX_NONE;
					}
				}
			}
		}
		return;
	}

	// Is there a wall on the low Y side (bSouth) or the low X side of this cell?
	// In a maze that is a wall between two cells. In a room level it is the edge between floor and not floor.
	const auto HasWallBelow = [Grid, Layout, Width, Height](int32 X, int32 Y, bool bSouth)
	{
		if (Grid)
		{
			if (bSouth)
			{
				return Y == 0 || Y == Height || Grid->HasWall(FIntPoint(X, Y), EMazeDirection::South);
			}
			return X == 0 || X == Width || Grid->HasWall(FIntPoint(X, Y), EMazeDirection::West);
		}
		const FIntPoint Other = bSouth ? FIntPoint(X, Y - 1) : FIntPoint(X - 1, Y);
		return Layout->IsWalkable(FIntPoint(X, Y)) != Layout->IsWalkable(Other);
	};

	// Neighbouring wall pieces in a straight line are joined into one long line, which keeps the
	// number of lines drawn each frame small even for a very large maze.
	// Coordinates are in cell units: cell (x, y) is centred on (x, y), so its corners are at +/- 0.5.

	// Walls that run along X, one row of corners at a time.
	for (int32 Y = 0; Y <= Height; ++Y)
	{
		int32 RunStart = INDEX_NONE;
		for (int32 X = 0; X <= Width; ++X)
		{
			const bool bWall = X < Width && HasWallBelow(X, Y, true);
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
			const bool bWall = Y < Height && HasWallBelow(X, Y, false);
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
	UpdateWallLines(Source);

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
	FVector2f ViewCentre((Source.Size.X - 1) * 0.5f, (Source.Size.Y - 1) * 0.5f);
	float PixelsPerCell = (Size - Padding * 2.f) / FMath::Max(Source.Size.X, Source.Size.Y);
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

	// ---- Stairs: a bar across each tile, like treads. Brighter for stairs going up, dimmer for the ones that come up from below.
	if (Source.Layout && Source.NumFloors > 1)
	{
		const auto DrawFlights = [&](const URoomLayout* Plan, const FLinearColor& Colour)
		{
			for (const FRoomStairs& Flight : Plan->GetStairs())
			{
				for (int32 Along = 0; Along < Flight.Length; ++Along)
				{
					const FIntPoint Tile = Flight.Foot + Flight.Direction * Along;
					const FVector2f Across(-Flight.Direction.Y * 0.4f, Flight.Direction.X * 0.4f);
					for (const float Offset : { -0.25f, 0.25f })
					{
						const FVector2f Middle = FVector2f(Tile.X, Tile.Y) + FVector2f(Flight.Direction.X, Flight.Direction.Y) * Offset;
						Line[0] = CellsToScreen(Middle - Across);
						Line[1] = CellsToScreen(Middle + Across);
						FSlateDrawElement::MakeLines(OutDrawElements, LayerId, WholeGeometry, Line, ESlateDrawEffect::None, Colour, true, FMath::Max(WallThickness * 0.6f, 1.f));
					}
				}
			}
		};
		DrawFlights(Source.Layout, StairsColor);
		if (Source.Below)
		{
			DrawFlights(Source.Below, StairsColor.CopyWithNewOpacity(StairsColor.A * 0.45f));
		}

		// Which floor this is.
		const FSlateFontInfo FloorFont = FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(FMath::RoundToInt32(MarkerSize * 0.8f), 7));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(Size, MarkerSize * 2.f), FSlateLayoutTransform(TopLeft + FVector2f(6.f, 4.f))),
			FString::Printf(TEXT("Floor %d of %d"), Source.Floor + 1, Source.NumFloors), FloorFont, ESlateDrawEffect::None, WallColor);
	}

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
		// Only the ones on the floor being drawn.
		if (Source.bStartHere)
		{
			DrawLabelled(Source.Start, StartColor, TEXT("S"));
		}
		if (Source.bEndHere)
		{
			DrawLabelled(Source.End, EndColor, TEXT("E"));
		}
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
				// On another floor: not on this map.
				if (Source.NumFloors > 1 && Source.FloorAt(Actor->GetActorLocation()) != Source.Floor)
				{
					continue;
				}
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
