#include "Modules/ModuleManager.h"
#include "MazeLevelBaker.h"
#include "MazeActor.h"
#include "MazeGrid.h"
#include "MazeLibrary.h"

#include "Editor.h"
#include "FileHelpers.h"
#include "ToolMenus.h"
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
#include "UObject/StrongObjectPtr.h"

#define LOCTEXT_NAMESPACE "MazeGeneratorEditor"

class FMazeGeneratorEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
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
