/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterGrid.h"
#include "HunterSettings.h"
#include "HunterPathFinder.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
	/** What the grid looks for: anything that would stop a character. */
	constexpr ECollisionChannel GridChannel = ECC_Pawn;

	/** The eight squares round one, the four straight ones first. */
	const FIntPoint Around[8] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };

	int32 FloorDiv(int32 Value, int32 By)
	{
		return Value >= 0 ? Value / By : -((-Value + By - 1) / By);
	}
}

void UHunterGrid::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Settings = GetDefault<UHunterSettings>()->Grid;
}

void UHunterGrid::SetSettings(const FHunterGridSettings& NewSettings)
{
	Settings = NewSettings;
	Settings.CellSize = FMath::Max(Settings.CellSize, 1.f);
	Settings.Clearance = FMath::Max(Settings.Clearance, 1.f);
	Rebuild();
}

void UHunterGrid::Rebuild()
{
	Chunks.Reset();
	Links.Reset();
	bIgnoredFresh = false;
}

int32 UHunterGrid::GetNumColumnsLookedAt() const
{
	return Chunks.Num() * ChunkSize * ChunkSize;
}

// ------------------------------------------------------------------ What the grid leaves out

bool UHunterGrid::IsIgnored(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}
	// Characters move about, so they are never part of the level. Doors decide for themselves whether a hunter passes.
	return Actor->IsA<APawn>()
		|| (!Settings.IgnoreTag.IsNone() && Actor->ActorHasTag(Settings.IgnoreTag))
		|| Actor->FindFunction(TEXT("HunterCanPass")) != nullptr;
}

void UHunterGrid::RefreshIgnored()
{
	// Characters come and go, so look again whenever time has moved on since last time.
	UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (bIgnoredFresh && Now == IgnoredTime)
	{
		return;
	}
	IgnoredTime = Now;
	bIgnoredFresh = true;
	QueryParams = FCollisionQueryParams(SCENE_QUERY_STAT(HunterGrid), false);
	if (World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (IsIgnored(*It))
			{
				QueryParams.AddIgnoredActor(*It);
			}
		}
	}
}

// ------------------------------------------------------------------ Looking at the level

FVector2D UHunterGrid::ColumnToWorld(FIntPoint Column) const
{
	return Settings.Origin + FVector2D(Column.X, Column.Y) * Settings.CellSize;
}

FIntPoint UHunterGrid::GetColumnAt(FVector WorldLocation) const
{
	const FVector2D Local = (FVector2D(WorldLocation) - Settings.Origin) / Settings.CellSize;
	return FIntPoint(FMath::RoundToInt32(Local.X), FMath::RoundToInt32(Local.Y));
}

UHunterGrid::FChunk& UHunterGrid::GetChunk(FIntPoint ChunkCoord)
{
	if (FChunk* Found = Chunks.Find(ChunkCoord))
	{
		return *Found;
	}
	RefreshIgnored();
	FChunk& Chunk = Chunks.Add(ChunkCoord);
	Chunk.Columns.SetNum(ChunkSize * ChunkSize);
	for (int32 Y = 0; Y < ChunkSize; ++Y)
	{
		for (int32 X = 0; X < ChunkSize; ++X)
		{
			LookAtColumn(ChunkCoord * ChunkSize + FIntPoint(X, Y), Chunk.Columns[Y * ChunkSize + X]);
		}
	}
	return Chunk;
}

const TArray<UHunterGrid::FLayer>& UHunterGrid::GetLayers(FIntPoint Column)
{
	const FIntPoint ChunkCoord(FloorDiv(Column.X, ChunkSize), FloorDiv(Column.Y, ChunkSize));
	const FIntPoint Inside = Column - ChunkCoord * ChunkSize;
	return GetChunk(ChunkCoord).Columns[Inside.Y * ChunkSize + Inside.X];
}

