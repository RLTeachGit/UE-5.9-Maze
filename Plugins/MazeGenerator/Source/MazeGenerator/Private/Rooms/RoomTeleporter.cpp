#include "Rooms/RoomTeleporter.h"
#include "Rooms/RoomLevelActor.h"
#include "Maze/MazeMarker.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"

ARoomTeleporter::ARoomTeleporter()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(SceneRoot);
	Trigger->SetBoxExtent(FVector(30.0, 30.0, 100.0));
	Trigger->SetRelativeLocation(FVector(0.0, 0.0, 100.0));
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Trigger->SetCanEverAffectNavigation(false);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ARoomTeleporter::HandleOverlap);

	Pad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pad"));
	Pad->SetupAttachment(SceneRoot);
	AMazeMarker::SetupMarkerComponent(Pad);
	PadMaterial = AMazeMarker::FindDefaultMarkerMaterial();
}

void ARoomTeleporter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateTeleporter();
}

void ARoomTeleporter::UpdateTeleporter()
{
	AMazeMarker::StyleMarker(Pad, nullptr, PadMaterial, FVector::ZeroVector, Color, 40.f, 0.f, true);
}

void ARoomTeleporter::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (Pawn && Pawn->IsPlayerControlled())
	{
		UseTeleporter(Pawn);
	}
}

void ARoomTeleporter::UseTeleporter_Implementation(APawn* Player)
{
	if (Rooms)
	{
		Rooms->TeleportToLevel(Number);
		return;
	}
	const FString Prefix = LevelPrefix.IsEmpty() ? ARoomLevelActor::RemoveNumberFromEnd(ARoomLevelActor::GetCurrentMapName(this)) : LevelPrefix;
	ARoomLevelActor::OpenMapNamed(this, FString::Printf(TEXT("%s%d"), *Prefix, Number));
}
