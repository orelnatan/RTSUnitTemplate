// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Actors/LogisticsRoad.h"
#include "RailTrack.generated.h"

class AUnitBase;
class ABuildingBase;
class USoundBase;
class USoundAttenuation;
class UAudioComponent;

/**
 * A closed rail ring around a station (URailStationComponent) and the train that runs on it.
 *
 * The track is a logistics road without carriers: the lane is painted the same way (RVT strip),
 * replicated as GroundPoints, fog aware. GroundPoints is the closed ring around the station - the
 * first point is the junction (the switch) and the last point equals the first.
 *
 * The branch: from the junction a second rail runs through the middle, past the station, and joins
 * the ring again on the far side (BranchPoints, drawn by a second, visual-only track actor). The
 * train runs one of two routes - route 0 is the ring, route 1 the branch and then the ring from the
 * far junction back to the first one. Both routes start at the junction and end on the same stretch
 * of ring, so the cars behind the locomotive are in the same place on either route: the switch is
 * seamless. Every LapsPerStationVisit laps the train takes the branch and passes the station.
 *
 * The train is a row of ordinary units (locomotive first, then the wagons) - each with its own
 * health, weapons and selection. URailTrainProcessor keeps them on the rail: it runs the train
 * logic on the server (speed, stopping for friends, overrun damage, the station stop with its
 * repair, the chain explosion) and places every car on both server and clients from the
 * replicated TrainDistance and route.
 */
UCLASS(Blueprintable)
class RTSUNITTEMPLATE_API ARailTrack : public ALogisticsRoad
{
	GENERATED_BODY()

public:
	ARailTrack();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool UsesCarriers() const override { return false; }
	virtual void Retire() override;

	/**
	 * Server: lays the ring and its branch. RingPoints must be closed (last == first) and start at the junction;
	 * Branch (may be empty = no branch) runs from RingPoints[0] to a point on the ring; StopPoint is where the
	 * train halts at the station (on the branch, else at the junction).
	 */
	void InitializeTrack(ABuildingBase* InStation, int32 InTeamId, const TArray<FVector>& RingPoints,
		const TArray<FVector>& Branch, const FVector& StopPoint);

	// ------------------------------------------------------------------
	//  Geometry (pure helpers, also used by the tests)
	// ------------------------------------------------------------------

	/** Running length along Points: Out[i] = length from Points[0] to Points[i]. */
	static void BuildCumulativeLengths(const TArray<FVector>& Points, TArray<float>& OutCumulative);

	/** Location and forward direction at Distance along a closed loop (Distance wraps). */
	static bool SampleLoop(const TArray<FVector>& Points, const TArray<float>& Cumulative, float Distance,
		FVector& OutLocation, FVector& OutDirection);

	/** Distance along the loop of the point closest to Location (2D). */
	static float FindClosestLoopDistance(const TArray<FVector>& Points, const TArray<float>& Cumulative, const FVector& Location);

	/** Even spacing along a closed loop; the result is closed again (last == first). */
	static void ResampleLoop(const TArray<FVector>& Points, float Spacing, TArray<FVector>& OutPoints);

	/** Wraps Distance into [0, Length). */
	static float WrapDistance(float Distance, float Length);

	/** The point at Distance along an open polyline (clamped to its ends). */
	static FVector PointAlong(const TArray<FVector>& Points, const TArray<float>& Cumulative, float Distance);

	/** Length of the route the train runs now on this machine (0 = ring, 1 = branch + rest of the ring). */
	UFUNCTION(BlueprintPure, Category = "RTSUnitTemplate|Rail")
	float GetTrackLength() const { return GetRouteLength(LocalRoute); }

	UFUNCTION(BlueprintPure, Category = "RTSUnitTemplate|Rail")
	float GetRingLength() const { return Cumulative.Num() > 0 ? Cumulative.Last() : 0.f; }

	float GetRouteLength(uint8 Route) const;
	bool HasBranch() const { return BranchCumulative.Num() >= 2 && BranchCumulative.Last() > 1.f; }

	/** Location and direction at Distance along Route (Distance wraps). */
	bool SampleRoute(uint8 Route, float Distance, FVector& OutLocation, FVector& OutDirection) const;

	/** The same on the route the train runs now. */
	bool SampleTrack(float Distance, FVector& OutLocation, FVector& OutDirection) const;

	/** Distance along the ring (route 0) of the point closest to Location. */
	float FindClosestDistance(const FVector& Location) const;

	// ------------------------------------------------------------------
	//  Train settings
	// ------------------------------------------------------------------

