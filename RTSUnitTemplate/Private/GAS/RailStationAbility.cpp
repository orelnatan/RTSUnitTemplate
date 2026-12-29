// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

#include "GAS/RailStationAbility.h"
#include "Actors/RailTrack.h"
#include "System/RailStationComponent.h"
#include "Characters/Unit/BuildingBase.h"
#include "Characters/Unit/UnitBase.h"
#include "GameModes/ResourceGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Core/RTSLog.h"
#include "Engine/World.h"

URailStationAbility::URailStationAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	// A cancelled cast, or one whose action could not be done, gives the price back (UGameplayAbilityBase::EndAbility).
	bRefundOnCancel = true;
}

void URailStationAbility::OnGiveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	Super::OnGiveAbility(ActorInfo, Spec);
	if (Action != ERailStationAction::LayOrUpgradeTrack || !bLayFirstRingForFree || !ActorInfo)
	{
		return;
	}
	ABuildingBase* Station = Cast<ABuildingBase>(ActorInfo->OwnerActor.Get());
	if (Station && Station->HasAuthority())
	{
		if (URailStationComponent* Rail = URailStationComponent::FindOrAdd(Station))
		{
			Rail->ScheduleInitialTrack(GetClass());
		}
	}
}

bool URailStationAbility::HasCost() const
{
	return ConstructionCost.PrimaryCost || ConstructionCost.SecondaryCost || ConstructionCost.TertiaryCost
		|| ConstructionCost.RareCost || ConstructionCost.EpicCost || ConstructionCost.LegendaryCost;
}

bool URailStationAbility::CanDoAction(const ABuildingBase* Station) const
{
	if (!Station || Station->GetUnitState() == UnitData::Dead)
	{
		return false;
	}
	const URailStationComponent* Rail = Station->FindComponentByClass<URailStationComponent>();
	switch (Action)
	{
	case ERailStationAction::LayOrUpgradeTrack:
		return TrackClass && (!Rail || Rail->TrackLevel < TrackRadii.Num());
	case ERailStationAction::AddCar:
		if (!Rail || !Rail->Track)
		{
			return false;
		}
		if (!Rail->Track->HasLocomotive())
		{
			return LocomotiveClass != nullptr;
		}
		return WagonClasses.Num() > 0 && Rail->Track->GetNumWagons() < MaxWagons;
	}
	return false;
}

bool URailStationAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const ABuildingBase* Station = ActorInfo ? Cast<ABuildingBase>(ActorInfo->OwnerActor.Get()) : nullptr;
	if (!CanDoAction(Station))
	{
		return false;
	}
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

void URailStationAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	ABuildingBase* Station = ActorInfo ? Cast<ABuildingBase>(ActorInfo->OwnerActor.Get()) : nullptr;

	// With a cast the base class enters and leaves the Casting state and the casting processor reports the end
	// through HandleCastComplete (as USupplyBoostAbility). Read at activation, so it is set before Super.
	bUseCastingFallbackProcessor = ActionCastTime > 0.f;
	AResourceGameMode* GameMode = Station ? Cast<AResourceGameMode>(Station->GetWorld()->GetAuthGameMode()) : nullptr;

	if (bUseCastingFallbackProcessor && Station && Station->HasAuthority())
	{
		// Pay first, like the production abilities. Not affordable: nothing happens (no Casting state either).
		if (HasCost() && (!GameMode || !GameMode->ModifyResourceCCost(ConstructionCost, Station->TeamId)))
		{
			EndAbility(Handle, ActorInfo, ActivationInfo, true, /*bWasCancelled=*/false);
			return;
		}
		Station->SetTimerWidgetCastingColor(CastTimerColor);
		Station->UnitControlTimer = 0.f;
		Station->CastTime = ActionCastTime;
		Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
		return;
	}

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!Station || !Station->HasAuthority())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, /*bWasCancelled=*/false);
		return;
	}
	if (HasCost() && (!GameMode || !GameMode->ModifyResourceCCost(ConstructionCost, Station->TeamId)))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, /*bWasCancelled=*/false);
		return;
	}
	// Not done = cancelled = refunded.
	const bool bDone = DoAction(Station);
	EndAbility(Handle, ActorInfo, ActivationInfo, true, /*bWasCancelled=*/!bDone);
}

void URailStationAbility::HandleCastComplete(const FHitResult& InHitResult)
{
	Super::HandleCastComplete(InHitResult);

	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	ABuildingBase* Station = ActorInfo ? Cast<ABuildingBase>(ActorInfo->OwnerActor.Get()) : nullptr;
	if (!IsActive() || !Station || !Station->HasAuthority())
	{
		return;
	}
	// The cast is over: the action now. Not done (no rail path, train full meanwhile) = cancelled = refunded.
	const bool bDone = CanDoAction(Station) && DoAction(Station);
	EndAbility(GetCurrentAbilitySpecHandle(), ActorInfo, GetCurrentActivationInfo(), true, /*bWasCancelled=*/!bDone);
}

