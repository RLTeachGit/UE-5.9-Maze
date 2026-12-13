/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "RoomFloorPlanFactory.h"
#include "Rooms/RoomFloorPlan.h"
#include "Rooms/RoomLayout.h"
#include "Rooms/RoomLevelActor.h"
#include "Maze/MazeTypes.h"
#include "EditorFramework/AssetImportData.h"
#include "AssetRegistry/AssetData.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/MessageDialog.h"
#include "Misc/App.h"
#include "Misc/FeedbackContext.h"

#define LOCTEXT_NAMESPACE "RoomFloorPlanFactory"

URoomFloorPlanFactory::URoomFloorPlanFactory()
{
	SupportedClass = URoomFloorPlan::StaticClass();
	bCreateNew = false;
	bEditAfterNew = false;
	bEditorImport = true;
	bText = true;

	// Unreal's own CSV importer (for data tables) gives way to other importers, so this one is asked first.
	// It only takes files that really are floor plans.
	Formats.Add(TEXT("csv;Floor plan spreadsheet"));
	Formats.Add(TEXT("txt;Floor plan text"));
}

FText URoomFloorPlanFactory::GetDisplayName() const
{
	return LOCTEXT("DisplayName", "Room Floor Plan");
}

bool URoomFloorPlanFactory::FactoryCanImport(const FString& Filename)
{
	const FString Extension = FPaths::GetExtension(Filename).ToLower();
	if (Extension != TEXT("csv") && Extension != TEXT("txt"))
	{
		return false;
	}
	FString Text;
	return FFileHelper::LoadFileToString(Text, *Filename) && URoomLayout::LooksLikeFloorPlan(Text);
}

bool URoomFloorPlanFactory::CheckPlan(const FString& Text, const FString& Filename, FFeedbackContext* Warn)
{
	URoomLayout* Trial = NewObject<URoomLayout>(GetTransientPackage());
	FString Error;
	if (Trial->FromFloorPlanText(Text, Error))
	{
		if (!Trial->IsFullyConnected())
		{
			// Still usable, so only a note.
			UE_LOG(LogMaze, Warning, TEXT("Floor plan %s: part of it cannot be reached from the rest. Look for a missing doorway (D)."), *FPaths::GetCleanFilename(Filename));
		}
		return true;
	}

	const FText Message = FText::Format(LOCTEXT("BadPlan", "{0} could not be imported as a floor plan.\n\n{1}"),
		FText::FromString(FPaths::GetCleanFilename(Filename)), FText::FromString(Error));
	if (Warn)
	{
		Warn->Logf(ELogVerbosity::Error, TEXT("%s"), *Message.ToString());
	}
	if (!FApp::IsUnattended() && !GIsAutomationTesting)
	{
		FMessageDialog::Open(EAppMsgType::Ok, Message);
	}
	return false;
}

UObject* URoomFloorPlanFactory::FactoryCreateText(UClass* InClass, UObject* InParent, FName InName, EObjectFlags Flags, UObject* Context,
	const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn)
{
	const FString Text = FString::ConstructFromPtrSize(Buffer, UE_PTRDIFF_TO_INT32(BufferEnd - Buffer));
	const FString Filename = GetCurrentFilename();
	if (!CheckPlan(Text, Filename, Warn))
	{
		return nullptr;
	}

	URoomFloorPlan* Plan = NewObject<URoomFloorPlan>(InParent, InName, Flags);
	Plan->Text = Text;
	if (Plan->AssetImportData && !Filename.IsEmpty())
	{
		Plan->AssetImportData->Update(Filename);
	}
	// Importing over an asset that is already in use: rebuild the levels that use it.
	Plan->NotifyChanged();
	return Plan;
}

bool URoomFloorPlanFactory::CanReimport(UObject* Obj, TArray<FString>& OutFilenames)
{
	const URoomFloorPlan* Plan = Cast<URoomFloorPlan>(Obj);
	if (!Plan || !Plan->AssetImportData)
	{
		return false;
	}
	Plan->AssetImportData->ExtractFilenames(OutFilenames);
	return true;
}

void URoomFloorPlanFactory::SetReimportPaths(UObject* Obj, const TArray<FString>& NewReimportPaths)
{
	URoomFloorPlan* Plan = Cast<URoomFloorPlan>(Obj);
	if (Plan && Plan->AssetImportData && NewReimportPaths.Num() > 0)
	{
		Plan->AssetImportData->UpdateFilenameOnly(NewReimportPaths[0]);
	}
}

EReimportResult::Type URoomFloorPlanFactory::Reimport(UObject* Obj)
{
	URoomFloorPlan* Plan = Cast<URoomFloorPlan>(Obj);
	if (!Plan || !Plan->AssetImportData)
	{
		return EReimportResult::Failed;
	}

	const FString Filename = Plan->AssetImportData->GetFirstFilename();
	FString Text;
	if (Filename.IsEmpty() || !FFileHelper::LoadFileToString(Text, *Filename))
	{
		UE_LOG(LogMaze, Warning, TEXT("Floor plan %s: could not read its file %s"), *Plan->GetName(), *Filename);
		return EReimportResult::Failed;
	}
	if (!CheckPlan(Text, Filename, GWarn))
	{
		return EReimportResult::Failed;   // The asset keeps the last plan that worked.
	}

	Plan->Modify();
	Plan->Text = Text;
	Plan->AssetImportData->Update(Filename);
	Plan->MarkPackageDirty();
	Plan->NotifyChanged();
	return EReimportResult::Succeeded;
}

int32 URoomFloorPlanFactory::GetPriority() const
{
	return ImportPriority;
}

// -------------------------------------------------------------- Actor factory

UActorFactoryRoomLevel::UActorFactoryRoomLevel()
{
	DisplayName = LOCTEXT("ActorFactoryDisplayName", "Room Level");
	NewActorClass = ARoomLevelActor::StaticClass();
}

bool UActorFactoryRoomLevel::CanCreateActorFrom(const FAssetData& AssetData, FText& OutErrorMsg)
{
	// No asset means a plain Room Level actor, from the Place Actors panel.
	if (!AssetData.IsValid())
	{
		return true;
	}
	const UClass* AssetClass = AssetData.GetClass();
	if (AssetClass && AssetClass->IsChildOf(URoomFloorPlan::StaticClass()))
	{
		return true;
	}
	OutErrorMsg = LOCTEXT("NotAFloorPlan", "A Room Floor Plan asset is needed.");
	return false;
}

void UActorFactoryRoomLevel::PostSpawnActor(UObject* Asset, AActor* NewActor)
{
	Super::PostSpawnActor(Asset, NewActor);
	ARoomLevelActor* Rooms = Cast<ARoomLevelActor>(NewActor);
	URoomFloorPlan* Plan = Cast<URoomFloorPlan>(Asset);
	if (Rooms && Plan)
	{
		Rooms->FloorPlan = Plan;
		Rooms->GenerateLevel();
	}
}

UObject* UActorFactoryRoomLevel::GetAssetFromActorInstance(AActor* ActorInstance)
{
	const ARoomLevelActor* Rooms = Cast<ARoomLevelActor>(ActorInstance);
	return Rooms ? Rooms->FloorPlan.Get() : nullptr;
}

#undef LOCTEXT_NAMESPACE
