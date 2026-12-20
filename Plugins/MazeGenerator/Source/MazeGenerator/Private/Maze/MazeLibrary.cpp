/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Maze/MazeLibrary.h"
#include "Maze/MazeGrid.h"
#include "UObject/Package.h"
#include "Engine/StaticMesh.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Subsystems/WorldSubsystem.h"

namespace MazeFile
{
	const TCHAR* const FormatName = TEXT("UEMaze");
	const int32 Version = 1;
	const TCHAR* const HexDigits = TEXT("0123456789ABCDEF");

	TArray<TSharedPtr<FJsonValue>> PointToJson(FIntPoint Point)
	{
		return { MakeShared<FJsonValueNumber>(Point.X), MakeShared<FJsonValueNumber>(Point.Y) };
	}

	bool PointFromJson(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FIntPoint& Point)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values) && Values->Num() == 2)
		{
			Point = FIntPoint((int32)(*Values)[0]->AsNumber(), (int32)(*Values)[1]->AsNumber());
			return true;
		}
		return false;
	}
}

FString UMazeLibrary::GetMazeFilePath(const FString& FileName)
{
	FString Path = FileName;
	Path.TrimStartAndEndInline();
	if (Path.IsEmpty())
	{
		Path = TEXT("Maze");
	}
	if (FPaths::GetExtension(Path).IsEmpty())
	{
		Path += TEXT(".json");
	}
	// Unreal's own directory nodes (Get Project Saved Directory and friends) return paths that start
	// with "../" and are relative to the engine, so those are already complete. Only a plain name or
	// sub-folder such as "MyMaze" or "Week3/MyMaze" goes into Saved/Mazes.
	FPaths::NormalizeFilename(Path);
	if (FPaths::IsRelative(Path) && !Path.StartsWith(TEXT("../")) && !Path.StartsWith(TEXT("./")))
	{
		Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Mazes"), Path);
	}
	return FPaths::ConvertRelativePathToFull(Path);
}

FString UMazeLibrary::MazeToJsonString(const UMazeGrid* Grid, const FMazeBuildSettings& Settings)
{
	if (!Grid)
	{
		return FString();
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("format"), MazeFile::FormatName);
	Root->SetNumberField(TEXT("version"), MazeFile::Version);
	Root->SetNumberField(TEXT("width"), Grid->GetWidth());
	Root->SetNumberField(TEXT("height"), Grid->GetHeight());
	Root->SetNumberField(TEXT("seed"), Settings.Seed);
	Root->SetStringField(TEXT("algorithm"), Settings.AlgorithmName);
	Root->SetNumberField(TEXT("cellSize"), Settings.CellSize);
	Root->SetNumberField(TEXT("wallHeight"), Settings.WallHeight);
	Root->SetNumberField(TEXT("wallThickness"), Settings.WallThickness);
	Root->SetArrayField(TEXT("start"), MazeFile::PointToJson(Grid->StartCell));
	Root->SetArrayField(TEXT("end"), MazeFile::PointToJson(Grid->EndCell));
	Root->SetStringField(TEXT("rowsHelp"),
		TEXT("One text row per maze row, north (highest Y) first. One hex digit per cell, X from 0 upwards. "
		     "Add up the open sides: North=1, East=2, South=4, West=8. 0 is a sealed cell, F is open on all four sides."));

	TArray<TSharedPtr<FJsonValue>> Rows;
	for (int32 Y = Grid->GetHeight() - 1; Y >= 0; --Y)
	{
		FString Row;
		Row.Reserve(Grid->GetWidth());
		for (int32 X = 0; X < Grid->GetWidth(); ++X)
		{
			Row.AppendChar(MazeFile::HexDigits[Grid->GetCellOpenMask(FIntPoint(X, Y)) & 0xF]);
		}
		Rows.Add(MakeShared<FJsonValueString>(Row));
	}
	Root->SetArrayField(TEXT("rows"), Rows);

	FString Output;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Output);
	FJsonSerializer::Serialize(Root, Writer);
	return Output;
}