bool URailStationAbility::DoAction(ABuildingBase* Station) const
{
	return (Action == ERailStationAction::LayOrUpgradeTrack) ? LayOrUpgradeTrack(Station) : AddCar(Station);
}

bool URailStationAbility::LayOrUpgradeTrack(ABuildingBase* Station) const
{
	URailStationComponent* Rail = URailStationComponent::FindOrAdd(Station);
	UWorld* World = Station ? Station->GetWorld() : nullptr;
	if (!Rail || !World || !TrackClass || Rail->TrackLevel >= TrackRadii.Num())
	{
		return false;
	}

	const float Radius = TrackRadii[Rail->TrackLevel];
	const UCapsuleComponent* Capsule = Station->GetCapsuleComponent();
	const float Clearance = (Capsule ? Capsule->GetScaledCapsuleRadius() : 300.f) + StationClearance;

	FRailStationRing Layout;
	if (!URailStationComponent::ComputeStationRing(World, Station->GetActorLocation(), Station->GetActorForwardVector(),
		Clearance, Radius, RingWaypoints, Layout))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Rail] %s: no rail path for radius %.0f"), *Station->GetName(), Radius);
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARailTrack* NewTrack = World->SpawnActor<ARailTrack>(TrackClass, FTransform(Layout.Ring[0]), Params);
	if (!NewTrack)
	{
		return false;
	}
	NewTrack->InitializeTrack(Station, Station->TeamId, Layout.Ring, Layout.Branch, Layout.StopPoint);

	// A larger ring replaces the old one; the train changes over where it is.
	if (ARailTrack* OldTrack = Rail->Track)
	{
		NewTrack->TakeOverTrain(OldTrack);
		OldTrack->Retire();
	}
	Rail->Track = NewTrack;
	Rail->TrackLevel++;

	UE_LOG(LogTemp, Log, TEXT("[Rail] %s: track level %d, radius %.0f, ring %.0f (%d points), branch %d points, route 1 %.0f"),
		*Station->GetName(), Rail->TrackLevel, Radius, NewTrack->GetRingLength(), Layout.Ring.Num(), Layout.Branch.Num(),
		NewTrack->GetRouteLength(1));

	// The locomotive comes with the first rail.
	if (!NewTrack->HasLocomotive() && LocomotiveClass)
	{
		SpawnCar(NewTrack, LocomotiveClass, Station->TeamId);
	}
	return true;
}

bool URailStationAbility::AddCar(ABuildingBase* Station) const
{
	URailStationComponent* Rail = Station ? Station->FindComponentByClass<URailStationComponent>() : nullptr;
	ARailTrack* Track = Rail ? Rail->Track.Get() : nullptr;
	if (!Track || Track->IsRetired())
	{
		return false;
	}
	if (!Track->HasLocomotive())
	{
		// The old train is gone (its wreck explodes with it); a new one starts at the station.
		Track->ExplodeFrom(0);
		Track->TrainDistance = 0.f;
		Track->TrainSpeed = 0.f;
		Track->LocalRoute = 0;
		Track->ReplicatedRoute = 0;
		return LocomotiveClass && SpawnCar(Track, LocomotiveClass, Station->TeamId) != nullptr;
	}
	if (WagonClasses.Num() == 0 || Track->GetNumWagons() >= MaxWagons)
	{
		return false;
	}
	const TSubclassOf<AUnitBase> WagonClass = WagonClasses[Track->GetNumWagons() % WagonClasses.Num()];
	return WagonClass && SpawnCar(Track, WagonClass, Station->TeamId) != nullptr;
}

AUnitBase* URailStationAbility::SpawnCar(ARailTrack* Track, TSubclassOf<AUnitBase> CarClass, int32 TeamId) const
{
	ARTSGameModeBase* GameMode = Cast<ARTSGameModeBase>(Track->GetWorld()->GetAuthGameMode());
	FVector Location;
	FRotator Rotation;
	if (!GameMode || !Track->GetNextCarSpawnTransform(CarClass, Location, Rotation))
	{
		return nullptr;
	}

	FUnitSpawnParameter SpawnParameter;
	SpawnParameter.UnitBaseClass = CarClass;
	SpawnParameter.UnitOffset = FVector(0.f, 0.f, Location.Z);   // the spawn height
	SpawnParameter.UnitMinRange = FVector::ZeroVector;
	SpawnParameter.UnitMaxRange = FVector::ZeroVector;
	SpawnParameter.State = UnitData::Idle;
	SpawnParameter.CanBeSelected = true;

	AUnitBase* Car = GameMode->SpawnSingleUnit(SpawnParameter, FVector(Location.X, Location.Y, 0.f), nullptr, TeamId, nullptr);
	if (!Car)
	{
		return nullptr;
	}
	Car->SetActorRotation(Rotation);
	Track->AddCar(Car);
	UE_LOG(LogTemp, Log, TEXT("[Rail] %s joins the train as car %d"), *Car->GetName(), Track->TrainCars.Num() - 1);
	return Car;
}