void UHunterGrid::LookAtColumn(FIntPoint Column, TArray<FLayer>& OutLayers)
{
	OutLayers.Reset();
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector2D Middle = ColumnToWorld(Column);
	const float MinNormalZ = FMath::Cos(FMath::DegreesToRadians(Settings.MaxSlope)) - 0.001f;

	// Trace down from the top, and every time something is hit, carry on from just under it. Each top surface met
	// on the way is a place a character might stand: the roof, then upstairs, then downstairs.
	float StartZ = Settings.TopHeight;
	for (int32 Tries = 0; Tries < 400 && StartZ > Settings.BottomHeight; ++Tries)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, FVector(Middle, StartZ), FVector(Middle, Settings.BottomHeight), GridChannel, QueryParams))
		{
			break;
		}
		if (Hit.bStartPenetrating || Hit.ImpactPoint.Z >= StartZ - 0.01)
		{
			// Started inside something solid: move down through it.
			StartZ -= 10.f;
			continue;
		}
		const float Z = Hit.ImpactPoint.Z;
		const bool bFlatEnough = Hit.ImpactNormal.Z >= MinNormalZ;
		if (bFlatEnough && HasFooting(Middle, Z) && HasHeadroom(FVector(Middle, Z)))
		{
			OutLayers.Add({ Z, Hit.ImpactNormal });
		}
		StartZ = Z - 1.f;
	}
}

bool UHunterGrid::HasFooting(const FVector2D& Middle, float Z) const
{
	// Ground under the whole of a character's feet, not just the middle: so not on top of a thin wall, or right on
	// the edge of a hole.
	const UWorld* World = GetWorld();
	const float Reach = Settings.Clearance * 0.7f;
	const FVector2D Corners[4] = { { Reach, Reach }, { Reach, -Reach }, { -Reach, Reach }, { -Reach, -Reach } };
	for (const FVector2D& Corner : Corners)
	{
		FHitResult Hit;
		const FVector2D Point = Middle + Corner;
		if (!World->LineTraceSingleByChannel(Hit, FVector(Point, Z + Settings.MaxStepHeight), FVector(Point, Z - Settings.MaxStepHeight), GridChannel, QueryParams))
		{
			return false;
		}
	}
	return true;
}

bool UHunterGrid::HasHeadroom(const FVector& Feet) const
{
	const float Lift = FMath::Min(15.f, Settings.MaxStepHeight);
	const float HalfHeight = FMath::Max(Settings.AgentHeight * 0.5f, Settings.Clearance);
	return !GetWorld()->OverlapBlockingTestByChannel(Feet + FVector(0.0, 0.0, Lift + HalfHeight), FQuat::Identity, GridChannel,
		FCollisionShape::MakeCapsule(Settings.Clearance, HalfHeight), QueryParams);
}

bool UHunterGrid::FindSurfaceBetween(const FVector2D& Point, float Low, float High, float& OutZ, FVector& OutNormal) const
{
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(Point, High), FVector(Point, Low), GridChannel, QueryParams) && !Hit.bStartPenetrating)
	{
		OutZ = Hit.ImpactPoint.Z;
		OutNormal = Hit.ImpactNormal;
		return true;
	}
	return false;
}

// ------------------------------------------------------------------ Joining cells up