	/** Top speed of the train (uu/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "10"))
	float CruiseSpeed = 650.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "10"))
	float Acceleration = 300.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "10"))
	float BrakeDeceleration = 1400.f;

	/** Distance along the rail between the centres of two neighbouring cars. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "50"))
	float CarSpacing = 650.f;

	/** Height of a car's actor location above the rail: its capsule half height plus this. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train")
	float CarHoverHeight = 0.f;

	/** Half the width of the rail corridor - a unit closer than this (plus its radius) is on the rail. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "10"))
	float TrackHalfWidth = 220.f;

	/** Damage an enemy ground unit takes when a car runs it over (EffectDamage, shows in the HUD). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Overrun", meta = (ClampMin = "0"))
	float OverrunDamage = 500.f;

	/** Reach of a car along the rail (half its length) for running units over. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Overrun", meta = (ClampMin = "10"))
	float CarHalfLength = 300.f;

	/** The same unit is hit again only after this many seconds. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Overrun", meta = (ClampMin = "0.1"))
	float OverrunCooldown = 2.f;

	/** Below this speed nobody is run over (the train is standing). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Overrun", meta = (ClampMin = "0"))
	float MinOverrunSpeed = 80.f;

	/** Extra room kept in front of a friendly unit on the rail. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "0"))
	float FriendlyStopMargin = 150.f;

	/**
	 * Friendly units on the rail are pushed aside slowly instead of stopping the train: it creeps on
	 * at PushSpeed and every friendly ground unit inside a car's corridor (or just in front of the
	 * locomotive) slides sideways off the rail. Off: the train stops and waits.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train")
	bool bPushFriendlyUnits = true;

	/** Train speed while a friendly unit is in its way. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "10", EditCondition = "bPushFriendlyUnits"))
	float PushSpeed = 140.f;

	/** How fast a friendly unit slides sideways off the rail (uu/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "10", EditCondition = "bPushFriendlyUnits"))
	float PushSideSpeed = 320.f;

	/** Room in front of the locomotive that is pushed clear as well. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Train", meta = (ClampMin = "0", EditCondition = "bPushFriendlyUnits"))
	float PushAheadDistance = 250.f;

	/** Stop at the station when a car is damaged (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Station", meta = (ClampMin = "0"))
	float StationStopDuration = 2.f;

	/** Health every car gets per repair tick after a station stop. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Station", meta = (ClampMin = "0"))
	float RepairPerTick = 150.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Station", meta = (ClampMin = "0.1"))
	float RepairInterval = 2.f;

	/** How long the repair runs after a station stop (seconds). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Station", meta = (ClampMin = "0"))
	float RepairDuration = 10.f;

	/** Every this many laps on the ring the switch sends the train through the middle, past the station. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Station", meta = (ClampMin = "1"))
	int32 LapsPerStationVisit = 3;

	// ------------------------------------------------------------------
	//  Sound (every machine with audio)
	// ------------------------------------------------------------------

	/** Looping hover hum on the locomotive; volume and pitch follow the train speed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound")
	TObjectPtr<USoundBase> HoverLoopSound;

	/** Played on the locomotive when the switch sends it onto the branch to the station. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound")
	TObjectPtr<USoundBase> SwitchSound;

	/** Played on the locomotive when it halts at the station. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound")
	TObjectPtr<USoundBase> StationArrivalSound;

	/** Optional attenuation for all train sounds (else the sound's own). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound", meta = (ClampMin = "0"))
	float HoverVolume = 0.6f;

	/** Hum volume share while the train stands (1 at cruise speed). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound", meta = (ClampMin = "0", ClampMax = "1"))
	float HoverIdleVolumeFactor = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound", meta = (ClampMin = "0.1"))
	float HoverPitchStanding = 0.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound", meta = (ClampMin = "0.1"))
	float HoverPitchCruise = 1.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail|Sound", meta = (ClampMin = "0"))
	float EventVolume = 0.8f;

	// ------------------------------------------------------------------
	//  Train state
	// ------------------------------------------------------------------

	/** The branch through the middle, from the junction (GroundPoints[0]) to the ring on the far side. */
	UPROPERTY(ReplicatedUsing = OnRep_Branch, VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	TArray<FVector> BranchPoints;

	/** Ring distance where the branch joins the ring again. */
	UPROPERTY(ReplicatedUsing = OnRep_Branch, VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	float BranchJoinDistance = 0.f;

	/** Distance along route 1 (along route 0 without a branch) of the station stop. */
	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	float StationStopDistance = 0.f;

	/** True for the actor that only paints the branch (no train of its own). */
	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	bool bBranchVisualOnly = false;

	/** Server: the route the train runs (0 = ring, 1 = branch); clients follow it. */
	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	uint8 ReplicatedRoute = 0;

	/** Laps on the ring since the last station visit (server). */
	UPROPERTY(VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	int32 LapsSinceStation = 0;

	/** The route the train runs on this machine. */
	uint8 LocalRoute = 0;

	/** The cars, locomotive first. Dead cars are removed by the server. */
	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	TArray<TObjectPtr<AUnitBase>> TrainCars;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "RTSUnitTemplate|Rail")
	TObjectPtr<ABuildingBase> Station;

	/** Server: the locomotive's distance along the loop; clients follow it. */
	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	float ReplicatedDistance = 0.f;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "RTSUnitTemplate|Rail")
	float ReplicatedSpeed = 0.f;

	/** The locomotive's distance along the loop on this machine. */
	float TrainDistance = 0.f;
	float TrainSpeed = 0.f;

	UFUNCTION(BlueprintPure, Category = "RTSUnitTemplate|Rail")
	int32 GetNumWagons() const { return FMath::Max(0, TrainCars.Num() - 1); }

	UFUNCTION(BlueprintPure, Category = "RTSUnitTemplate|Rail")
	bool HasLocomotive() const;

	/** Distance along the loop of car Index (0 = locomotive). */
	float GetCarDistance(int32 Index) const { return WrapDistance(TrainDistance - Index * CarSpacing, GetTrackLength()); }

	/** Height of a car's actor above the rail. */
	float GetCarHeight(const AUnitBase* Car) const;

	/** Server: appends a car at the end of the train. */
	void AddCar(AUnitBase* Car);

	/** Server: the place where the next car of CarClass is spawned (behind the last car). */
	bool GetNextCarSpawnTransform(TSubclassOf<AUnitBase> CarClass, FVector& OutLocation, FRotator& OutRotation) const;

	/** Cars whose Mass entity already got the rail tag and the movement switches (per machine). */
	TSet<TWeakObjectPtr<AUnitBase>> ConfiguredCars;

	/** True once the track is being taken up; the train is gone by then. */
	bool IsRetired() const { return bRetired; }

	/** Server: moves the train of Other (an older track) onto this one, at the closest point. */
	void TakeOverTrain(ARailTrack* Other);

	/** Server, once per frame from URailTrainProcessor. */
	void ServerTickTrain(float DeltaTime);

	/** Clients, once per frame from URailTrainProcessor. */
	void ClientTickTrain(float DeltaTime);

	/** Server: kills car Index and everything behind it (the whole train for Index 0). */
	void ExplodeFrom(int32 Index);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	/** Also rebuilds the length table - on the server after InitializeTrack, on clients when GroundPoints arrive. */
	virtual void RebuildVisuals() override;

	UFUNCTION()
	void OnRep_Branch();

	void RebuildCumulative();

	/** Moves the train by Delta along its route; a finished route starts the next (the switch). Server. */
	void AdvanceServer(float Delta, double Now);

	/** Hover hum on the locomotive, the switch and arrival sounds (not on a dedicated server). */
	void UpdateTrainSound(bool bSwitchedToBranch);
	void PlayTrainEvent(USoundBase* Sound) const;

	/** Running length along BranchPoints. */
	TArray<float> BranchCumulative;

	/** The visual-only track that paints the branch (server). */
	UPROPERTY(Transient)
	TObjectPtr<ARailTrack> BranchVisual;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HoverAudio;

	TWeakObjectPtr<AUnitBase> HoverAudioOwner;

	/** Station stop seen on this machine (for the arrival sound). */
	bool bWasStoppedAtStation = false;
	bool IsCarAlive(const AUnitBase* Car) const;
	void RemoveDeadCars();
	float ComputeTargetSpeed(double Now);
	void ApplyOverrunDamage(double Now);
	void PushFriendlyUnits(float DeltaTime);
	void ApplyRepair(double Now);

	/** Running length along GroundPoints. */
	TArray<float> Cumulative;

	double StationStopUntil = -1.0;
	double RepairUntil = -1.0;
	double NextRepairTime = -1.0;

	TMap<TWeakObjectPtr<AUnitBase>, double> LastOverrunTime;

	/** Client: the last replicated distance seen, to steer towards it. */
	float LastSeenReplicatedDistance = -1.f;
	double LastSeenReplicatedTime = -1.0;

	bool bRetired = false;
};
