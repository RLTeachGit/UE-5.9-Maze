/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "LockAndKey/MazeDoorMoverComponent.h"
#include "LockAndKey/MazeLock.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"

namespace
{
	/** A door that has shrunk away is this big, not nothing, so the engine never has to divide by zero. */
	const float ShrunkScale = 0.001f;

	/** The door and everything hanging under it that belongs to the same actor. */
	TArray<USceneComponent*> DoorParts(USceneComponent* Door)
	{
		TArray<USceneComponent*> Parts;
		Door->GetChildrenComponents(true, Parts);
		Parts.Add(Door);
		Parts.RemoveAll([Door](const USceneComponent* Part) { return !Part || Part->GetOwner() != Door->GetOwner(); });
		return Parts;
	}
}

UMazeDoorMoverComponent::UMazeDoorMoverComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UMazeDoorMoverComponent::BeginPlay()
{
	Super::BeginPlay();

	if (AMazeLock* Lock = Cast<AMazeLock>(GetOwner()))
	{
		Lock->OnUnlocked.AddUniqueDynamic(this, &UMazeDoorMoverComponent::HandleUnlocked);
		Lock->OnLocked.AddUniqueDynamic(this, &UMazeDoorMoverComponent::HandleLocked);
	}
	// The start position is set on the first tick, not here: a level that fits its doors to their doorways
	// does so just after the door is made, and the door has to be measured after that.
	SetComponentTickEnabled(true);
}

void UMazeDoorMoverComponent::HandleUnlocked(AMazeLock* Lock, FName KeyId, AActor* ByWhom)
{
	if (bFollowLock)
	{
		if (bOpenAwayFromOpener && ByWhom)
		{
			OpenAwayFrom(ByWhom);
		}
		else
		{
			Open();
		}
	}
}

void UMazeDoorMoverComponent::HandleLocked(AMazeLock* Lock)
{
	if (bFollowLock)
	{
		Close();
	}
}

void UMazeDoorMoverComponent::Open()
{
	MoveTowards(true);
}

void UMazeDoorMoverComponent::OpenAwayFrom(AActor* Opener)
{
	EnsureStarted();
	if (Opener && Mode == EMazeDoorMode::Rotate && !bMoving && IsClosed())
	{
		CaptureClosed();
		if (bHasClosed)
		{
			// Which way does the middle of the door go when it turns the way Angle says? If that is towards
			// the opener, turn the other way.
			const FVector Line = Axis == EMazeDoorAxis::X ? FVector::ForwardVector : Axis == EMazeDoorAxis::Y ? FVector::RightVector : FVector::UpVector;
			const FVector Arm = ClosedBox.GetCenter() - Pivot;
			const FVector Travel = FQuat(Line, FMath::DegreesToRadians(Angle >= 0.f ? 10.f : -10.f)).RotateVector(Arm) - Arm;
			const FVector ToOpener = ClosedSpaceToWorld.InverseTransformPosition(Opener->GetActorLocation()) - ClosedBox.GetCenter();
			const float Chosen = FVector::DotProduct(Travel, ToOpener) > 0.0 ? -1.f : 1.f;
			MoveTowards(true, Chosen);
			return;
		}
	}
	MoveTowards(true);
}

void UMazeDoorMoverComponent::Close()
{
	MoveTowards(false);
}

void UMazeDoorMoverComponent::Toggle()
{
	EnsureStarted();
	const bool bHeadingOpen = bMoving ? bOpening : IsOpen();
	MoveTowards(!bHeadingOpen);
}

void UMazeDoorMoverComponent::SetOpenAmount(float Amount)
{
	EnsureStarted();
	if (!bMoving && IsClosed())
	{
		CaptureClosed();
	}
	bMoving = false;
	OpenAmount = FMath::Clamp(Amount, 0.f, 1.f);
	Apply(OpenAmount);
}