bool UHunterGrid::TryLink(const FHunterCell& From, const FLayer& FromLayer, FIntPoint ToColumn, bool bDropOnly, FHunterLink& OutLink)
{
	const TArray<FLayer>& ToLayers = GetLayers(ToColumn);
	const FVector2D FromXY = ColumnToWorld(From.Column);
	const FVector2D ToXY = ColumnToWorld(ToColumn);
	const float Across = FVector2D::Distance(FromXY, ToXY);
	const float SlopeRise = Across * FMath::Tan(FMath::DegreesToRadians(Settings.MaxSlope));
	const float MostUp = FMath::Max(Settings.MaxStepHeight, SlopeRise);

	// The surface a character would end up on: the highest one it could get up to.
	int32 ToLayer = INDEX_NONE;
	for (int32 Index = 0; Index < ToLayers.Num(); ++Index)
	{
		if (ToLayers[Index].Z <= FromLayer.Z + MostUp + 0.5f)
		{
			ToLayer = Index;   // Layers run from the top down, so the first that fits is the highest.
			break;
		}
	}
	if (ToLayer == INDEX_NONE)
	{
		return false;
	}

	const float ToZ = ToLayers[ToLayer].Z;
	const float Rise = ToZ - FromLayer.Z;
	const float Lift = FMath::Min(15.f, Settings.MaxStepHeight);
	const float HalfHeight = FMath::Max(Settings.AgentHeight * 0.5f, Settings.Clearance);
	const FCollisionShape Body = FCollisionShape::MakeCapsule(Settings.Clearance * 0.9f, HalfHeight);
	const FVector Up(0.0, 0.0, Lift + HalfHeight);
	const UWorld* World = GetWorld();

	const bool bStep = FMath::Abs(Rise) <= Settings.MaxStepHeight;
	const bool bSlope = !bStep && FMath::Abs(Rise) <= SlopeRise + 0.5f;
	if ((bStep || bSlope) && !bDropOnly)
	{
		if (bSlope)
		{
			// A slope, not a wall with a floor on top: the ground half way should be about half way up.
			float MiddleZ = 0.f;
			FVector MiddleNormal;
			const float Low = FMath::Min(FromLayer.Z, ToZ);
			const float High = FMath::Max(FromLayer.Z, ToZ);
			if (!FindSurfaceBetween((FromXY + ToXY) * 0.5, Low - 5.f, High + 5.f, MiddleZ, MiddleNormal)
				|| FMath::Abs(MiddleZ - (Low + High) * 0.5f) > FMath::Abs(Rise) * 0.25f + 5.f)
			{
				return false;
			}
		}
		if (World->SweepTestByChannel(FVector(FromXY, FromLayer.Z) + Up, FVector(ToXY, ToZ) + Up, FQuat::Identity, GridChannel, Body, QueryParams))
		{
			return false;
		}
		OutLink.To = FHunterCell(ToColumn, ToLayer);
		OutLink.Kind = EHunterLinkKind::Walk;
		OutLink.Cost = FVector::Distance(FVector(FromXY, FromLayer.Z), FVector(ToXY, ToZ));
		return true;
	}

	if (Rise < 0.f && -Rise <= Settings.MaxDrop)
	{
		// Over the edge, then straight down.
		const FVector OverEdge = FVector(ToXY, FromLayer.Z) + Up;
		if (World->SweepTestByChannel(FVector(FromXY, FromLayer.Z) + Up, OverEdge, FQuat::Identity, GridChannel, Body, QueryParams)
			|| World->SweepTestByChannel(OverEdge, FVector(ToXY, ToZ) + Up, FQuat::Identity, GridChannel, Body, QueryParams))
		{
			return false;
		}
		OutLink.To = FHunterCell(ToColumn, ToLayer);
		OutLink.Kind = EHunterLinkKind::Drop;
		OutLink.Cost = Across - Rise;
		return true;
	}
	return false;
}

void UHunterGrid::BuildLinks(const FHunterCell& Cell, TArray<FHunterLink>& OutLinks)
{
	OutLinks.Reset();
	const TArray<FLayer>& Layers = GetLayers(Cell.Column);
	if (!Layers.IsValidIndex(Cell.Layer))
	{
		return;
	}
	const FLayer FromLayer = Layers[Cell.Layer];   // A copy: looking at more of the level may move the array.
	RefreshIgnored();

	bool bStraight[4] = { false, false, false, false };
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const bool bDiagonal = Index >= 4;
		if (bDiagonal)
		{
			// Only cut a corner when both ways round it are open, so routes never clip a wall's end.
			const FIntPoint Step = Around[Index];
			const bool bAlongX = bStraight[Step.X > 0 ? 0 : 1];
			const bool bAlongY = bStraight[Step.Y > 0 ? 2 : 3];
			if (!bAlongX || !bAlongY)
			{
				continue;
			}
		}
		FHunterLink Link;
		bool bFound = TryLink(Cell, FromLayer, Cell.Column + Around[Index], false, Link);
		if (!bFound && !bDiagonal)
		{
			// The square at the very edge of a ledge or a hole has nowhere to stand, above or below: a character
			// steps over it as it falls. So look one further for somewhere to land.
			bFound = TryLink(Cell, FromLayer, Cell.Column + Around[Index] * 2, true, Link);
		}
		if (bFound)
		{
			if (bDiagonal && Link.Kind != EHunterLinkKind::Walk)
			{
				continue;
			}
			if (!bDiagonal)
			{
				bStraight[Index] = Link.Kind == EHunterLinkKind::Walk;
			}
			OutLinks.Add(Link);
		}
	}
}

