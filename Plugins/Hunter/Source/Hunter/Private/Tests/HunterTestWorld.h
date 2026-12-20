/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"

/** Building small test levels out of boxes, for the Hunter tests. */
namespace HunterTestWorld
{
	/** A solid box: its middle, its size, and how much it is tipped up (pitch, in degrees). */
	inline AStaticMeshActor* Box(UWorld* World, const FVector& Middle, const FVector& Size, float Pitch = 0.f, FName Tag = NAME_None)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Middle, FRotator(Pitch, 0.f, 0.f), Parameters);
		Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Actor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		Actor->SetActorScale3D(Size / 100.0);   // The engine cube is 100 on a side.
		if (!Tag.IsNone())
		{
			Actor->Tags.Add(Tag);
		}
		return Actor;
	}

	/** A box by its corners. */
	inline AStaticMeshActor* Block(UWorld* World, const FVector& Min, const FVector& Max, FName Tag = NAME_None)
	{
		return Box(World, (Min + Max) * 0.5, Max - Min, 0.f, Tag);
	}

	/** A thin wall, 25 thick, along X (at a fixed Y) or along Y (at a fixed X), from one end to the other. */
	inline AStaticMeshActor* WallAlongY(UWorld* World, float X, float FromY, float ToY, float Height = 300.f)
	{
		return Block(World, FVector(X - 12.5f, FromY, 0.f), FVector(X + 12.5f, ToY, Height));
	}

	inline AStaticMeshActor* WallAlongX(UWorld* World, float Y, float FromX, float ToX, float Height = 300.f)
	{
		return Block(World, FVector(FromX, Y - 12.5f, 0.f), FVector(ToX, Y + 12.5f, Height));
	}

	/** A world to build in, and its removal afterwards. */
	inline UWorld* MakeWorld()
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		return World;
	}

	inline void RemoveWorld(UWorld* World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
}

#endif
