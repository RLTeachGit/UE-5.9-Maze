/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazeKeyRingComponent.h"
#include "LockAndKey/MazeKey.h"
#include "GameFramework/Actor.h"

UMazeKeyRingComponent::UMazeKeyRingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UMazeKeyRingComponent* UMazeKeyRingComponent::GetKeyRing(AActor* Actor, bool bCreateIfMissing)
{
	if (!Actor)
	{
		return nullptr;
	}
	UMazeKeyRingComponent* Ring = Actor->FindComponentByClass<UMazeKeyRingComponent>();
	if (!Ring && bCreateIfMissing)
	{
		Ring = NewObject<UMazeKeyRingComponent>(Actor, TEXT("KeyRing"));
		Actor->AddInstanceComponent(Ring);
		Ring->RegisterComponent();
	}
	return Ring;
}

void UMazeKeyRingComponent::AddKey(FName KeyId, AMazeKey* KeyActor)
{
	KeyIds.Add(KeyId);
	KeyActors.Add(KeyActor);
	OnKeysChanged.Broadcast(this);
}

bool UMazeKeyRingComponent::RemoveKey(FName KeyId)
{
	const int32 Index = KeyIds.IndexOfByKey(KeyId);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	KeyIds.RemoveAt(Index);
	KeyActors.RemoveAt(Index);
	OnKeysChanged.Broadcast(this);
	return true;
}

void UMazeKeyRingComponent::RemoveAllKeys()
{
	if (KeyIds.Num() > 0)
	{
		KeyIds.Reset();
		KeyActors.Reset();
		OnKeysChanged.Broadcast(this);
	}
}

bool UMazeKeyRingComponent::HasKey(FName KeyId) const
{
	return KeyIds.Contains(KeyId);
}

TArray<FName> UMazeKeyRingComponent::GetKeys() const
{
	return KeyIds;
}

AMazeKey* UMazeKeyRingComponent::GetKeyActor(FName KeyId) const
{
	const int32 Index = KeyIds.IndexOfByKey(KeyId);
	return Index == INDEX_NONE ? nullptr : KeyActors[Index].Get();
}