// ------------------------------------------------------------------ Questions

bool UHunterGrid::FindCell(FVector WorldLocation, FHunterCell& Cell)
{
	Cell = FHunterCell();
	const FIntPoint Centre = GetColumnAt(WorldLocation);
	const float Highest = WorldLocation.Z + Settings.MaxStepHeight;
	float BestDistance = TNumericLimits<float>::Max();
	for (int32 Ring = 0; Ring <= 2 && !Cell.IsValid(); ++Ring)
	{
		for (int32 Y = -Ring; Y <= Ring; ++Y)
		{
			for (int32 X = -Ring; X <= Ring; ++X)
			{
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring)
				{
					continue;
				}
				const FIntPoint Column = Centre + FIntPoint(X, Y);
				const TArray<FLayer>& Layers = GetLayers(Column);
				for (int32 Index = 0; Index < Layers.Num(); ++Index)
				{
					if (Layers[Index].Z <= Highest)
					{
						const float Distance = FVector::DistSquared(FVector(ColumnToWorld(Column), Layers[Index].Z), WorldLocation);
						if (Distance < BestDistance)
						{
							BestDistance = Distance;
							Cell = FHunterCell(Column, Index);
						}
						break;   // The highest surface under the place is the one it is on.
					}
				}
			}
		}
	}
	return Cell.IsValid();
}

bool UHunterGrid::IsCellValid(const FHunterCell& Cell)
{
	return GetLayers(Cell.Column).IsValidIndex(Cell.Layer);
}

FVector UHunterGrid::GetCellLocation(const FHunterCell& Cell)
{
	const TArray<FLayer>& Layers = GetLayers(Cell.Column);
	return FVector(ColumnToWorld(Cell.Column), Layers.IsValidIndex(Cell.Layer) ? Layers[Cell.Layer].Z : 0.f);
}

TArray<FHunterLink> UHunterGrid::GetLinks(const FHunterCell& Cell)
{
	if (const TArray<FHunterLink>* Found = Links.Find(Cell))
	{
		return *Found;
	}
	TArray<FHunterLink> Built;
	BuildLinks(Cell, Built);
	Links.Add(Cell, Built);
	return Built;
}

TArray<FHunterCell> UHunterGrid::GetCellsNear(FVector WorldLocation, float Radius)
{
	TArray<FHunterCell> Cells;
	const FIntPoint Centre = GetColumnAt(WorldLocation);
	const int32 Reach = FMath::CeilToInt32(Radius / Settings.CellSize);
	for (int32 Y = -Reach; Y <= Reach; ++Y)
	{
		for (int32 X = -Reach; X <= Reach; ++X)
		{
			const FIntPoint Column = Centre + FIntPoint(X, Y);
			if (FVector2D::Distance(ColumnToWorld(Column), FVector2D(WorldLocation)) > Radius)
			{
				continue;
			}
			const int32 NumLayers = GetLayers(Column).Num();
			for (int32 Layer = 0; Layer < NumLayers; ++Layer)
			{
				Cells.Add(FHunterCell(Column, Layer));
			}
		}
	}
	return Cells;
}