void UMazeDoorMoverComponent::EnsureStarted()
{
	if (bStarted)
	{
		return;
	}
	bStarted = true;
	CaptureClosed();

	bool bOpenAtStart = bStartOpen;
	if (const AMazeLock* Lock = bFollowLock ? Cast<AMazeLock>(GetOwner()) : nullptr)
	{
		bOpenAtStart = !Lock->IsLocked();
	}
	if (bOpenAtStart)
	{
		OpenAmount = 1.f;
		Apply(OpenAmount);
	}
}

void UMazeDoorMoverComponent::MoveTowards(bool bOpen, float NewTurnSign)
{
	EnsureStarted();
	if (!bMoving && IsClosed() && bOpen)
	{
		TurnSign = NewTurnSign;   // A door only chooses its way as it sets off from shut.
	}
	if (!bMoving)
	{
		if (bOpen ? IsOpen() : IsClosed())
		{
			return;
		}
		if (IsClosed())
		{
			// Measured each time it sets off from closed, in case the door has been resized since.
			CaptureClosed();
		}
	}
	else if (bOpening == bOpen)
	{
		return;   // Already on its way there.
	}
	bOpening = bOpen;
	bMoving = true;
	(bOpen ? OnStartedOpening : OnStartedClosing).Broadcast(this);

	if (Duration <= 0.f)
	{
		OpenAmount = bOpen ? 1.f : 0.f;
		Apply(OpenAmount);
		bMoving = false;
		(bOpen ? OnOpened : OnClosed).Broadcast(this);
		return;
	}
	SetComponentTickEnabled(true);
}

void UMazeDoorMoverComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	EnsureStarted();
	if (!bMoving)
	{
		SetComponentTickEnabled(false);
		return;
	}

	const float Step = Duration > 0.f ? DeltaTime / Duration : 1.f;
	OpenAmount = FMath::Clamp(OpenAmount + (bOpening ? Step : -Step), 0.f, 1.f);
	Apply(OpenAmount);

	if (bOpening ? IsOpen() : IsClosed())
	{
		bMoving = false;
		SetComponentTickEnabled(false);
		(bOpening ? OnOpened : OnClosed).Broadcast(this);
	}
}

void UMazeDoorMoverComponent::CaptureClosed()
{
	USceneComponent* Door = GetAttachParent();
	if (!Door)
	{
		bHasClosed = false;
		return;
	}
	Closed = Door->GetRelativeTransform();

	// The door's box, in the space it moves in: that of whatever the door itself is attached to.
	const FTransform SpaceToWorld = Door->GetAttachParent() ? Door->GetAttachParent()->GetComponentTransform() : FTransform::Identity;
	ClosedSpaceToWorld = SpaceToWorld;
	ClosedBox = FBox(ForceInit);
	for (const USceneComponent* Part : DoorParts(Door))
	{
		if (const UMeshComponent* Mesh = Cast<UMeshComponent>(Part))
		{
			ClosedBox += Mesh->CalcBounds(Mesh->GetComponentTransform().GetRelativeTransform(SpaceToWorld)).GetBox();
		}
	}
	if (!ClosedBox.IsValid)
	{
		ClosedBox = FBox(Closed.GetLocation(), Closed.GetLocation());
	}
	bHasClosed = true;
	Pivot = FindSide(Mode == EMazeDoorMode::Scale ? ShrinkTowards : Hinge);
}

FVector UMazeDoorMoverComponent::FindSide(EMazeDoorSide Side) const
{
	FVector Point = ClosedBox.GetCenter();
	switch (Side)
	{
	case EMazeDoorSide::Left:   Point.Y = ClosedBox.Min.Y; break;
	case EMazeDoorSide::Right:  Point.Y = ClosedBox.Max.Y; break;
	case EMazeDoorSide::Top:    Point.Z = ClosedBox.Max.Z; break;
	case EMazeDoorSide::Bottom: Point.Z = ClosedBox.Min.Z; break;
	case EMazeDoorSide::ThisComponent: Point = Closed.TransformPosition(GetRelativeLocation()); break;
	default: break;
	}
	return Point;
}

