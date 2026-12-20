/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

#include "HunterLibrary.h"
#include "HunterSensing.h"
#include "HunterGrid.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

UHunterGrid* UHunterLibrary::GetHunterGrid(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	return World ? World->GetSubsystem<UHunterGrid>() : nullptr;
}

void UHunterLibrary::RebuildHunterGrid(const UObject* WorldContextObject)
{
	if (UHunterGrid* Grid = GetHunterGrid(WorldContextObject))
	{
		Grid->Rebuild();
	}
}

void UHunterLibrary::ShowHunterGrid(const UObject* WorldContextObject, FVector WorldLocation, float Radius, float Seconds)
{
	if (UHunterGrid* Grid = GetHunterGrid(WorldContextObject))
	{
		Grid->ShowGrid(WorldLocation, Radius, Seconds);
	}
}

FHunterPath UHunterLibrary::FindHunterPath(const UObject* WorldContextObject, FVector From, FVector To, const FHunterRouteSettings& RouteSettings, UObject* Hunter, bool bRecordSearch)
{
	FHunterPath Path;
	if (UHunterGrid* Grid = GetHunterGrid(WorldContextObject))
	{
		Grid->FindPath(From, To, RouteSettings, Path, Hunter, bRecordSearch);
	}
	return Path;
}

void UHunterLibrary::ShowHunterPath(const UObject* WorldContextObject, const FHunterPath& Path, FLinearColor Color, float Seconds, bool bShowSearch)
{
	if (UHunterGrid* Grid = GetHunterGrid(WorldContextObject))
	{
		Grid->ShowPath(Path, Color, Seconds, bShowSearch);
	}
}

void UHunterLibrary::ReportNoise(const UObject* WorldContextObject, FVector Location, float Loudness, const FString& Description, AActor* Maker)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	UHunterSensing* Sensing = World ? World->GetSubsystem<UHunterSensing>() : nullptr;
	if (!Sensing)
	{
		return;
	}
	FHunterNoise Noise;
	Noise.Location = Location;
	Noise.Loudness = Loudness;
	Noise.Description = Description;
	Noise.Maker = Maker;
	Noise.Time = World->GetTimeSeconds();
	Sensing->ReportNoise(Noise);
}

bool UHunterLibrary::AskHunterCanPass(AActor* Thing, AActor* Hunter, bool& bHasAnswer)
{
	bHasAnswer = false;
	UFunction* Function = Thing ? Thing->FindFunction(TEXT("HunterCanPass")) : nullptr;
	if (!Function)
	{
		return false;
	}
	// Fill in the function's inputs by kind, whatever they are called: the hunter for any actor input.
	TArray<uint8, TInlineAllocator<64>> Parameters;
	Parameters.SetNumZeroed(Function->ParmsSize);
	Function->InitializeStruct(Parameters.GetData());
	bool bAnswer = false;
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		if (FObjectPropertyBase* Object = CastField<FObjectPropertyBase>(*It); Object && !It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm)
			&& Hunter && Hunter->IsA(Object->PropertyClass))
		{
			Object->SetObjectPropertyValue_InContainer(Parameters.GetData(), Hunter);
		}
	}
	Thing->ProcessEvent(Function, Parameters.GetData());
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		if (FBoolProperty* Bool = CastField<FBoolProperty>(*It); Bool && It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm))
		{
			bAnswer = Bool->GetPropertyValue_InContainer(Parameters.GetData());
			bHasAnswer = true;
			break;
		}
	}
	Function->DestroyStruct(Parameters.GetData());
	return bAnswer;
}
