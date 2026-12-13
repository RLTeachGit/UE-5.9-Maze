/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Rooms/RoomFloorPlan.h"
#include "Rooms/RoomLevelActor.h"
#include "UObject/UObjectIterator.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "EditorFramework/AssetImportData.h"
#include "UObject/AssetRegistryTagsContext.h"
#endif

void URoomFloorPlan::NotifyChanged()
{
	for (TObjectIterator<ARoomLevelActor> It; It; ++It)
	{
		ARoomLevelActor* Actor = *It;
		if (IsValid(Actor) && Actor->FloorPlan == this && Actor->GetWorld() && !Actor->IsTemplate())
		{
			Actor->GenerateLevel();
		}
	}
}

#if WITH_EDITOR
void URoomFloorPlan::PostInitProperties()
{
	Super::PostInitProperties();
	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		AssetImportData = NewObject<UAssetImportData>(this, TEXT("AssetImportData"));
	}
}

void URoomFloorPlan::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	// Lets Unreal notice when the source file changes and offer to import it again.
	if (AssetImportData)
	{
		Context.AddTag(FAssetRegistryTag(SourceFileTagName(), AssetImportData->GetSourceData().ToJson(), FAssetRegistryTag::TT_Hidden));
	}
	Super::GetAssetRegistryTags(Context);
}

void URoomFloorPlan::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	NotifyChanged();
}
#endif
