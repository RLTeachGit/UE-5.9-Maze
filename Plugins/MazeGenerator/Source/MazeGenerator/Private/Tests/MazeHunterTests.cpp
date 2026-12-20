/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LockAndKey/MazeDoor.h"
#include "LockAndKey/MazeDoorMoverComponent.h"
#include "Maze/MazeLibrary.h"

#if WITH_DEV_AUTOMATION_TESTS

// Maze Generator and the Hunter plugin know each other only by agreed names. These check Maze Generator's side.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeHunterNamesTest, "Maze.Hunters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMazeHunterNamesTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);

	// ---- Telling hunters the walls changed
	const bool bHunterPlugin = FindObject<UClass>(FTopLevelAssetPath(TEXT("/Script/Hunter"), TEXT("HunterGrid"))) != nullptr;
	if (bHunterPlugin)
	{
		TestTrue(TEXT("with the Hunter plugin, Tell Hunters Level Changed finds the hunter grid and tells it"), UMazeLibrary::TellHuntersLevelChanged(World));
	}
	else
	{
		AddInfo(TEXT("The Hunter plugin is not in this project, so only its absence is checked."));
		TestFalse(TEXT("without the Hunter plugin, Tell Hunters Level Changed does nothing"), UMazeLibrary::TellHuntersLevelChanged(World));
	}
	TestFalse(TEXT("with no world, it does nothing"), UMazeLibrary::TellHuntersLevelChanged(nullptr));

	// ---- Doors answering hunters
	AMazeDoor* Door = World->SpawnActor<AMazeDoor>(FVector::ZeroVector, FRotator::ZeroRotator);
	UFunction* Answer = Door->FindFunction(TEXT("HunterCanPass"));
	TestNotNull(TEXT("a Maze Door has a function called HunterCanPass, for hunters to find by name"), Answer);
	FBoolProperty* Result = Answer ? CastField<FBoolProperty>(Answer->GetReturnProperty()) : nullptr;
	FObjectPropertyBase* Input = nullptr;
	for (TFieldIterator<FProperty> It(Answer); Answer && It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		if (!It->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm))
		{
			Input = CastField<FObjectPropertyBase>(*It);
		}
	}
	TestTrue(TEXT("taking the hunter, and answering yes or no"), Result != nullptr && Input != nullptr && Input->PropertyClass == AActor::StaticClass());

	AActor* Hunter = World->SpawnActor<AActor>(FVector(-200, 0, 0), FRotator::ZeroRotator);
	TestTrue(TEXT("a door starts locked"), Door->IsLocked());
	TestFalse(TEXT("a locked door does not let a hunter pass"), Door->HunterCanPass(Hunter));
	TestTrue(TEXT("and stays shut"), Door->GetMover()->IsClosed() && !Door->GetMover()->IsMoving());
	Door->ForceUnlock();
	TestTrue(TEXT("an unlocked one does"), Door->HunterCanPass(Hunter));
	TestTrue(TEXT("and opens if it is shut"), Door->GetMover()->IsMoving() || Door->GetMover()->IsOpen());

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
