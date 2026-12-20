/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Modules/ModuleManager.h"
#include "MazeLevelBaker.h"
#include "Maze/MazeActor.h"
#include "Maze/MazeGrid.h"
#include "Maze/MazeLibrary.h"
#include "Rooms/RoomLevelActor.h"
#include "LockAndKey/MazePickup.h"
#include "Enemies/MazeEnemy.h"
#include "Rooms/RoomLayout.h"
#include "Rooms/RoomFloorPlan.h"
#include "Rooms/RoomTeleporter.h"

#include "Editor.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "AssetTypeActions_Base.h"
#include "EditorFramework/AssetImportData.h"
#include "FileHelpers.h"
#include "ToolMenus.h"
#include "PropertyEditorModule.h"
#include "IDetailCustomization.h"
#include "DetailLayoutBuilder.h"
#include "DetailCategoryBuilder.h"
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "HAL/IConsoleManager.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "UObject/StrongObjectPtr.h"

#define LOCTEXT_NAMESPACE "MazeGeneratorEditor"

/**
 * Moves the Maze settings to the top of the Details panel, directly under Transform.
 * Without this they sit below every component section (Static Mesh, Materials, Physics...).
 */
class FMazeActorDetails : public IDetailCustomization
{
public:
	explicit FMazeActorDetails(const TCHAR* InCategory) : Category(InCategory) {}

	static TSharedRef<IDetailCustomization> MakeInstance()
	{
		return MakeShared<FMazeActorDetails>(TEXT("Maze"));
	}

	/** The same thing for a Room Level actor, whose settings are under Rooms. */
	static TSharedRef<IDetailCustomization> MakeRoomsInstance()
	{
		return MakeShared<FMazeActorDetails>(TEXT("Rooms"));
	}

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
	{
		const FString Main = Category;
		DetailBuilder.SortCategories([Main](const TMap<FName, IDetailCategoryBuilder*>& Categories)
		{
			// Transform stays first. Everything else moves down to make room for the Maze sections.
			static const FName TransformName("TransformCommon");
			int32 TransformOrder = MAX_int32;
			for (const TPair<FName, IDetailCategoryBuilder*>& Pair : Categories)
			{
				TransformOrder = FMath::Min(TransformOrder, Pair.Value->GetSortOrder());
			}
			if (IDetailCategoryBuilder* const* Transform = Categories.Find(TransformName))
			{
				TransformOrder = (*Transform)->GetSortOrder();
			}

			int32 NextMazeOrder = TransformOrder + 1;
			for (const TPair<FName, IDetailCategoryBuilder*>& Pair : Categories)
			{
				const FString Name = Pair.Key.ToString();
				if (Pair.Key == TransformName)
				{
					continue;
				}
				if (Name == Main)
				{
					Pair.Value->SetSortOrder(TransformOrder + 1);
				}
				else if (Name.StartsWith(Main + TEXT("|")))
				{
					Pair.Value->SetSortOrder(++NextMazeOrder);
				}
				else if (Pair.Value->GetSortOrder() >= TransformOrder)
				{
					Pair.Value->SetSortOrder(Pair.Value->GetSortOrder() + 100);
				}
			}
		});
	}

private:
	FString Category;
};

/**
 * Tells the Content Browser that a Room Floor Plan comes from a file. Without this Unreal will not
 * re-import one by itself when its spreadsheet is saved, and there is no Reimport in its right-click menu.
 */
class FRoomFloorPlanActions : public FAssetTypeActions_Base
{
public:
	virtual FText GetName() const override { return LOCTEXT("RoomFloorPlanName", "Room Floor Plan"); }
	virtual FColor GetTypeColor() const override { return FColor(40, 150, 255); }
	virtual UClass* GetSupportedClass() const override { return URoomFloorPlan::StaticClass(); }
	virtual uint32 GetCategories() override { return EAssetTypeCategories::Misc; }
	virtual bool IsImportedAsset() const override { return true; }
	virtual void GetResolvedSourceFilePaths(const TArray<UObject*>& TypeAssets, TArray<FString>& OutSourceFilePaths) const override
	{
		for (UObject* Asset : TypeAssets)
		{
			const URoomFloorPlan* Plan = Cast<URoomFloorPlan>(Asset);
			if (Plan && Plan->AssetImportData)
			{
				Plan->AssetImportData->ExtractFilenames(OutSourceFilePaths);
			}
		}
	}
};

class FMazeGeneratorEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropertyModule.RegisterCustomClassLayout(AMazeActor::StaticClass()->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FMazeActorDetails::MakeInstance));

		// Show the Maze settings under the General filter button as well as All.
		PropertyModule.FindOrCreateSection(AMazeActor::StaticClass()->GetFName(), "General", LOCTEXT("General", "General"))->AddCategory("Maze");
		PropertyModule.RegisterCustomClassLayout(ARoomLevelActor::StaticClass()->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FMazeActorDetails::MakeRoomsInstance));
		PropertyModule.FindOrCreateSection(ARoomLevelActor::StaticClass()->GetFName(), "General", LOCTEXT("General", "General"))->AddCategory("Rooms");
		PropertyModule.NotifyCustomizationModuleChanged();

		FloorPlanActions = MakeShared<FRoomFloorPlanActions>();
		FAssetToolsModule::GetModule().Get().RegisterAssetTypeActions(FloorPlanActions.ToSharedRef());

		RoomBakeHandle = ARoomLevelActor::OnBakeRequested.AddRaw(this, &FMazeGeneratorEditorModule::BakeRoomActorWithDialog);
		BakeHandle = AMazeActor::OnBakeRequested.AddRaw(this, &FMazeGeneratorEditorModule::BakeActorWithDialog);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FMazeGeneratorEditorModule::RegisterMenus));

		// Maze.ImportAsLevel <maze file> <level path>, e.g. Maze.ImportAsLevel MyMaze /Game/Mazes/MyMaze
		ImportCommand = MakeUnique<FAutoConsoleCommand>(
			TEXT("Maze.ImportAsLevel"),
			TEXT("Create a new level from a maze file. Usage: Maze.ImportAsLevel <maze file> <level path>"),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FMazeGeneratorEditorModule::ImportAsLevelCommand));
	}

	virtual void ShutdownModule() override
	{
		ImportCommand.Reset();
		if (FloorPlanActions.IsValid() && FModuleManager::Get().IsModuleLoaded("AssetTools"))
		{
			FAssetToolsModule::GetModule().Get().UnregisterAssetTypeActions(FloorPlanActions.ToSharedRef());
		}
		FloorPlanActions.Reset();
		if (FPropertyEditorModule* PropertyModule = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
		{
			if (UObjectInitialized())
			{
				PropertyModule->UnregisterCustomClassLayout(AMazeActor::StaticClass()->GetFName());
				PropertyModule->UnregisterCustomClassLayout(ARoomLevelActor::StaticClass()->GetFName());
			}
		}
		AMazeActor::OnBakeRequested.Remove(BakeHandle);
		ARoomLevelActor::OnBakeRequested.Remove(RoomBakeHandle);
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}

private:
	TSharedPtr<FRoomFloorPlanActions> FloorPlanActions;

	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);
		UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
		FToolMenuSection& Section = ToolsMenu->FindOrAddSection("Maze", LOCTEXT("MazeSection", "Maze"));
		Section.AddMenuEntry(
			"ImportMazeAsLevel",
			LOCTEXT("ImportMazeAsLevel", "Import Maze as Level..."),
			LOCTEXT("ImportMazeAsLevelTooltip", "Choose a maze file exported from a Maze actor and turn it into a new level made of ordinary static meshes."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateRaw(this, &FMazeGeneratorEditorModule::ImportFileWithDialog)));
	}

	/** Ask to save unsaved work, because the new level replaces the one that is open. Returns false if the user cancels. */
	static bool ConfirmLeaveCurrentLevel()
	{
		return FEditorFileUtils::SaveDirtyPackages(/*bPromptUserToSave*/ true, /*bSaveMapPackages*/ true, /*bSaveContentPackages*/ false);
	}

	/** Ask where to create the level. Returns an empty string if the user cancels. */
	static FString AskForLevelPath(const FString& SuggestedName, const TCHAR* Folder = TEXT("/Game/Mazes"))
	{
		FSaveAssetDialogConfig Config;
		Config.DialogTitleOverride = LOCTEXT("SaveLevelTitle", "Save Level As");
		Config.DefaultPath = Folder;
		Config.DefaultAssetName = SuggestedName;
		Config.AssetClassNames.Add(UWorld::StaticClass()->GetClassPathName());
		Config.ExistingAssetPolicy = ESaveAssetDialogExistingAssetPolicy::Disallow;

		const FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
		const FString ObjectPath = ContentBrowser.Get().CreateModalSaveAssetDialog(Config);
		return ObjectPath.IsEmpty() ? FString() : FPackageName::ObjectPathToPackageName(ObjectPath);
	}

	static void ReportResult(bool bSuccess, const FString& LevelPath, const FText& Error)
	{
		if (bSuccess)
		{
			FNotificationInfo Info(FText::Format(LOCTEXT("BakeDone", "Level created: {0}"), FText::FromString(LevelPath)));
			Info.ExpireDuration = 6.f;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
		else if (FApp::IsUnattended())
		{
			UE_LOG(LogMaze, Error, TEXT("%s"), *Error.ToString());
		}
		else
		{
			FMessageDialog::Open(EAppMsgType::Ok, Error);
		}
	}

	/** Tools > Maze > Import Maze as Level... */
	void ImportFileWithDialog()
	{
		IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
		if (!DesktopPlatform)
		{
			return;
		}

		const FString DefaultFolder = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Mazes")));
		TArray<FString> Files;
		const bool bPicked = DesktopPlatform->OpenFileDialog(
			FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr),
			LOCTEXT("PickMazeFile", "Choose a maze file").ToString(),
			DefaultFolder, TEXT(""), TEXT("Maze files (*.json)|*.json"), EFileDialogFlags::None, Files);
		if (!bPicked || Files.Num() == 0)
		{
			return;
		}

		FMazeBuildSettings Settings;
		bool bLoaded = false;
		TStrongObjectPtr<UMazeGrid> Grid(UMazeLibrary::ImportMazeFromFile(GetTransientPackage(), Files[0], Settings, bLoaded));
		if (!bLoaded || !Grid.IsValid())
		{
			FMessageDialog::Open(EAppMsgType::Ok, FText::Format(
				LOCTEXT("BadFile", "{0} could not be read as a maze file. The Output Log explains what is wrong with it."),
				FText::FromString(Files[0])));
			return;
		}

		const FString LevelPath = AskForLevelPath(FPaths::GetBaseFilename(Files[0]));
		if (LevelPath.IsEmpty() || !ConfirmLeaveCurrentLevel())
		{
			return;
		}

		FMazeBakeParams Params;
		Params.Grid = Grid.Get();
		Params.Settings = Settings;
		FText Error;
		ReportResult(MazeLevelBaker::BakeToNewLevel(Params, LevelPath, Error), LevelPath, Error);
	}

	/** The Bake To Level button on a Maze actor. */
	void BakeActorWithDialog(AMazeActor* Actor)
	{
		if (!Actor || !Actor->GetGrid())
		{
			return;
		}

		// Copy everything out of the actor first: saving and switching level can destroy it.
		TStrongObjectPtr<UMazeGrid> Grid(NewObject<UMazeGrid>(GetTransientPackage()));
		Grid->CopyFrom(Actor->GetGrid());
		FMazeBakeParams Params;
		Params.Grid = Grid.Get();
		Params.Settings = Actor->GetBuildSettings();
		TStrongObjectPtr<UStaticMesh> WallMesh(Actor->WallMesh);
		TStrongObjectPtr<UStaticMesh> FloorMesh(Actor->FloorMesh);
		TStrongObjectPtr<UMaterialInterface> WallMaterial(Actor->WallMaterial);
		TStrongObjectPtr<UMaterialInterface> FloorMaterial(Actor->FloorMaterial);
		Params.WallMesh = WallMesh.Get();
		Params.FloorMesh = FloorMesh.Get();
		Params.WallMaterial = WallMaterial.Get();
		Params.FloorMaterial = FloorMaterial.Get();
		TStrongObjectPtr<UMaterialInterface> MarkerMaterial(Actor->MarkerMaterial);
		Params.bMarkers = Actor->bShowStartAndEndMarkers;
		Params.StartMarkerColor = Actor->StartMarkerColor;
		Params.EndMarkerColor = Actor->EndMarkerColor;
		Params.MarkerBeaconHeight = Actor->MarkerBeaconHeight;
		Params.MarkerMaterial = MarkerMaterial.Get();

		const FString LevelPath = AskForLevelPath(FString::Printf(TEXT("Maze_%dx%d_%d"), Grid->GetWidth(), Grid->GetHeight(), Params.Settings.Seed));
		if (LevelPath.IsEmpty() || !ConfirmLeaveCurrentLevel())
		{
			return;
		}

		FText Error;
		ReportResult(MazeLevelBaker::BakeToNewLevel(Params, LevelPath, Error), LevelPath, Error);
	}

	/** The Bake To Level button on a Room Level actor. */
	void BakeRoomActorWithDialog(ARoomLevelActor* Actor)
	{
		if (!Actor || !Actor->GetLayout())
		{
			return;
		}

		// Copy everything out of the actor first: saving and switching level can destroy it.
		TStrongObjectPtr<URoomLayout> Layout(NewObject<URoomLayout>(GetTransientPackage()));
		Layout->CopyFrom(Actor->GetLayout());
		TStrongObjectPtr<UStaticMesh> WallMesh(Actor->WallMesh);
		TStrongObjectPtr<UStaticMesh> FloorMesh(Actor->FloorMesh);
		TStrongObjectPtr<UMaterialInterface> WallMaterial(Actor->WallMaterial);
		TStrongObjectPtr<UMaterialInterface> FloorMaterial(Actor->FloorMaterial);
		TStrongObjectPtr<UMaterialInterface> RoofMaterial(Actor->RoofMaterial);
		TStrongObjectPtr<UMaterialInterface> MarkerMaterial(Actor->MarkerMaterial);
		TStrongObjectPtr<UClass> DoorClass(Actor->DoorClass.Get());

		FRoomBakeParams Params;
		Params.Layout = Layout.Get();
		Params.TileSize = Actor->TileSize;
		Params.WallHeight = Actor->WallHeight;
		Params.DoorHeight = Actor->DoorHeight;
		Params.bRoof = Actor->bRoof;
		Params.bLightsUnderRoof = Actor->bLightsUnderRoof;
		Params.LightBrightness = Actor->LightBrightness;
		Params.LightColor = Actor->LightColor;
		Params.WallMesh = WallMesh.Get();
		Params.FloorMesh = FloorMesh.Get();
		Params.WallMaterial = WallMaterial.Get();
		Params.FloorMaterial = FloorMaterial.Get();
		Params.RoofMaterial = RoofMaterial.Get();
		Params.DoorClass = DoorClass.Get();
		Params.bFitDoors = Actor->bFitDoorsToDoorways;
		Params.WallThickness = Actor->GetWallThickness();
		Params.TeleporterClass = Actor->TeleporterClass.Get();
		Params.TeleportLevelPrefix = Actor->TeleportLevelPrefix;
		Params.WindowBottom = Actor->WindowBottom;
		Params.WindowTop = Actor->WindowTop;
		Params.bBlockWindows = Actor->bBlockWindows;
		Params.bStairRails = Actor->bStairRails;
		Params.StairRailHeight = Actor->StairRailHeight;
		Params.StepHeight = Actor->StepHeight;
		// Keep the classes alive while the level is switched.
		TArray<TStrongObjectPtr<UClass>> SpawnClasses;
		for (const TSubclassOf<AMazePickup>& Class : Actor->PickupClasses)
		{
			SpawnClasses.Emplace(Class.Get());
			Params.PickupClasses.Add(Class.Get());
		}
		for (const TSubclassOf<AMazeEnemy>& Class : Actor->EnemyClasses)
		{
			SpawnClasses.Emplace(Class.Get());
			Params.EnemyClasses.Add(Class.Get());
		}
		Params.bMarkers = Actor->bShowStartAndEndMarkers;
		Params.StartMarkerColor = Actor->StartMarkerColor;
		Params.EndMarkerColor = Actor->EndMarkerColor;
		Params.MarkerBeaconHeight = Actor->MarkerBeaconHeight;
		Params.MarkerMaterial = MarkerMaterial.Get();

		const FString Suggested = Actor->FloorPlan ? (TEXT("Rooms_") + Actor->FloorPlan->GetName()) : Actor->bUseFloorPlan ? FString(TEXT("Rooms_FloorPlan")) : FString::Printf(TEXT("Rooms_%d_%d"), Layout->GetNumRooms(), Actor->Seed);
		const FString LevelPath = AskForLevelPath(Suggested, TEXT("/Game/Rooms"));
		if (LevelPath.IsEmpty() || !ConfirmLeaveCurrentLevel())
		{
			return;
		}

		FText Error;
		ReportResult(MazeLevelBaker::BakeRoomsToNewLevel(Params, LevelPath, Error), LevelPath, Error);
	}

	/** Console: Maze.ImportAsLevel <maze file> <level path>. No dialogs, so it also works from scripts. */
	void ImportAsLevelCommand(const TArray<FString>& Args)
	{
		if (Args.Num() != 2)
		{
			UE_LOG(LogMaze, Warning, TEXT("Usage: Maze.ImportAsLevel <maze file> <level path>   e.g. Maze.ImportAsLevel MyMaze /Game/Mazes/MyMaze"));
			return;
		}

		FMazeBuildSettings Settings;
		bool bLoaded = false;
		TStrongObjectPtr<UMazeGrid> Grid(UMazeLibrary::ImportMazeFromFile(GetTransientPackage(), Args[0], Settings, bLoaded));
		if (!bLoaded || !Grid.IsValid())
		{
			UE_LOG(LogMaze, Error, TEXT("Maze.ImportAsLevel: could not load maze file %s"), *UMazeLibrary::GetMazeFilePath(Args[0]));
			return;
		}

		FMazeBakeParams Params;
		Params.Grid = Grid.Get();
		Params.Settings = Settings;
		FText Error;
		if (!MazeLevelBaker::BakeToNewLevel(Params, Args[1], Error))
		{
			UE_LOG(LogMaze, Error, TEXT("Maze.ImportAsLevel: %s"), *Error.ToString());
		}
	}

	FDelegateHandle BakeHandle;
	FDelegateHandle RoomBakeHandle;
	TUniquePtr<FAutoConsoleCommand> ImportCommand;
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FMazeGeneratorEditorModule, MazeGeneratorEditor)
