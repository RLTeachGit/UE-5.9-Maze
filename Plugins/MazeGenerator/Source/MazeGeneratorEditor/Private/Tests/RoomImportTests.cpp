/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "IAssetTypeActions.h"
#include "EditorReimportHandler.h"
#include "EditorFramework/AssetImportData.h"
#include "Rooms/RoomFloorPlan.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomFloorPlanReimportTest, "Maze.Rooms.Reimport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomFloorPlanReimportTest::RunTest(const FString& Parameters)
{
	// Unreal only re-imports by itself the kinds of asset that say they come from a file.
	const TSharedPtr<IAssetTypeActions> Actions = FAssetToolsModule::GetModule().Get().GetAssetTypeActionsForClass(URoomFloorPlan::StaticClass()).Pin();
	TestTrue(TEXT("a floor plan is known to come from a file"), Actions.IsValid() && Actions->IsImportedAsset());

	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Rooms/AutomationTest/reimport_1.csv"));
	TestTrue(TEXT("file written"), FFileHelper::SaveStringToFile(FString(TEXT("#,#,#,#,#\n#,S,.,.,#\n#,#,#,#,#\n")), *File));

	URoomFloorPlan* Plan = NewObject<URoomFloorPlan>(GetTransientPackage(), NAME_None, RF_Transient);
	Plan->Text = TEXT("old");
	Plan->AssetImportData->Update(File);

	if (Actions.IsValid())
	{
		TArray<FString> Sources;
		Actions->GetResolvedSourceFilePaths({ Plan }, Sources);
		TestTrue(TEXT("the source file is reported"), Sources.Num() == 1 && FPaths::IsSamePath(Sources[0], File));
	}

	TArray<FString> Files;
	TestTrue(TEXT("can be re-imported"), FReimportManager::Instance()->CanReimport(Plan, &Files) && Files.Num() == 1);

	// The spreadsheet is saved again with a teleporter added.
	const FString Changed = TEXT("#,#,#,#,#\n#,S,.,T2,#\n#,#,#,#,#\n");
	FFileHelper::SaveStringToFile(Changed, *File);
	TestTrue(TEXT("re-import works"), FReimportManager::Instance()->Reimport(Plan, false, false, TEXT(""), nullptr, INDEX_NONE, false, true));
	TestEqual(TEXT("the plan has the new contents"), Plan->Text, Changed);

	// A mistake in the sheet: the plan keeps the last version that worked.
	FFileHelper::SaveStringToFile(FString(TEXT("#,#,#,#,#\n#,S,Q,T2,#\n#,#,#,#,#\n")), *File);
	AddExpectedMessage(TEXT("could not be imported as a floor plan"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 0);
	FReimportManager::Instance()->Reimport(Plan, false, false, TEXT(""), nullptr, INDEX_NONE, false, true);
	TestEqual(TEXT("a broken sheet leaves the plan alone"), Plan->Text, Changed);

	IFileManager::Get().Delete(*File);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