bool UMazeLibrary::MazeFromJsonString(const FString& Json, UMazeGrid* Grid, FMazeBuildSettings& Settings, FString& Error)
{
	Error.Reset();
	if (!Grid)
	{
		Error = TEXT("No grid was given to load into.");
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		Error = TEXT("The file is not valid JSON.");
		return false;
	}

	FString Format;
	if (!Root->TryGetStringField(TEXT("format"), Format) || Format != MazeFile::FormatName)
	{
		Error = TEXT("The file is not a maze file (\"format\" should be \"UEMaze\").");
		return false;
	}

	int32 FileVersion = 0;
	Root->TryGetNumberField(TEXT("version"), FileVersion);
	if (FileVersion > MazeFile::Version)
	{
		Error = FString::Printf(TEXT("The file is version %d, but this plugin only reads up to version %d."), FileVersion, MazeFile::Version);
		return false;
	}

	int32 Width = 0;
	int32 Height = 0;
	if (!Root->TryGetNumberField(TEXT("width"), Width) || !Root->TryGetNumberField(TEXT("height"), Height)
		|| Width < 1 || Height < 1 || Width > 1000 || Height > 1000)
	{
		Error = TEXT("\"width\" and \"height\" must both be between 1 and 1000.");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (!Root->TryGetArrayField(TEXT("rows"), Rows) || Rows->Num() != Height)
	{
		Error = FString::Printf(TEXT("\"rows\" must contain exactly %d rows to match \"height\"."), Height);
		return false;
	}

	Grid->Initialize(Width, Height);
	for (int32 RowIndex = 0; RowIndex < Height; ++RowIndex)
	{
		FString Row;
		if (!(*Rows)[RowIndex]->TryGetString(Row) || Row.Len() != Width)
		{
			Error = FString::Printf(TEXT("Row %d must be text with exactly %d characters to match \"width\"."), RowIndex + 1, Width);
			return false;
		}
		const int32 Y = Height - 1 - RowIndex;   // Rows are stored north first.
		for (int32 X = 0; X < Width; ++X)
		{
			const TCHAR Char = Row[X];
			if (!FChar::IsHexDigit(Char))
			{
				Error = FString::Printf(TEXT("Row %d, character %d ('%c') is not a hex digit (0-9, A-F)."), RowIndex + 1, X + 1, Char);
				return false;
			}
			Grid->SetCellOpenMask(FIntPoint(X, Y), (uint8)FParse::HexDigit(Char));
		}
	}

	MazeFile::PointFromJson(Root, TEXT("start"), Grid->StartCell);
	MazeFile::PointFromJson(Root, TEXT("end"), Grid->EndCell);
	Grid->Normalize();

	// Sizes are optional. Anything missing keeps the value already in Settings.
	double Number = 0.0;
	if (Root->TryGetNumberField(TEXT("cellSize"), Number))      { Settings.CellSize = FMath::Max((float)Number, 10.f); }
	if (Root->TryGetNumberField(TEXT("wallHeight"), Number))    { Settings.WallHeight = FMath::Max((float)Number, 1.f); }
	if (Root->TryGetNumberField(TEXT("wallThickness"), Number)) { Settings.WallThickness = FMath::Max((float)Number, 1.f); }
	Root->TryGetNumberField(TEXT("seed"), Settings.Seed);
	Root->TryGetStringField(TEXT("algorithm"), Settings.AlgorithmName);
	return true;
}

bool UMazeLibrary::ExportMazeToFile(const UMazeGrid* Grid, const FMazeBuildSettings& Settings, const FString& FileName, FString& FullPath)
{
	FullPath = GetMazeFilePath(FileName);
	if (!Grid)
	{
		UE_LOG(LogMaze, Warning, TEXT("Export Maze To File: there is no maze to export."));
		return false;
	}
	if (!FFileHelper::SaveStringToFile(MazeToJsonString(Grid, Settings), *FullPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogMaze, Warning, TEXT("Export Maze To File: could not write %s"), *FullPath);
		return false;
	}
	UE_LOG(LogMaze, Log, TEXT("Maze exported to %s"), *FullPath);
	return true;
}

UMazeGrid* UMazeLibrary::ImportMazeFromFile(UObject* WorldContextObject, const FString& FileName, FMazeBuildSettings& Settings, bool& bSuccess)
{
	bSuccess = false;
	const FString FullPath = GetMazeFilePath(FileName);

	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *FullPath))
	{
		UE_LOG(LogMaze, Warning, TEXT("Import Maze From File: could not read %s"), *FullPath);
		return nullptr;
	}

	UObject* Outer = WorldContextObject ? WorldContextObject : static_cast<UObject*>(GetTransientPackage());
	UMazeGrid* Grid = NewObject<UMazeGrid>(Outer);
	FString Error;
	if (!MazeFromJsonString(Json, Grid, Settings, Error))
	{
		UE_LOG(LogMaze, Warning, TEXT("Import Maze From File: %s (%s)"), *Error, *FullPath);
		return nullptr;
	}

	bSuccess = true;
	return Grid;
}