void UMazeDoorMoverComponent::Apply(float Amount)
{
	USceneComponent* Door = GetAttachParent();
	if (!Door || !bHasClosed)
	{
		return;
	}
	const float Eased = bSmooth ? FMath::InterpEaseInOut(0.f, 1.f, Amount, 2.f) : Amount;

	FVector Location = Closed.GetLocation();
	FQuat Rotation = Closed.GetRotation();
	FVector Scale = Closed.GetScale3D();

	switch (Mode)
	{
	case EMazeDoorMode::Rotate:
	{
		const FVector Line = Axis == EMazeDoorAxis::X ? FVector::ForwardVector : Axis == EMazeDoorAxis::Y ? FVector::RightVector : FVector::UpVector;
		const FQuat Turn(Line, FMath::DegreesToRadians(Angle * TurnSign * Eased));
		Rotation = Turn * Rotation;
		Location = Pivot + Turn.RotateVector(Location - Pivot);
		break;
	}
	case EMazeDoorMode::Slide:
	{
		FVector Way = FVector::UpVector;
		switch (Direction)
		{
		case EMazeDoorDirection::Down:    Way = -FVector::UpVector; break;
		case EMazeDoorDirection::Left:    Way = -FVector::RightVector; break;
		case EMazeDoorDirection::Right:   Way = FVector::RightVector; break;
		case EMazeDoorDirection::Forward: Way = FVector::ForwardVector; break;
		case EMazeDoorDirection::Back:    Way = -FVector::ForwardVector; break;
		default: break;
		}
		const float Far = Distance > 0.f ? Distance : FMath::Abs(FVector::DotProduct(ClosedBox.GetSize(), Way));
		Location += Way * Far * Eased;
		break;
	}
	case EMazeDoorMode::Scale:
	{
		const float Shrunk = FMath::Lerp(1.f, ShrunkScale, Eased);
		const FVector Factor(bShrinkX ? Shrunk : 1.f, bShrinkY ? Shrunk : 1.f, bShrinkZ ? Shrunk : 1.f);
		Location = Pivot + (Location - Pivot) * Factor;
		// The door may have been turned in the Blueprint, so the shrink is worked out along its own axes.
		Scale *= Closed.GetRotation().UnrotateVector(Factor).GetAbs();
		break;
	}
	}
	Door->SetRelativeTransform(FTransform(Rotation, Location, Scale));

	// Fully open, a door can be made passable; one that has shrunk away always is, and is hidden too.
	const bool bShrunkAway = Mode == EMazeDoorMode::Scale && Amount >= 1.f;
	const bool bWantPassable = Amount >= 1.f && (bNoCollisionWhenOpen || bShrunkAway);
	if (bWantPassable != bPassable)
	{
		bPassable = bWantPassable;
		if (bPassable)
		{
			for (USceneComponent* Part : DoorParts(Door))
			{
				UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Part);
				if (Primitive && Primitive->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
				{
					SavedCollision.Add(Primitive, Primitive->GetCollisionEnabled());
					Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
			}
		}
		else
		{
			for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, TEnumAsByte<ECollisionEnabled::Type>>& Saved : SavedCollision)
			{
				if (UPrimitiveComponent* Primitive = Saved.Key.Get())
				{
					Primitive->SetCollisionEnabled(Saved.Value);
				}
			}
			SavedCollision.Reset();
		}
	}
	if (bShrunkAway != bHidden)
	{
		bHidden = bShrunkAway;
		if (bHidden)
		{
			// Only what can be seen now is hidden, so only that comes back: a part hidden on purpose stays hidden.
			for (USceneComponent* Part : DoorParts(Door))
			{
				if (Part->IsVisible())
				{
					HiddenParts.Add(Part);
					Part->SetVisibility(false);
				}
			}
		}
		else
		{
			for (const TWeakObjectPtr<USceneComponent>& Part : HiddenParts)
			{
				if (Part.IsValid())
				{
					Part->SetVisibility(true);
				}
			}
			HiddenParts.Reset();
		}
	}
}
