/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Level/LevelSetup.h"
#include "Rooms/RoomLevelActor.h"
#include "LockAndKey/MazePickup.h"
#include "Enemies/MazeEnemy.h"
#include "GameFramework/Pawn.h"
#include "Rooms/RoomTeleporter.h"
#include "Player/MazeCharacter.h"
#include "Maze/MazeTypes.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

ALevelSetup::ALevelSetup()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")));
	PlayerCharacterClass = AMazeCharacter::StaticClass();
	TeleporterClass = ARoomTeleporter::StaticClass();
}

ALevelSetup* ALevelSetup::Find(UWorld* World, bool bCreate)
{
	if (!World)
	{
		return nullptr;
	}
	if (const TActorIterator<ALevelSetup> It(World); It)
	{
		return *It;
	}
	if (bCreate && World->IsGameWorld())
	{
		FActorSpawnParameters Parameters;
		Parameters.ObjectFlags |= RF_Transient;
		return World->SpawnActor<ALevelSetup>(ALevelSetup::StaticClass(), FTransform::Identity, Parameters);
	}
	return nullptr;
}

void ALevelSetup::BeginPlay()
{
	Super::BeginPlay();
	SpawnPickupsAndEnemies();

	if (bMovePlayerToStart && HasAuthority() && HasStart())
	{
		// A player's pawn can arrive a moment after the level starts, so keep checking for a few seconds.
		PlayerAttemptsLeft = 30;
		PlacePlayers();
	}
}

TArray<ALevelMarker*> ALevelSetup::GetMarkers(ELevelMarkerKind Kind) const
{
	TArray<ALevelMarker*> Result;
	for (TActorIterator<ALevelMarker> It(GetWorld()); It; ++It)
	{
		if (It->Kind == Kind)
		{
			Result.Add(*It);
		}
	}
	return Result;
}

void ALevelSetup::SpawnPickupsAndEnemies()
{
	for (AActor* Old : Spawned)
	{
		if (IsValid(Old))
		{
			Old->Destroy();
		}
	}
	Spawned.Reset();

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !HasAuthority())
	{
		return;
	}

	TSet<FString> Missing;
	for (TActorIterator<ALevelMarker> It(World); It; ++It)
	{
		ALevelMarker* Marker = *It;
		const ELevelMarkerKind Kind = Marker->Kind;
		if (Kind == ELevelMarkerKind::Start || Kind == ELevelMarkerKind::End)
		{
			continue;
		}
		const FTransform Where = Marker->GetSpawnTransform();
		FActorSpawnParameters Parameters;
		Parameters.Owner = this;

		if (Kind == ELevelMarkerKind::Teleporter)
		{
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			UClass* Class = Marker->ActorClass && Marker->ActorClass->IsChildOf(ARoomTeleporter::StaticClass()) ? Marker->ActorClass.Get()
				: TeleporterClass ? TeleporterClass.Get() : ARoomTeleporter::StaticClass();
			if (ARoomTeleporter* Teleporter = World->SpawnActor<ARoomTeleporter>(Class, Where, Parameters))
			{
				Teleporter->Number = Marker->Number;
				Teleporter->LevelPrefix = TeleportLevelPrefix;
				Spawned.Add(Teleporter);
			}
			continue;
		}

		const bool bPickup = Kind == ELevelMarkerKind::Pickup;
		const int32 Entry = Marker->Number - 1;
		UClass* Class = Marker->ActorClass.Get();
		if (!Class)
		{
			Class = bPickup
				? (PickupClasses.IsValidIndex(Entry) ? PickupClasses[Entry].Get() : nullptr)
				: (EnemyClasses.IsValidIndex(Entry) ? EnemyClasses[Entry].Get() : nullptr);
		}
		if (!Class)
		{
			Missing.Add(Marker->GetSymbol());
			continue;
		}
		// Pickups go exactly where they are marked. Enemies are nudged if they would start inside something.
		Parameters.SpawnCollisionHandlingOverride = bPickup
			? ESpawnActorCollisionHandlingMethod::AlwaysSpawn : ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (AActor* Made = World->SpawnActor<AActor>(Class, Where, Parameters))
		{
			Spawned.Add(Made);
			if (bPickup)
			{
				ReceivePickupSpawned(Made, Marker->Number, Marker);
			}
			else
			{
				ReceiveEnemySpawned(Made, Marker->Number, Marker);
			}
		}
	}

	if (Missing.Num() > 0)
	{
		TArray<FString> Names = Missing.Array();
		Names.Sort();
		UE_LOG(LogMaze, Warning, TEXT("%s: the level has markers for %s, but nothing is set for them in Pickup Classes or Enemy Classes on the Level Setup, so nothing was made there."),
			*GetName(), *FString::Join(Names, TEXT(", ")));
	}
}

