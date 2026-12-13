/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "ActorFactories/ActorFactory.h"
#include "EditorReimportHandler.h"
#include "RoomFloorPlanFactory.generated.h"

/**
 * Turns a floor plan file dragged into the Content Browser into a Room Floor Plan asset:
 * a .csv saved from a spreadsheet, or a .txt plan. Other .csv files are left for Unreal's own importers.
 * Also re-imports the asset when the file changes.
 */
UCLASS()
class URoomFloorPlanFactory : public UFactory, public FReimportHandler
{
	GENERATED_BODY()

public:
	URoomFloorPlanFactory();

	virtual FText GetDisplayName() const override;
	virtual bool FactoryCanImport(const FString& Filename) override;
	virtual UObject* FactoryCreateText(UClass* InClass, UObject* InParent, FName InName, EObjectFlags Flags, UObject* Context,
		const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn) override;

	virtual bool CanReimport(UObject* Obj, TArray<FString>& OutFilenames) override;
	virtual void SetReimportPaths(UObject* Obj, const TArray<FString>& NewReimportPaths) override;
	virtual EReimportResult::Type Reimport(UObject* Obj) override;
	virtual int32 GetPriority() const override;

private:
	/** Check a plan can be built. If not, tell the user what is wrong with it. */
	static bool CheckPlan(const FString& Text, const FString& Filename, FFeedbackContext* Warn);
};

/** Dragging a Room Floor Plan asset into a level makes a Room Level actor built from it. */
UCLASS()
class UActorFactoryRoomLevel : public UActorFactory
{
	GENERATED_BODY()

public:
	UActorFactoryRoomLevel();

	virtual bool CanCreateActorFrom(const FAssetData& AssetData, FText& OutErrorMsg) override;
	virtual void PostSpawnActor(UObject* Asset, AActor* NewActor) override;
	virtual UObject* GetAssetFromActorInstance(AActor* ActorInstance) override;
};
