/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "PlayerTrackerStore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerTrackerStore)

TArray<FPlayerTrackRunInfo> UPlayerTrackerStore::FindRecordings(const FPlayerTrackQuery& Query)
{
	TArray<FPlayerTrackRunInfo> Found;
	for (const FString& Name : ListRecordings())
	{
		FPlayerTrackRecording Recording;
		if (LoadRecording(Name, Recording) && Query.Matches(Recording))
		{
			FPlayerTrackRunInfo Info = Recording.GetInfo();
			// The name it is kept under is the one that loads it, whatever the recording calls itself.
			Info.Name = Name;
			Found.Add(MoveTemp(Info));
		}
	}
	Found.StableSort([](const FPlayerTrackRunInfo& A, const FPlayerTrackRunInfo& B) { return A.StartedAt > B.StartedAt; });
	return Found;
}

FString UPlayerTrackerFileStore::GetDirectory() const
{
	return Directory.IsEmpty() ? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PlayerTracker")) : Directory;
}

FString UPlayerTrackerFileStore::GetFilePath(const FString& Name) const
{
	// Only the name is used, so a recording can never be written outside the folder.
	const FString Safe = FPaths::MakeValidFileName(FPaths::GetBaseFilename(Name), TEXT('_'));
	return FPaths::Combine(GetDirectory(), (Safe.IsEmpty() ? FString(TEXT("Recording")) : Safe) + TEXT(".json"));
}

bool UPlayerTrackerFileStore::SaveRecording(const FString& Name, const FPlayerTrackRecording& Recording)
{
	const FString Path = GetFilePath(Name);
	if (!FFileHelper::SaveStringToFile(Recording.ToJson(), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogPlayerTracker, Warning, TEXT("Could not save the recording to %s"), *Path);
		return false;
	}
	return true;
}

bool UPlayerTrackerFileStore::LoadRecording(const FString& Name, FPlayerTrackRecording& OutRecording)
{
	const FString Path = GetFilePath(Name);
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path) || !OutRecording.FromJson(Json))
	{
		UE_LOG(LogPlayerTracker, Warning, TEXT("Could not load a recording from %s"), *Path);
		return false;
	}
	return true;
}

TArray<FString> UPlayerTrackerFileStore::ListRecordings()
{
	IFileManager& Files = IFileManager::Get();
	const FString Folder = GetDirectory();
	TArray<FString> Found;
	Files.FindFiles(Found, *FPaths::Combine(Folder, TEXT("*.json")), true, false);

	TArray<TPair<FDateTime, FString>> Dated;
	for (const FString& File : Found)
	{
		Dated.Emplace(Files.GetTimeStamp(*FPaths::Combine(Folder, File)), FPaths::GetBaseFilename(File));
	}
	Dated.Sort([](const TPair<FDateTime, FString>& A, const TPair<FDateTime, FString>& B)
	{
		return A.Key != B.Key ? A.Key > B.Key : A.Value > B.Value;
	});

	TArray<FString> Names;
	for (const TPair<FDateTime, FString>& Entry : Dated)
	{
		Names.Add(Entry.Value);
	}
	return Names;
}