TArray<AActor*> ALevelSetup::GetSpawnedPickupsAndEnemies() const
{
	TArray<AActor*> Result;
	for (AActor* Made : Spawned)
	{
		if (IsValid(Made))
		{
			Result.Add(Made);
		}
	}
	return Result;
}

bool ALevelSetup::HasStart() const
{
	return ALevelMarker::FindFirst(GetWorld(), ELevelMarkerKind::Start) != nullptr;
}

FTransform ALevelSetup::GetPlayerStartTransform() const
{
	const ALevelMarker* Start = ALevelMarker::FindFirst(GetWorld(), ELevelMarkerKind::Start);
	return Start ? Start->GetSpawnTransform() : GetActorTransform();
}

void ALevelSetup::MovePlayersToStart()
{
	UWorld* World = GetWorld();
	if (!World || !HasStart())
	{
		return;
	}
	const FTransform Start = GetPlayerStartTransform();
	for (TActorIterator<APlayerController> It(World); It; ++It)
	{
		APlayerController* Player = *It;
		APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		Pawn->TeleportTo(Start.GetLocation(), Start.Rotator(), false, true);
		Player->SetControlRotation(Start.Rotator());
		if (ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			Character->GetCharacterMovement()->StopMovementImmediately();
		}
	}
}

ACharacter* ALevelSetup::GivePlayerMazeCharacter(APlayerController* Player)
{
	UWorld* World = GetWorld();
	APawn* OldPawn = Player ? Player->GetPawn() : nullptr;
	if (!World || !Player || !PlayerCharacterClass || (OldPawn && OldPawn->IsA<ACharacter>()))
	{
		return nullptr;
	}
	const FTransform Start = GetPlayerStartTransform();
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ACharacter* Character = World->SpawnActor<ACharacter>(PlayerCharacterClass, Start, Parameters);
	if (!Character)
	{
		return nullptr;
	}
	Player->Possess(Character);
	Player->SetControlRotation(Start.Rotator());
	if (OldPawn)
	{
		OldPawn->Destroy();
	}
	return Character;
}

void ALevelSetup::PlacePlayers()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FTransform Start = GetPlayerStartTransform();
	bool bWaiting = World->GetNumPlayerControllers() == 0;
	for (TActorIterator<APlayerController> It(World); It; ++It)
	{
		APlayerController* Player = *It;
		if (!Player || PlacedPlayers.Contains(Player))
		{
			continue;
		}
		APawn* Pawn = Player->GetPawn();
		if (!Pawn)
		{
			bWaiting = true;   // No pawn yet: it may still be on its way.
			continue;
		}
		PlacedPlayers.Add(Player);
		if (bUseMazeCharacter && GivePlayerMazeCharacter(Player))
		{
			continue;
		}
		Pawn->TeleportTo(Start.GetLocation(), Start.Rotator(), false, true);
		Player->SetControlRotation(Start.Rotator());
	}

	if (bWaiting && --PlayerAttemptsLeft > 0)
	{
		World->GetTimerManager().SetTimer(PlayerTimer, this, &ALevelSetup::PlacePlayers, 0.1f, false);
	}
}

FString ALevelSetup::GetTeleportLevelName(int32 Number) const
{
	const FString Prefix = TeleportLevelPrefix.IsEmpty()
		? ARoomLevelActor::RemoveNumberFromEnd(ARoomLevelActor::GetCurrentMapName(this)) : TeleportLevelPrefix;
	return FString::Printf(TEXT("%s%d"), *Prefix, Number);
}

bool ALevelSetup::TeleportToLevel(int32 Number)
{
	const FString Name = GetTeleportLevelName(Number);
	if (ARoomLevelActor::OpenMapNamed(this, Name))
	{
		return true;
	}
	UE_LOG(LogMaze, Warning, TEXT("%s: teleporter T%d has nowhere to go. Make a map called %s, or set Teleport Level Prefix."), *GetName(), Number, *Name);
	return false;
}

void ALevelSetup::NotifyGoalReached(ALevelMarker* Marker, APawn* Player)
{
	ReceiveGoalReached(Marker, Player);
	OnGoalReached.Broadcast(Marker, Player);
}
