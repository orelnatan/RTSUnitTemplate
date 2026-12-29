// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GAS/GameplayAbilityBase.h"
#include "RailStationAbility.generated.h"

class AUnitBase;
class ABuildingBase;
class ARailTrack;

UENUM(BlueprintType)
enum class ERailStationAction : uint8
{
	/** Lays the rail ring (first use, the locomotive comes with it) or lays it again one radius larger. */
	LayOrUpgradeTrack,
	/** Buys the next wagon (wagon classes in turn); rebuys the locomotive when it was destroyed. */
	AddCar,
};

/**
 * Abilities of a rail station (any building). One class, two actions - a Blueprint child per
 * button sets Action, the costs (ConstructionCost) and the classes.
 *
 * Works like producing a unit: pays ConstructionCost when it starts, the station casts for
 * ActionCastTime (its cast bar, queued like production), and the action happens when the cast
 * completes. A cancelled cast - or one whose action could not be done (no rail path, train full) -
 * is refunded.
 *
 * The first ring is free: the LayOrUpgradeTrack ability lays it as soon as the station has it
 * (bLayFirstRingForFree); buying it then lays the next, larger ring.
 */
UCLASS(Blueprintable)
class RTSUNITTEMPLATE_API URailStationAbility : public UGameplayAbilityBase
{
	GENERATED_BODY()

public:
	URailStationAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	ERailStationAction Action = ERailStationAction::LayOrUpgradeTrack;

	/** The rail actor (Blueprint child of ARailTrack with the look and the train settings). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	TSubclassOf<ARailTrack> TrackClass;

	/** Ring radius per track level; the number of entries is the number of levels. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	TArray<float> TrackRadii = { 1500.f, 2500.f, 3500.f };

	/** Points on the ring that are joined by the shortest rail path. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail", meta = (ClampMin = "6", ClampMax = "64"))
	int32 RingWaypoints = 16;

	/** Distance of the rail from the station's edge (its capsule radius is added). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail", meta = (ClampMin = "0"))
	float StationClearance = 350.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	TSubclassOf<AUnitBase> LocomotiveClass;

	/** Wagons are bought in this order, then the order repeats (e.g. flamethrower, cannon). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	TArray<TSubclassOf<AUnitBase>> WagonClasses;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail", meta = (ClampMin = "0"))
	int32 MaxWagons = 6;

	/** Seconds the station casts before the action happens (0 = at once). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail", meta = (ClampMin = "0"))
	float ActionCastTime = 10.f;

	/** Colour of the station's cast bar while it casts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	FLinearColor CastTimerColor = FLinearColor(0.1f, 0.85f, 1.f, 1.f);

	/** LayOrUpgradeTrack only: the first ring is laid for free as soon as the station stands. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	bool bLayFirstRingForFree = true;

	virtual void OnGiveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;

	virtual void HandleCastComplete(const FHitResult& InHitResult = FHitResult()) override;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** Server: lays the next track level at Station. False when no rail path was found or all levels are laid. */
	bool LayOrUpgradeTrack(ABuildingBase* Station) const;

	/** Server: adds the next car to Station's train. False when there is no rail or the train is full. */
	bool AddCar(ABuildingBase* Station) const;

private:
	bool CanDoAction(const ABuildingBase* Station) const;
	bool DoAction(ABuildingBase* Station) const;
	AUnitBase* SpawnCar(ARailTrack* Track, TSubclassOf<AUnitBase> CarClass, int32 TeamId) const;
	bool HasCost() const;
};