void UHunterGrid::ShowGrid(FVector WorldLocation, float Radius, float Seconds)
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector Above(0.0, 0.0, 4.0);
	for (const FHunterCell& Cell : GetCellsNear(WorldLocation, Radius))
	{
		const FVector Here = GetCellLocation(Cell) + Above;
		if (Here.Z > WorldLocation.Z + Settings.AgentHeight)
		{
			continue;   // Roofs and floors overhead would hide the floor you are looking at.
		}
		const bool bUpper = Cell.Layer < GetLayers(Cell.Column).Num() - 1;
		DrawDebugPoint(World, Here, 7.f, bUpper ? FColor(60, 140, 255) : FColor(60, 220, 90), false, Seconds);
		for (const FHunterLink& Link : GetLinks(Cell))
		{
			const FVector There = GetCellLocation(Link.To) + Above;
			if (Link.Kind == EHunterLinkKind::Drop)
			{
				DrawDebugDirectionalArrow(World, Here, There, 12.f, FColor(255, 150, 30), false, Seconds, 0, 1.5f);
			}
			else if (GetTypeHash(Cell) < GetTypeHash(Link.To))   // Each way that goes both ways, once.
			{
				DrawDebugLine(World, Here, There, FColor(170, 170, 170), false, Seconds, 0, 1.f);
			}
		}
	}
#endif
}

// ------------------------------------------------------------------ Routes

bool UHunterGrid::FindPath(FVector From, FVector To, const FHunterRouteSettings& RouteSettings, FHunterPath& Path, UObject* Hunter, bool bRecordSearch)
{
	Path = FHunterPath();
	FHunterCell Start, Goal;
	if (!FindCell(From, Start) || !FindCell(To, Goal))
	{
		return false;
	}
	FHunterPathFinder Finder(*this, RouteSettings, Hunter);
	return Finder.FindPath(Start, Goal, Path, bRecordSearch);
}

void UHunterGrid::ClaimRoute(UObject* Hunter, const FHunterPath& Path)
{
	if (!Hunter)
	{
		return;
	}
	// The route itself counts fully, and the squares beside it a little, so a route one cell over is not "different".
	TMap<FIntPoint, float>& Weights = Claims.FindOrAdd(TObjectKey<UObject>(Hunter));
	Weights.Reset();
	for (const FHunterCell& Cell : Path.Cells)
	{
		for (int32 Y = -2; Y <= 2; ++Y)
		{
			for (int32 X = -2; X <= 2; ++X)
			{
				const int32 Away = FMath::Max(FMath::Abs(X), FMath::Abs(Y));
				const float Weight = Away == 0 ? 1.f : Away == 1 ? 0.6f : 0.3f;
				float& Kept = Weights.FindOrAdd(Cell.Column + FIntPoint(X, Y));
				Kept = FMath::Max(Kept, Weight);
			}
		}
	}
}

void UHunterGrid::BlockColumnFor(UObject* Hunter, FIntPoint Column, float Seconds)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	Blocked.FindOrAdd(TObjectKey<UObject>(Hunter)).Add(Column, Now + Seconds);
}

bool UHunterGrid::IsBlockedFor(FIntPoint Column, const UObject* Hunter) const
{
	const TMap<FIntPoint, double>* Mine = Blocked.Find(TObjectKey<UObject>(Hunter));
	const double* Until = Mine ? Mine->Find(Column) : nullptr;
	return Until && (!GetWorld() || GetWorld()->GetTimeSeconds() < *Until);
}

void UHunterGrid::ReleaseRoute(UObject* Hunter)
{
	Claims.Remove(TObjectKey<UObject>(Hunter));
	Blocked.Remove(TObjectKey<UObject>(Hunter));
}

float UHunterGrid::GetOthersRouteWeight(FIntPoint Column, const UObject* Hunter) const
{
	float Total = 0.f;
	for (const TPair<TObjectKey<UObject>, TMap<FIntPoint, float>>& Claim : Claims)
	{
		if (Claim.Key.ResolveObjectPtr() == Hunter || !Claim.Key.ResolveObjectPtr())
		{
			continue;   // Its own route, or a hunter that has gone.
		}
		if (const float* Weight = Claim.Value.Find(Column))
		{
			Total += *Weight;
		}
	}
	return FMath::Min(Total, 2.f);
}

