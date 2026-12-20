/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterProfile.h"
#include "HunterSensesComponent.h"

void UHunterProfile::ApplySenses(UHunterSensesComponent* Senses) const
{
	if (Senses && bSetSenses)
	{
		Senses->SightRange = SightRange;
		Senses->SightAngle = SightAngle;
		Senses->TimeToNotice = TimeToNotice;
		Senses->HearingRange = HearingRange;
	}
}

void UHunterProfile::MakeReadyMade(int32 Kind)
{
	Route = FHunterRouteSettings();
	Behaviour = FHunterBehaviour();
	bSetSenses = true;
	switch (FMath::Clamp(Kind, 0, 2))
	{
	case 0:   // Dim: wanders off the best route, gives up planning early, slow to react, forgets at once.
		Route.PlanningBudget = 150;
		Route.Greed = 2.f;
		Route.RouteVariety = 1.f;
		Behaviour.ReactionTime = 1.f;
		Behaviour.ThinkEvery = 1.5f;
		Behaviour.Memory = 0.f;
		Behaviour.SearchRadius = 300.f;
		Behaviour.SearchTime = 2.f;
		Behaviour.WalkSpeed = 200.f;
		Behaviour.ChaseSpeed = 380.f;
		SightRange = 1000.f;
		SightAngle = 90.f;
		TimeToNotice = 0.8f;
		HearingRange = 800.f;
		break;
	case 1:   // Average.
		Route.PlanningBudget = 1500;
		Route.RouteVariety = 0.4f;
		Behaviour.Memory = 5.f;
		Behaviour.SearchTime = 5.f;
		break;
	case 2:   // Cunning: plans the whole level, comes round the other side of its friends, remembers and searches long.
		Route.RouteVariety = 0.15f;
		Route.Flanking = 1.f;
		Behaviour.ReactionTime = 0.1f;
		Behaviour.ThinkEvery = 0.3f;
		Behaviour.Memory = 20.f;
		Behaviour.SearchRadius = 900.f;
		Behaviour.SearchTime = 15.f;
		Behaviour.WalkSpeed = 300.f;
		Behaviour.ChaseSpeed = 520.f;
		SightRange = 2000.f;
		SightAngle = 150.f;
		TimeToNotice = 0.25f;
		HearingRange = 2200.f;
		break;
	}
}
