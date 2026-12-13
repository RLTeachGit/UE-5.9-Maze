#include "Player/MazeGameMode.h"
#include "Maze/MazeActor.h"
#include "Rooms/RoomLevelActor.h"
#include "Player/MazeCharacter.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"

AMazeGameMode::AMazeGameMode()
{
	DefaultPawnClass = AMazeCharacter::StaticClass();
}

void AMazeGameMode::RestartPlayer(AController* NewPlayer)
{
	if (bSpawnPlayerAtMazeStart && NewPlayer && GetWorld())
	{
		// The first Maze Actor in the level decides where the player starts.
		const TActorIterator<AMazeActor> It(GetWorld());
		if (It)
		{
			RestartPlayerAtTransform(NewPlayer, It->GetPlayerStartTransform());
			return;
		}
		// No maze: a Room Level actor works the same way.
		const TActorIterator<ARoomLevelActor> RoomsIt(GetWorld());
		if (RoomsIt)
		{
			RestartPlayerAtTransform(NewPlayer, RoomsIt->GetPlayerStartTransform());
			return;
		}
	}
	Super::RestartPlayer(NewPlayer);
}
