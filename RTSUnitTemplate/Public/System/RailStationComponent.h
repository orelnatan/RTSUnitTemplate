// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RailStationComponent.generated.h"

class ARailTrack;
class ABuildingBase;
class URailStationAbility;

/** Rail layout of a station (URailStationComponent::ComputeStationRing). */
struct FRailStationRing
{
	/** Closed ring around the station, starting at the junction (last == first). */
	TArray<FVector> Ring;
	/** From Ring[0] through the middle, past the station, to the ring on the far side. Empty = no branch. */
	TArray<FVector> Branch;
	/** Where the train halts beside the station. */
	FVector StopPoint = FVector::ZeroVector;
};

/**
 * Rail state of a station building: the track level reached and the current track (with its
 * train). URailStationAbility adds it to the station when the station gets the ability, so a
 * station Blueprint does not need it in its component list (it may have it though). The first
 * ring is laid for free as soon as the station stands (ScheduleInitialTrack).
 */
UCLASS(ClassGroup = (RTSUnitTemplate), meta = (BlueprintSpawnableComponent))
class RTSUNITTEMPLATE_API URailStationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URailStationComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: the component of Station, created when missing. */
	static URailStationComponent* FindOrAdd(ABuildingBase* Station);

	/**
	 * Server: lays the first ring with LayAbility's settings, free of charge, once the navmesh around the new
	 * station is ready - tried every InitialTrackRetrySeconds, at most InitialTrackTries times.
	 */
	void ScheduleInitialTrack(TSubclassOf<URailStationAbility> LayAbility);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail", meta = (ClampMin = "0.1"))
	float InitialTrackRetrySeconds = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail", meta = (ClampMin = "1"))
	int32 InitialTrackTries = 20;

	/** Track levels laid so far (0 = no rail yet). */
	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	int32 TrackLevel = 0;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	TObjectPtr<ARailTrack> Track;

	/**
	 * Server: a ring of Radius with the station in the middle, and the branch through the middle.
	 *
	 * NumWaypoints points on the circle are projected onto the navmesh and joined by the shortest rail
	 * path (UNavFilter_RailTrack: no buildings, no gaps between buildings, no cliffs; EnergyWalls
	 * allowed), then the corners are rounded where the navmesh allows it. The branch leaves the ring
	 * at the junction along it, passes the station at Clearance from its centre and joins the ring
	 * on the far side along it (a smooth curve, checked against the same filter). Several junction
	 * directions are tried, the preferred one first; a short ring with a branch wins.
	 */
	static bool ComputeStationRing(UWorld* World, const FVector& StationLocation, const FVector& PreferredForward,
		float Clearance, float Radius, int32 NumWaypoints, FRailStationRing& Out);

	/** Server: corner cutting (Chaikin) on a closed loop, each cut kept only where the rail filter allows it. */
	static void SmoothLoopOnNav(UWorld* World, TArray<FVector>& InOutLoop, int32 Iterations);

	/** Server: puts every point on the ground (navmesh height, refined by a trace). */
	static void DropLoopToGround(UWorld* World, TArray<FVector>& InOutLoop);

private:
	void TryLayInitialTrack();

	FTimerHandle InitialTrackTimer;
	int32 InitialTrackAttempts = 0;

	UPROPERTY(Transient)
	TSubclassOf<URailStationAbility> InitialLayAbility;

	/** The ring of Radius around Center whose first point lies in StartDirection. */
	static bool ComputeRing(UWorld* World, const FVector& Center, const FVector& StartDirection,
		float Radius, int32 NumWaypoints, TArray<FVector>& OutRing);

	/** The branch of a ring around Center (empty when it cannot be laid). */
	static bool ComputeBranch(UWorld* World, const FVector& Center, float Clearance, const TArray<FVector>& Ring,
		TArray<FVector>& OutBranch, FVector& OutStopPoint);
};
