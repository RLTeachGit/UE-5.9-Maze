#include "Modules/ModuleManager.h"
#include "MazeLevelBaker.h"
#include "Maze/MazeActor.h"
#include "Maze/MazeGrid.h"
#include "Maze/MazeLibrary.h"

#include "Editor.h"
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
	static TSharedRef<IDetailCustomization> MakeInstance()
	{
		return MakeShared<FMazeActorDetails>();
	}

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
	{
		DetailBuilder.SortCategories([](const TMap<FName, IDetailCategoryBuilder*>& Categories)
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
				if (Name == TEXT("Maze"))
				{
					Pair.Value->SetSortOrder(TransformOrder + 1);
				}
				else if (Name.StartsWith(TEXT("Maze|")))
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
		PropertyModule.NotifyCustomizationModuleChanged();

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
		if (FPropertyEditorModule* PropertyModule = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
		{
			if (UObjectInitialized())
			{
				PropertyModule->UnregisterCustomClassLayout(AMazeActor::StaticClass()->GetFName());
			}
		}
		AMazeActor::OnBakeRequested.Remove(BakeHandle);
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}

private:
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
	static FString AskForLevelPath(const FString& SuggestedName)
	{
		FSaveAssetDialogConfig Config;
		Config.DialogTitleOverride = LOCTEXT("SaveLevelTitle", "Save Maze Level As");
		Config.DefaultPath = TEXT("/Game/Mazes");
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
			FNotificationInfo Info(FText::Format(LOCTEXT("BakeDone", "Maze level created: {0}"), FText::FromString(LevelPath)));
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
	TUniquePtr<FAutoConsoleCommand> ImportCommand;
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FMazeGeneratorEditorModule, MazeGeneratorEditor)
