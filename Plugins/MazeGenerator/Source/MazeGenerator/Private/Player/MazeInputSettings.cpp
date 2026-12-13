/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "Player/MazeInputSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(MazeInputSettings)

FVector2D FMazeLookSettings::ShapeStick(const FVector2D& Stick) const
{
	const double Length = FMath::Min(Stick.Size(), 1.0);
	const double DeadZone = FMath::Clamp(static_cast<double>(StickDeadZone), 0.0, 0.95);
	if (Length <= DeadZone || Length <= UE_SMALL_NUMBER)
	{
		return FVector2D::ZeroVector;
	}
	// Start from zero at the edge of the dead zone, so the view does not jump.
	const double Pushed = (Length - DeadZone) / (1.0 - DeadZone);
	const double Shaped = FMath::Pow(Pushed, FMath::Max(static_cast<double>(StickCurve), 1.0));
	return Stick * (Shaped / Stick.Size());
}
