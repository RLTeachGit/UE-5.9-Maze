/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LockAndKey/MazeLockTypes.h"
#include "MazeTestListener.generated.h"

class AMazeLock;
class AMazeKey;
class AMazePickup;
class AMazeLockSequence;
class UMazeKeyRingComponent;

/** Test helper: subscribes to Lock and Key events the way a Blueprint would, and writes down what it hears. */
UCLASS(HideDropdown)
class UMazeTestListener : public UObject
{
	GENERATED_BODY()

public:
	/** One short word per event, in the order they arrived. */
	TArray<FString> Heard;

	FString TakeHeard()
	{
		const FString Result = FString::Join(Heard, TEXT(" "));
		Heard.Reset();
		return Result;
	}

	UFUNCTION() void Unlocked(AMazeLock* Lock, FName KeyId, AActor* ByWhom) { Heard.Add(FString::Printf(TEXT("unlocked:%s"), *KeyId.ToString())); }
	UFUNCTION() void Locked(AMazeLock* Lock) { Heard.Add(TEXT("locked")); }
	UFUNCTION() void Failed(AMazeLock* Lock, EMazeUnlockResult Reason, FName KeyId, AActor* ByWhom) { Heard.Add(FString::Printf(TEXT("failed:%d"), (int32)Reason)); }
	UFUNCTION() void Step(AMazeLockSequence* Sequence, int32 StepIndex, AMazeLock* Lock, AActor* ByWhom) { Heard.Add(FString::Printf(TEXT("step:%d"), StepIndex)); }
	UFUNCTION() void WrongOrder(AMazeLockSequence* Sequence, AMazeLock* Lock, AActor* ByWhom) { Heard.Add(TEXT("wrongorder")); }
	UFUNCTION() void SequenceReset(AMazeLockSequence* Sequence) { Heard.Add(TEXT("reset")); }
	UFUNCTION() void KeyUsed(AMazeKey* Key, AMazeLock* Lock, AActor* ByWhom) { Heard.Add(TEXT("keyused")); }
	UFUNCTION() void KeyRejected(AMazeKey* Key, AMazeLock* Lock, EMazeUnlockResult Reason, AActor* ByWhom) { Heard.Add(FString::Printf(TEXT("keyrejected:%d"), (int32)Reason)); }
	UFUNCTION() void PickedUp(AMazePickup* Pickup, AActor* ByWhom) { Heard.Add(TEXT("pickedup")); }
	UFUNCTION() void KeysChanged(UMazeKeyRingComponent* KeyRing) { Heard.Add(TEXT("keys")); }
};