void UHunterGrid::ShowPath(const FHunterPath& Path, FLinearColor Color, float Seconds, bool bShowSearch)
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World || Path.Points.Num() == 0)
	{
		return;
	}
	const FVector Above(0.0, 0.0, 10.0);
	if (bShowSearch)
	{
		for (const FVector& Looked : Path.Searched)
		{
			DrawDebugPoint(World, Looked + FVector(0.0, 0.0, 5.0), 6.f, FColor(170, 80, 255), false, Seconds);
		}
	}
	for (int32 Index = 1; Index < Path.Points.Num(); ++Index)
	{
		DrawDebugLine(World, Path.Points[Index - 1] + Above, Path.Points[Index] + Above, Color.ToFColor(true), false, Seconds, 0, 4.f);
	}
	DrawDebugSphere(World, Path.Points[0] + Above, 15.f, 8, FColor(40, 220, 60), false, Seconds);
	DrawDebugSphere(World, Path.Points.Last() + Above, 15.f, 8, Path.bReachesGoal ? FColor(230, 40, 30) : FColor(255, 150, 30), false, Seconds);
#endif
}

// ------------------------------------------------------------------ Console

static FAutoConsoleCommandWithWorldAndArgs GHunterShowGridCommand(TEXT("Hunter.ShowGrid"),
	TEXT("Draw the hunter grid round the player for a while. Optional: how far (default 800) and how many seconds (default 10): Hunter.ShowGrid 1500 30"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UHunterGrid* Grid = World ? World->GetSubsystem<UHunterGrid>() : nullptr;
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (Grid && Pawn)
		{
			const float Radius = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 800.f;
			const float Seconds = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 10.f;
			Grid->ShowGrid(Pawn->GetActorLocation(), Radius > 0.f ? Radius : 800.f, Seconds > 0.f ? Seconds : 10.f);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GHunterShowPathCommand(TEXT("Hunter.ShowPath"),
	TEXT("Plan a route from the player to where the player is looking, and draw it with every cell A* looked at. Optional: Route Variety from 0 to 1, then a seed: Hunter.ShowPath 1 7"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UHunterGrid* Grid = World ? World->GetSubsystem<UHunterGrid>() : nullptr;
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!Grid || !Pawn)
		{
			return;
		}
		FVector EyeLocation;
		FRotator EyeRotation;
		Player->GetPlayerViewPoint(EyeLocation, EyeRotation);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(HunterShowPath), false, Pawn);
		if (!World->LineTraceSingleByChannel(Hit, EyeLocation, EyeLocation + EyeRotation.Vector() * 10000.0, ECC_Visibility, Params))
		{
			return;
		}
		FHunterRouteSettings Route;
		Route.RouteVariety = Args.Num() > 0 ? FMath::Clamp(FCString::Atof(*Args[0]), 0.f, 1.f) : 0.f;
		Route.VarietySeed = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		FHunterPath Path;
		Grid->FindPath(Pawn->GetActorLocation(), Hit.ImpactPoint, Route, Path, nullptr, true);
		Grid->ShowPath(Path, FLinearColor(1.f, 0.9f, 0.1f), 15.f, true);
		UE_LOG(LogTemp, Display, TEXT("Hunter route: %s, %d cells long, cost %.0f, %d cells looked at."),
			Path.bReachesGoal ? TEXT("reaches the goal") : TEXT("does not reach the goal"), Path.Cells.Num(), Path.Cost, Path.CellsLookedAt);
	}));

static FAutoConsoleCommandWithWorld GHunterRebuildCommand(TEXT("Hunter.Rebuild"), TEXT("Make the hunter grid look at the level again."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (UHunterGrid* Grid = World ? World->GetSubsystem<UHunterGrid>() : nullptr)
		{
			Grid->Rebuild();
		}
	}));