FTransform UMazeLibrary::FitMeshToBox(const UStaticMesh* Mesh, FVector Size, FVector BottomCentre, FRotator Rotation)
{
	// With no mesh, assume the engine's 100 unit cube centred on its pivot.
	FBox Bounds(FVector(-50.0), FVector(50.0));
	if (Mesh)
	{
		const FBox MeshBounds = Mesh->GetBoundingBox();
		if (MeshBounds.IsValid)
		{
			Bounds = MeshBounds;
		}
	}

	const FVector BoundsSize = Bounds.GetSize();
	const FVector Scale(
		BoundsSize.X > UE_KINDA_SMALL_NUMBER ? Size.X / BoundsSize.X : 1.0,
		BoundsSize.Y > UE_KINDA_SMALL_NUMBER ? Size.Y / BoundsSize.Y : 1.0,
		BoundsSize.Z > UE_KINDA_SMALL_NUMBER ? Size.Z / BoundsSize.Z : 1.0);

	// Move the mesh so the centre of its bottom face sits on BottomCentre, whatever its pivot is.
	const FVector MeshBottomCentre(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
	const FVector Location = BottomCentre - Rotation.RotateVector(MeshBottomCentre * Scale);
	return FTransform(Rotation, Location, Scale);
}

FTransform UMazeLibrary::GetWallTransform(const FMazeWallSegment& Segment, const UStaticMesh* Mesh, float WallThickness, float WallHeight)
{
	return FitMeshToBox(Mesh, FVector(Segment.Length, WallThickness, WallHeight), Segment.Location, Segment.Rotation);
}

FTransform UMazeLibrary::GetPostTransform(FVector PostLocation, const UStaticMesh* Mesh, float WallThickness, float WallHeight)
{
	return FitMeshToBox(Mesh, FVector(WallThickness, WallThickness, WallHeight), PostLocation, FRotator::ZeroRotator);
}

FTransform UMazeLibrary::GetFloorTileTransform(FIntPoint Cell, const UStaticMesh* Mesh, float CellSize)
{
	const FVector Bottom = UMazeGrid::CellToLocalLocation(Cell, CellSize) - FVector(0.0, 0.0, FloorThickness);
	return FitMeshToBox(Mesh, FVector(CellSize, CellSize, FloorThickness), Bottom, FRotator::ZeroRotator);
}

FTransform UMazeLibrary::GetFloorSlabTransform(const UMazeGrid* Grid, const UStaticMesh* Mesh, float CellSize)
{
	const int32 Width = Grid ? Grid->GetWidth() : 1;
	const int32 Height = Grid ? Grid->GetHeight() : 1;
	const FVector Bottom((Width - 1) * CellSize * 0.5, (Height - 1) * CellSize * 0.5, -FloorThickness);
	return FitMeshToBox(Mesh, FVector(Width * CellSize, Height * CellSize, FloorThickness), Bottom, FRotator::ZeroRotator);
}

bool UMazeLibrary::TellHuntersLevelChanged(const UObject* WorldContextObject)
{
	// Agreed names, not a dependency: the Hunter plugin's grid is a world subsystem called HunterGrid with a
	// function called Rebuild. If the plugin is not there, the class is not found and nothing happens.
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	UClass* GridClass = FindObject<UClass>(FTopLevelAssetPath(TEXT("/Script/Hunter"), TEXT("HunterGrid")));
	if (!World || !GridClass || !GridClass->IsChildOf(UWorldSubsystem::StaticClass()))
	{
		return false;
	}
	UWorldSubsystem* Grid = World->GetSubsystemBase(GridClass);
	UFunction* Rebuild = Grid ? Grid->FindFunction(TEXT("Rebuild")) : nullptr;
	if (!Rebuild || Rebuild->ParmsSize > 0)
	{
		return false;
	}
	Grid->ProcessEvent(Rebuild, nullptr);
	return true;
}
