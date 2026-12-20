/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HunterTypes.h"
#include "HunterTargetComponent.generated.h"

/**
 * Put this on the player, or anything else hunters should hunt. It tells hunters about its owner, so they do not
 * have to know what kind of thing it is:
 *
 *  - how easy it is to see (Visibility: lower it when crouching, in shadow or under a cloak);
 *  - the noise of its footsteps when it moves fast, and a thump when it lands;
 *  - any other noise you make it report with Make Noise.
 *
 * Players' characters are hunted without it (Hunter Senses has Sense Players on by default), but give them one
 * for footsteps and visibility.
 */
UCLASS(ClassGroup = (Hunter), meta = (BlueprintSpawnableComponent))
class HUNTER_API UHunterTargetComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHunterTargetComponent();

	/** Hunters treat the owner as something to hunt, as if it had the tag hunt_target. Turn off for just the noises. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Target")
	bool bHunted = true;

	/** How easy the owner is to see, from 0 (not at all) to 1 (normal). Hunters see less far and notice more slowly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Target", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Visibility = 1.f;

	/** Make the noise of footsteps while moving faster than Quiet Speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Target|Noise")
	bool bFootsteps = true;

	/** Moving slower than this is silent: sneaking. A walking character goes at up to 600. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Target|Noise", meta = (ClampMin = "0.0"))
	float QuietSpeed = 300.f;

	/** How loud footsteps are at full speed (600). Slower is quieter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Target|Noise", meta = (ClampMin = "0.0"))
	float FootstepLoudness = 1.f;

	/** Seconds between footstep noises. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Target|Noise", meta = (ClampMin = "0.05"))
	float FootstepInterval = 0.4f;

	/** How loud landing after a fall or jump is. 0 for silent. Only for characters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunter Target|Noise", meta = (ClampMin = "0.0"))
	float LandingLoudness = 1.5f;

	/** Report a noise where the owner is, for every hunter that can hear it to decide whether it did. */
	UFUNCTION(BlueprintCallable, Category = "Hunter Target")
	void MakeNoise(float Loudness = 1.f, const FString& Description = TEXT("Noise"));

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	FVector LastLocation = FVector::ZeroVector;
	bool bHaveLastLocation = false;
	float SinceFootstep = 0.f;
	bool bWasFalling = false;
};
