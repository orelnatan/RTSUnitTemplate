// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

#include "Actors/RailTrack.h"
#include "Characters/Unit/UnitBase.h"
#include "Characters/Unit/BuildingBase.h"
#include "GameModes/RTSGameModeBase.h"
#include "GAS/AttributeSetBase.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "System/PlayerTeamSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Algo/BinarySearch.h"
#include "Mass/MassActorBindingComponent.h"
#include "Mass/UnitAIFragments.h"
#include "MassCommonFragments.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "NavigationSystem.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace RailTrackInternal
{
	bool AreFriends(const UWorld* World, int32 TeamA, int32 TeamB)
	{
		if (TeamA == TeamB)
		{
			return true;
		}
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UPlayerTeamSubsystem* Teams = GameInstance ? GameInstance->GetSubsystem<UPlayerTeamSubsystem>() : nullptr;
		return Teams && Teams->IsAllied(TeamA, TeamB);
	}

	float GetUnitRadius(const AUnitBase* Unit)
	{
		const UCapsuleComponent* Capsule = Unit ? Unit->GetCapsuleComponent() : nullptr;
		return Capsule ? Capsule->GetScaledCapsuleRadius() : 50.f;
	}

	/** Positive EffectDamage heals (green indicator), the same path a heal GameplayEffect takes. */
	void HealUnit(AUnitBase* Unit, float Amount)
	{
		if (!Unit || !Unit->AbilitySystemComponent || !Unit->Attributes || !Unit->HasAuthority())
		{
			return;
		}
		const float Missing = Unit->Attributes->GetMaxHealth() - Unit->Attributes->GetHealth();
		const float Heal = FMath::Min(Amount, Missing);
		if (Heal <= 1.f)
		{
			return;
		}
		UGameplayEffect* Effect = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None, RF_Transient);
		Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
		FGameplayModifierInfo Modifier;
		Modifier.Attribute = UAttributeSetBase::GetEffectDamageAttribute();
		Modifier.ModifierOp = EGameplayModOp::Additive;
		Modifier.ModifierMagnitude = FScalableFloat(Heal);
		Effect->Modifiers.Add(Modifier);
		Unit->AbilitySystemComponent->ApplyGameplayEffectToSelf(Effect, 1.f, Unit->AbilitySystemComponent->MakeEffectContext());
	}

	/** Shortest signed difference A - B on a loop of Length. */
	float LoopDelta(float A, float B, float Length)
	{
		float Delta = A - B;
		if (Length > 0.f)
		{
			Delta = FMath::Fmod(Delta, Length);
			if (Delta > Length * 0.5f) Delta -= Length;
			if (Delta < -Length * 0.5f) Delta += Length;
		}
		return Delta;
	}
}

ARailTrack::ARailTrack()
{
	// The train state changes every frame; the clients extrapolate in between.
	SetNetUpdateFrequency(10.f);
	bShowAirLane = false;
}

void ARailTrack::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ARailTrack, TrainCars);
	DOREPLIFETIME(ARailTrack, Station);
	DOREPLIFETIME(ARailTrack, ReplicatedDistance);
	DOREPLIFETIME(ARailTrack, ReplicatedSpeed);
	DOREPLIFETIME(ARailTrack, BranchPoints);
	DOREPLIFETIME(ARailTrack, BranchJoinDistance);
	DOREPLIFETIME(ARailTrack, StationStopDistance);
	DOREPLIFETIME(ARailTrack, bBranchVisualOnly);
	DOREPLIFETIME(ARailTrack, ReplicatedRoute);
}

void ARailTrack::BeginPlay()
{
	Super::BeginPlay();
	RebuildCumulative();
}

void ARailTrack::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HoverAudio)
	{
		HoverAudio->Stop();
		HoverAudio = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ARailTrack::RebuildVisuals()
{
	RebuildCumulative();
	Super::RebuildVisuals();
}

void ARailTrack::OnRep_Branch()
{
	RebuildCumulative();
}

void ARailTrack::RebuildCumulative()
{
	BuildCumulativeLengths(GroundPoints, Cumulative);
	BuildCumulativeLengths(BranchPoints, BranchCumulative);
}

void ARailTrack::InitializeTrack(ABuildingBase* InStation, int32 InTeamId, const TArray<FVector>& RingPoints,
	const TArray<FVector>& Branch, const FVector& StopPoint)
{
	Station = InStation;
	// No source/sink: the lane is not extended under a building at its ends - a ring has none.
	InitializeRoad(nullptr, nullptr, InTeamId, RingPoints, /*bInHasGroundLane=*/true, /*InAirHeight=*/0.f);

	BranchPoints = Branch.Num() >= 2 ? Branch : TArray<FVector>();
	RebuildCumulative();
	if (HasBranch())
	{
		BranchJoinDistance = FindClosestDistance(BranchPoints.Last());
		StationStopDistance = FindClosestLoopDistance(BranchPoints, BranchCumulative, StopPoint);

		// The branch is painted by a second track actor of the same class (an open road).
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		BranchVisual = GetWorld()->SpawnActor<ARailTrack>(GetClass(), FTransform(BranchPoints[0]), Params);
		if (BranchVisual)
		{
			BranchVisual->bBranchVisualOnly = true;
			BranchVisual->Station = InStation;
			BranchVisual->InitializeRoad(nullptr, nullptr, InTeamId, BranchPoints, /*bInHasGroundLane=*/true, /*InAirHeight=*/0.f);
		}
	}
	else
	{
		BranchJoinDistance = 0.f;
		StationStopDistance = FindClosestDistance(StopPoint);
	}
}

void ARailTrack::Retire()
{
	bRetired = true;
	if (BranchVisual && !BranchVisual->IsRetired())
	{
		BranchVisual->Retire();
	}
	Super::Retire();
}

// ----------------------------------------------------------------------
//  Geometry
// ----------------------------------------------------------------------

void ARailTrack::BuildCumulativeLengths(const TArray<FVector>& Points, TArray<float>& OutCumulative)
{
	OutCumulative.Reset(Points.Num());
	float Length = 0.f;
	for (int32 i = 0; i < Points.Num(); ++i)
	{
		if (i > 0)
		{
			Length += FVector::Dist(Points[i - 1], Points[i]);
		}
		OutCumulative.Add(Length);
	}
}

float ARailTrack::WrapDistance(float Distance, float Length)
{
	if (Length <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	float Wrapped = FMath::Fmod(Distance, Length);
	if (Wrapped < 0.f)
	{
		Wrapped += Length;
	}
	return Wrapped;
}

bool ARailTrack::SampleLoop(const TArray<FVector>& Points, const TArray<float>& Cumulative, float Distance,
	FVector& OutLocation, FVector& OutDirection)
{
	if (Points.Num() < 2 || Cumulative.Num() != Points.Num() || Cumulative.Last() <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	const float D = WrapDistance(Distance, Cumulative.Last());

	// First index whose running length is above D: the segment ends there.
	int32 Upper = Algo::UpperBound(Cumulative, D);
	Upper = FMath::Clamp(Upper, 1, Points.Num() - 1);
	const int32 Lower = Upper - 1;

	const float SegLength = Cumulative[Upper] - Cumulative[Lower];
	const float Alpha = SegLength > KINDA_SMALL_NUMBER ? (D - Cumulative[Lower]) / SegLength : 0.f;
	OutLocation = FMath::Lerp(Points[Lower], Points[Upper], Alpha);

	// Direction over a short stretch around the point: smooth through the corners of the polyline.
	const float Half = 120.f;
	FVector Ahead;
	FVector Behind;
	auto PointAt = [&Points, &Cumulative](float At, FVector& Out)
	{
		const float W = WrapDistance(At, Cumulative.Last());
		int32 U = FMath::Clamp(Algo::UpperBound(Cumulative, W), 1, Points.Num() - 1);
		const float L = Cumulative[U] - Cumulative[U - 1];
		Out = FMath::Lerp(Points[U - 1], Points[U], L > KINDA_SMALL_NUMBER ? (W - Cumulative[U - 1]) / L : 0.f);
	};
	PointAt(D + Half, Ahead);
	PointAt(D - Half, Behind);
	FVector Dir = Ahead - Behind;
	Dir.Z = 0.f;
	if (!Dir.Normalize())
	{
		Dir = Points[Upper] - Points[Lower];
		Dir.Z = 0.f;
		Dir.Normalize();
	}
	OutDirection = Dir;
	return true;
}

float ARailTrack::FindClosestLoopDistance(const TArray<FVector>& Points, const TArray<float>& Cumulative, const FVector& Location)
{
	float Best = 0.f;
	float BestDistSq = TNumericLimits<float>::Max();
	for (int32 i = 1; i < Points.Num() && i < Cumulative.Num(); ++i)
	{
		const FVector A(Points[i - 1].X, Points[i - 1].Y, 0.f);
		const FVector B(Points[i].X, Points[i].Y, 0.f);
		const FVector P(Location.X, Location.Y, 0.f);
		const FVector Closest = FMath::ClosestPointOnSegment(P, A, B);
		const float DistSq = FVector::DistSquared(P, Closest);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Cumulative[i - 1] + FVector::Dist(A, Closest);
		}
	}
	return Best;
}

void ARailTrack::ResampleLoop(const TArray<FVector>& Points, float Spacing, TArray<FVector>& OutPoints)
{
	OutPoints.Reset();
	TArray<float> Lengths;
	BuildCumulativeLengths(Points, Lengths);
	if (Points.Num() < 2 || Lengths.Last() <= KINDA_SMALL_NUMBER || Spacing <= 1.f)
	{
		OutPoints = Points;
		return;
	}
	const float Length = Lengths.Last();
	const int32 Count = FMath::Max(3, FMath::RoundToInt(Length / Spacing));
	const float Step = Length / Count;
	for (int32 i = 0; i < Count; ++i)
	{
		const float D = i * Step;
		int32 U = FMath::Clamp(Algo::UpperBound(Lengths, D), 1, Points.Num() - 1);
		const float L = Lengths[U] - Lengths[U - 1];
		OutPoints.Add(FMath::Lerp(Points[U - 1], Points[U], L > KINDA_SMALL_NUMBER ? (D - Lengths[U - 1]) / L : 0.f));
	}
	const FVector Closing = OutPoints[0];   // a copy: Add() may reallocate
	OutPoints.Add(Closing);
}

FVector ARailTrack::PointAlong(const TArray<FVector>& Points, const TArray<float>& Lengths, float Distance)
{
	if (Points.Num() == 0 || Lengths.Num() != Points.Num())
	{
		return FVector::ZeroVector;
	}
	if (Points.Num() == 1 || Lengths.Last() <= KINDA_SMALL_NUMBER)
	{
		return Points[0];
	}
	const float D = FMath::Clamp(Distance, 0.f, Lengths.Last());
	const int32 U = FMath::Clamp(Algo::UpperBound(Lengths, D), 1, Points.Num() - 1);
	const float L = Lengths[U] - Lengths[U - 1];
	return FMath::Lerp(Points[U - 1], Points[U], L > KINDA_SMALL_NUMBER ? (D - Lengths[U - 1]) / L : 0.f);
}

float ARailTrack::GetRouteLength(uint8 Route) const
{
	const float Ring = GetRingLength();
	if (Route == 1 && HasBranch())
	{
		return BranchCumulative.Last() + FMath::Max(0.f, Ring - BranchJoinDistance);
	}
	return Ring;
}

bool ARailTrack::SampleRoute(uint8 Route, float Distance, FVector& OutLocation, FVector& OutDirection) const
{
	if (Route != 1 || !HasBranch())
	{
		return SampleLoop(GroundPoints, Cumulative, Distance, OutLocation, OutDirection);
	}
	const float RouteLength = GetRouteLength(1);
	const float RingLength = GetRingLength();
	if (RouteLength <= KINDA_SMALL_NUMBER || RingLength <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	const float BranchLength = BranchCumulative.Last();
	// Route 1 = the branch, then the ring from the far junction on to the end (the first junction).
	auto PointAt = [&](float At)
	{
		const float W = WrapDistance(At, RouteLength);
		if (W < BranchLength)
		{
			return PointAlong(BranchPoints, BranchCumulative, W);
		}
		return PointAlong(GroundPoints, Cumulative, FMath::Min(RingLength, BranchJoinDistance + (W - BranchLength)));
	};
	OutLocation = PointAt(Distance);
	// Direction over a short stretch around the point, as SampleLoop.
	FVector Dir = PointAt(Distance + 120.f) - PointAt(Distance - 120.f);
	Dir.Z = 0.f;
	if (!Dir.Normalize())
	{
		Dir = PointAt(Distance + 10.f) - OutLocation;
		Dir.Z = 0.f;
		Dir.Normalize();
	}
	OutDirection = Dir;
	return true;
}

bool ARailTrack::SampleTrack(float Distance, FVector& OutLocation, FVector& OutDirection) const
{
	return SampleRoute(LocalRoute, Distance, OutLocation, OutDirection);
}

float ARailTrack::FindClosestDistance(const FVector& Location) const
{
	return FindClosestLoopDistance(GroundPoints, Cumulative, Location);
}

// ----------------------------------------------------------------------
//  Train
// ----------------------------------------------------------------------

bool ARailTrack::HasLocomotive() const
{
	return TrainCars.Num() > 0 && IsCarAlive(TrainCars[0]);
}

bool ARailTrack::IsCarAlive(const AUnitBase* Car) const
{
	if (!IsValid(Car) || Car->GetUnitState() == UnitData::Dead)
	{
		return false;
	}
	return !Car->Attributes || Car->Attributes->GetHealth() > 0.f;
}

float ARailTrack::GetCarHeight(const AUnitBase* Car) const
{
	const UCapsuleComponent* Capsule = Car ? Car->GetCapsuleComponent() : nullptr;
	return (Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.f) + CarHoverHeight;
}

void ARailTrack::AddCar(AUnitBase* Car)
{
	if (!Car || TrainCars.Contains(Car))
	{
		return;
	}
	TrainCars.Add(Car);
	ForceNetUpdate();
}

bool ARailTrack::GetNextCarSpawnTransform(TSubclassOf<AUnitBase> CarClass, FVector& OutLocation, FRotator& OutRotation) const
{
	FVector Location;
	FVector Direction;
	if (!SampleTrack(GetCarDistance(TrainCars.Num()), Location, Direction))
	{
		return false;
	}
	const AUnitBase* Defaults = CarClass ? CarClass->GetDefaultObject<AUnitBase>() : nullptr;
	OutLocation = Location + FVector(0.f, 0.f, GetCarHeight(Defaults));
	OutRotation = Direction.Rotation();
	return true;
}

void ARailTrack::TakeOverTrain(ARailTrack* Other)
{
	if (!Other || Other == this)
	{
		return;
	}
	TrainCars = Other->TrainCars;
	ConfiguredCars = Other->ConfiguredCars;
	TrainSpeed = Other->TrainSpeed;
	StationStopUntil = Other->StationStopUntil;
	RepairUntil = Other->RepairUntil;
	NextRepairTime = Other->NextRepairTime;
	LapsSinceStation = Other->LapsSinceStation;
	Other->TrainCars.Reset();
	Other->ConfiguredCars.Reset();

	if (TrainCars.Num() > 0 && IsValid(TrainCars[0]))
	{
		TrainDistance = FindClosestDistance(TrainCars[0]->GetActorLocation());
	}
	// The new ring is entered where the locomotive is; the branch comes again after the next laps.
	LocalRoute = 0;
	ReplicatedRoute = 0;
	ReplicatedDistance = TrainDistance;
	ReplicatedSpeed = TrainSpeed;
	Other->ForceNetUpdate();
	ForceNetUpdate();
}

void ARailTrack::ExplodeFrom(int32 Index)
{
	for (int32 i = FMath::Max(0, Index); i < TrainCars.Num(); ++i)
	{
		AUnitBase* Car = TrainCars[i];
		if (IsCarAlive(Car))
		{
			// The normal death: death VFX, shockwave and the death blast.
			Car->SetHealth(0.f);
		}
	}
	if (Index < TrainCars.Num())
	{
		TrainCars.SetNum(FMath::Max(0, Index));
		ForceNetUpdate();
	}
}

void ARailTrack::RemoveDeadCars()
{
	for (int32 i = 0; i < TrainCars.Num(); ++i)
	{
		if (!IsCarAlive(TrainCars[i]))
		{
			// A lost car takes everything behind it along; a lost locomotive the whole train.
			ExplodeFrom(i);
			return;
		}
	}
}

float ARailTrack::ComputeTargetSpeed(double Now)
{
	if (Now < StationStopUntil)
	{
		return 0.f;
	}

	const ARTSGameModeBase* GameMode = GetWorld() ? Cast<ARTSGameModeBase>(GetWorld()->GetAuthGameMode()) : nullptr;
	if (!GameMode || TrainCars.Num() == 0)
	{
		return CruiseSpeed;
	}

	// Look as far ahead as the train needs to stop from its current speed.
	const float Front = TrainDistance + CarHalfLength;
	const float StopDistance = (TrainSpeed * TrainSpeed) / (2.f * BrakeDeceleration);
	const float LookAhead = StopDistance + FriendlyStopMargin + 300.f;
	const int32 TeamOfTrain = TrainCars[0]->TeamId;

	FVector FrontLocation;
	FVector FrontDirection;
	if (!SampleTrack(Front, FrontLocation, FrontDirection))
	{
		return CruiseSpeed;
	}

	float AllowedSpeed = CruiseSpeed;
	const float Step = 100.f;
	for (AActor* Actor : GameMode->AllUnits)
	{
		const AUnitBase* Unit = Cast<AUnitBase>(Actor);
		if (!Unit || !IsCarAlive(Unit) || Unit->IsUnitFlying() || Unit->IsA<ABuildingBase>() || TrainCars.Contains(Unit))
		{
			continue;
		}
		if (!RailTrackInternal::AreFriends(GetWorld(), TeamOfTrain, Unit->TeamId))
		{
			continue;
		}
		const FVector UnitLocation = Unit->GetActorLocation();
		if (FVector::DistSquared2D(UnitLocation, FrontLocation) > FMath::Square(LookAhead + 400.f))
		{
			continue;
		}
		const float Reach = TrackHalfWidth + RailTrackInternal::GetUnitRadius(Unit);
		for (float Ahead = 0.f; Ahead <= LookAhead; Ahead += Step)
		{
			FVector Sample;
			FVector Dir;
			if (SampleTrack(Front + Ahead, Sample, Dir) && FVector::DistSquared2D(Sample, UnitLocation) < FMath::Square(Reach))
			{
				// Brake so that the train stands FriendlyStopMargin before the unit - or, when it pushes
				// friendly units aside, creeps on at PushSpeed.
				const float Room = FMath::Max(0.f, Ahead - FriendlyStopMargin);
				const float BrakeSpeed = FMath::Sqrt(2.f * BrakeDeceleration * Room);
				AllowedSpeed = FMath::Min(AllowedSpeed, bPushFriendlyUnits ? FMath::Max(PushSpeed, BrakeSpeed) : BrakeSpeed);
				break;
			}
		}
	}
	return AllowedSpeed;
}

void ARailTrack::PushFriendlyUnits(float DeltaTime)
{
	UWorld* World = GetWorld();
	const ARTSGameModeBase* GameMode = World ? Cast<ARTSGameModeBase>(World->GetAuthGameMode()) : nullptr;
	UMassEntitySubsystem* EntitySubsystem = World ? World->GetSubsystem<UMassEntitySubsystem>() : nullptr;
	if (!bPushFriendlyUnits || !GameMode || !EntitySubsystem || TrainCars.Num() == 0 || DeltaTime <= 0.f)
	{
		return;
	}
	FMassEntityManager& EntityManager = EntitySubsystem->GetMutableEntityManager();
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

	// The corridor of every car; the locomotive's reaches PushAheadDistance further forward.
	struct FCarPose { FVector Location; FVector Direction; float Front; };
	TArray<FCarPose, TInlineAllocator<16>> Poses;
	FBox2D Bounds(ForceInit);
	for (int32 i = 0; i < TrainCars.Num(); ++i)
	{
		FCarPose Pose;
		if (SampleTrack(GetCarDistance(i), Pose.Location, Pose.Direction))
		{
			Pose.Front = CarHalfLength + (i == 0 ? PushAheadDistance : 0.f);
			Poses.Add(Pose);
			Bounds += FVector2D(Pose.Location);
		}
	}
	if (Poses.Num() == 0)
	{
		return;
	}
	Bounds = Bounds.ExpandBy(CarHalfLength + PushAheadDistance + TrackHalfWidth + 300.f);
	const int32 TeamOfTrain = TrainCars[0]->TeamId;

	for (AActor* Actor : GameMode->AllUnits)
	{
		AUnitBase* Unit = Cast<AUnitBase>(Actor);
		if (!Unit || !IsCarAlive(Unit) || Unit->IsUnitFlying() || Unit->IsA<ABuildingBase>() || TrainCars.Contains(Unit)
			|| !Unit->MassActorBindingComponent)
		{
			continue;
		}
		const FVector UnitLocation = Unit->GetActorLocation();
		if (!Bounds.IsInside(FVector2D(UnitLocation)) || !RailTrackInternal::AreFriends(World, TeamOfTrain, Unit->TeamId))
		{
			continue;
		}
		const float Radius = RailTrackInternal::GetUnitRadius(Unit);
		for (const FCarPose& Pose : Poses)
		{
			const FVector Offset(UnitLocation.X - Pose.Location.X, UnitLocation.Y - Pose.Location.Y, 0.f);
			const float Along = FVector::DotProduct(Offset, Pose.Direction);
			const FVector Side = FVector::CrossProduct(FVector::UpVector, Pose.Direction).GetSafeNormal2D();
			const float Across = FVector::DotProduct(Offset, Side);
			const float Reach = TrackHalfWidth + Radius;
			if (Along < -(CarHalfLength + Radius) || Along > Pose.Front + Radius || FMath::Abs(Across) >= Reach)
			{
				continue;
			}

			// Slide out to the side the unit already leans to, never further than the corridor edge.
			const float SideSign = Across >= 0.f ? 1.f : -1.f;
			const float Step = FMath::Min(PushSideSpeed * DeltaTime, Reach - FMath::Abs(Across) + 5.f);
			const FMassEntityHandle Entity = Unit->MassActorBindingComponent->GetEntityHandle();
			FTransformFragment* Transform = EntityManager.IsEntityValid(Entity) ? EntityManager.GetFragmentDataPtr<FTransformFragment>(Entity) : nullptr;
			if (!Transform)
			{
				break;
			}
			const FVector From = Transform->GetTransform().GetLocation();
			const FVector To = From + Side * (SideSign * Step);
			// Stay on the navmesh (as the death blast push does): off it the unit would only be pulled back.
			if (NavSys)
			{
				FNavLocation OnMesh;
				if (!NavSys->ProjectPointToNavigation(To, OnMesh, FVector(50.f, 50.f, 500.f)) || FVector::Dist2D(OnMesh.Location, To) > 10.f)
				{
					break;
				}
			}
			Transform->GetMutableTransform().SetLocation(To);

			// A unit that only stands there stays where it was pushed to instead of walking back onto the rail.
			if (Unit->GetUnitState() == UnitData::Idle)
			{
				if (FMassAIStateFragment* State = EntityManager.GetFragmentDataPtr<FMassAIStateFragment>(Entity))
				{
					State->StoredLocation = To;
				}
			}
			break;
		}
	}
}

void ARailTrack::ApplyOverrunDamage(double Now)
{
	const ARTSGameModeBase* GameMode = GetWorld() ? Cast<ARTSGameModeBase>(GetWorld()->GetAuthGameMode()) : nullptr;
	if (!GameMode || TrainCars.Num() == 0 || OverrunDamage <= 0.f)
	{
		return;
	}

	struct FCarPose { FVector Location; FVector Direction; int32 TeamId; };
	TArray<FCarPose, TInlineAllocator<16>> Poses;
	FBox2D Bounds(ForceInit);
	for (int32 i = 0; i < TrainCars.Num(); ++i)
	{
		FCarPose Pose;
		if (SampleTrack(GetCarDistance(i), Pose.Location, Pose.Direction))
		{
			Pose.TeamId = TrainCars[i]->TeamId;
			Poses.Add(Pose);
			Bounds += FVector2D(Pose.Location);
		}
	}
	if (Poses.Num() == 0)
	{
		return;
	}
	Bounds = Bounds.ExpandBy(CarHalfLength + TrackHalfWidth + 300.f);

	for (AActor* Actor : GameMode->AllUnits)
	{
		AUnitBase* Unit = Cast<AUnitBase>(Actor);
		if (!Unit || !IsCarAlive(Unit) || Unit->IsUnitFlying() || Unit->IsA<ABuildingBase>() || TrainCars.Contains(Unit))
		{
			continue;
		}
		const FVector UnitLocation = Unit->GetActorLocation();
		if (!Bounds.IsInside(FVector2D(UnitLocation)))
		{
			continue;
		}
		if (RailTrackInternal::AreFriends(GetWorld(), Poses[0].TeamId, Unit->TeamId))
		{
			continue;
		}
		if (const double* Last = LastOverrunTime.Find(Unit); Last && Now - *Last < OverrunCooldown)
		{
			continue;
		}
		const float Radius = RailTrackInternal::GetUnitRadius(Unit);
		for (const FCarPose& Pose : Poses)
		{
			const FVector Offset(UnitLocation.X - Pose.Location.X, UnitLocation.Y - Pose.Location.Y, 0.f);
			const float Along = FVector::DotProduct(Offset, Pose.Direction);
			const float Across = FMath::Abs(Offset.X * Pose.Direction.Y - Offset.Y * Pose.Direction.X);
			if (FMath::Abs(Along) <= CarHalfLength + Radius && Across <= TrackHalfWidth + Radius)
			{
				LastOverrunTime.Add(Unit, Now);
				Unit->ApplyDamageAsEffect(OverrunDamage);
				break;
			}
		}
	}

	// Forget the victims whose cooldown is over (and the dead).
	for (auto It = LastOverrunTime.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || Now - It.Value() > OverrunCooldown * 2.0)
		{
			It.RemoveCurrent();
		}
	}
}

void ARailTrack::AdvanceServer(float Delta, double Now)
{
	float Length = GetTrackLength();
	if (Length <= 0.f)
	{
		return;
	}
	const float Previous = TrainDistance;
	float Next = TrainDistance + Delta;

	// The station stop: on the branch (without a branch at the junction), only when a car is damaged.
	const bool bStopOnThisRoute = HasBranch() ? (LocalRoute == 1) : true;
	if (bStopOnThisRoute && Delta > 0.f && Previous < StationStopDistance && Next >= StationStopDistance && IsValid(Station))
	{
		bool bDamaged = false;
		for (const AUnitBase* Car : TrainCars)
		{
			if (Car && Car->Attributes && Car->Attributes->GetHealth() < Car->Attributes->GetMaxHealth() - 1.f)
			{
				bDamaged = true;
				break;
			}
		}
		if (bDamaged)
		{
			// Halt at the platform; the repair starts with the stop and runs on after it.
			TrainDistance = StationStopDistance;
			TrainSpeed = 0.f;
			StationStopUntil = Now + StationStopDuration;
			RepairUntil = Now + RepairDuration;
			NextRepairTime = Now;
			return;
		}
	}

	if (Next >= Length)
	{
		// End of the route = back at the junction: the switch decides the next route.
		Next -= Length;
		if (LocalRoute == 0)
		{
			++LapsSinceStation;
			if (HasBranch() && LapsSinceStation >= LapsPerStationVisit)
			{
				LapsSinceStation = 0;
				LocalRoute = 1;
				UE_LOG(LogTemp, Log, TEXT("[Rail] %s: switch to the station branch"), *GetName());
			}
		}
		else
		{
			LocalRoute = 0;
		}
		ReplicatedRoute = LocalRoute;
		Length = GetTrackLength();
	}
	TrainDistance = WrapDistance(Next, Length);
}

void ARailTrack::ApplyRepair(double Now)
{
	if (Now > RepairUntil || Now < NextRepairTime || RepairPerTick <= 0.f)
	{
		return;
	}
	NextRepairTime = Now + RepairInterval;
	for (AUnitBase* Car : TrainCars)
	{
		if (IsCarAlive(Car))
		{
			RailTrackInternal::HealUnit(Car, RepairPerTick);
		}
	}
}

void ARailTrack::ServerTickTrain(float DeltaTime)
{
	if (bRetired)
	{
		return;
	}
	if (bBranchVisualOnly)
	{
		// Only paints the branch; it goes with its station.
		if (!IsValid(Station) || Station->GetUnitState() == UnitData::Dead)
		{
			Retire();
		}
		return;
	}
	if (!IsValid(Station) || Station->GetUnitState() == UnitData::Dead)
	{
		// Without its station the train is lost and the rail is taken up.
		ExplodeFrom(0);
		Retire();
		return;
	}

	RemoveDeadCars();
	if (TrainCars.Num() == 0 || GetTrackLength() <= 0.f)
	{
		TrainSpeed = 0.f;
		ReplicatedSpeed = 0.f;
		UpdateTrainSound(false);
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const float Target = ComputeTargetSpeed(Now);
	TrainSpeed = Target > TrainSpeed
		? FMath::Min(Target, TrainSpeed + Acceleration * DeltaTime)
		: FMath::Max(Target, TrainSpeed - BrakeDeceleration * DeltaTime);

	const uint8 RouteBefore = LocalRoute;
	AdvanceServer(TrainSpeed * DeltaTime, Now);
	ApplyRepair(Now);
	UpdateTrainSound(RouteBefore != 1 && LocalRoute == 1);
	PushFriendlyUnits(DeltaTime);
	if (TrainSpeed >= MinOverrunSpeed)
	{
		ApplyOverrunDamage(Now);
	}

	ReplicatedDistance = TrainDistance;
	ReplicatedSpeed = TrainSpeed;
}

void ARailTrack::ClientTickTrain(float DeltaTime)
{
	if (bBranchVisualOnly)
	{
		return;
	}
	// The switch: the server's route, the distance is corrected below.
	const bool bSwitchedToBranch = ReplicatedRoute != LocalRoute && ReplicatedRoute == 1;
	LocalRoute = ReplicatedRoute;
	const float Length = GetTrackLength();
	if (Length <= 0.f)
	{
		return;
	}
	TrainSpeed = ReplicatedSpeed;
	UpdateTrainSound(bSwitchedToBranch);
	TrainDistance = WrapDistance(TrainDistance + TrainSpeed * DeltaTime, Length);

	// Steer towards the server value, extrapolated from when it arrived: snap when far off
	// (first sight, a station stop), else ease in.
	const double Now = GetWorld()->GetTimeSeconds();
	if (!FMath::IsNearlyEqual(LastSeenReplicatedDistance, ReplicatedDistance))
	{
		LastSeenReplicatedDistance = ReplicatedDistance;
		LastSeenReplicatedTime = Now;
	}
	if (LastSeenReplicatedTime < 0.0)
	{
		return;
	}
	const float Expected = WrapDistance(LastSeenReplicatedDistance + TrainSpeed * static_cast<float>(Now - LastSeenReplicatedTime), Length);
	const float Error = RailTrackInternal::LoopDelta(Expected, TrainDistance, Length);
	TrainDistance = FMath::Abs(Error) > 400.f
		? Expected
		: WrapDistance(TrainDistance + Error * FMath::Min(1.f, 3.f * DeltaTime), Length);
}

// ----------------------------------------------------------------------
//  Sound
// ----------------------------------------------------------------------

void ARailTrack::PlayTrainEvent(USoundBase* Sound) const
{
	const AUnitBase* Locomotive = TrainCars.Num() > 0 ? TrainCars[0].Get() : nullptr;
	if (Sound && IsValid(Locomotive))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Locomotive->GetActorLocation(), EventVolume, 1.f, 0.f, SoundAttenuation);
	}
}

void ARailTrack::UpdateTrainSound(bool bSwitchedToBranch)
{
	if (IsNetMode(NM_DedicatedServer))
	{
		return;
	}
	AUnitBase* Locomotive = (TrainCars.Num() > 0 && IsCarAlive(TrainCars[0])) ? TrainCars[0].Get() : nullptr;

	// The hum rides on the locomotive; a new locomotive (or none) moves or stops it.
	if (HoverAudioOwner.Get() != Locomotive)
	{
		if (HoverAudio)
		{
			HoverAudio->Stop();
			HoverAudio = nullptr;
		}
		HoverAudioOwner = Locomotive;
		if (Locomotive && HoverLoopSound)
		{
			HoverAudio = UGameplayStatics::SpawnSoundAttached(HoverLoopSound, Locomotive->GetRootComponent(), NAME_None,
				FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, /*bStopWhenAttachedToDestroyed=*/true,
				HoverVolume * HoverIdleVolumeFactor, HoverPitchStanding, 0.f, SoundAttenuation);
		}
	}
	if (HoverAudio)
	{
		const float SpeedAlpha = FMath::Clamp(FMath::Abs(TrainSpeed) / FMath::Max(1.f, CruiseSpeed), 0.f, 1.f);
		HoverAudio->SetVolumeMultiplier(HoverVolume * FMath::Lerp(HoverIdleVolumeFactor, 1.f, SpeedAlpha));
		HoverAudio->SetPitchMultiplier(FMath::Lerp(HoverPitchStanding, HoverPitchCruise, SpeedAlpha));
	}

	if (bSwitchedToBranch)
	{
		PlayTrainEvent(SwitchSound);
	}

	// Arrival: the train came to a halt at the station stop.
	const bool bStopRoute = HasBranch() ? (LocalRoute == 1) : true;
	const bool bAtStation = bStopRoute && FMath::Abs(TrainDistance - StationStopDistance) < 150.f && FMath::Abs(TrainSpeed) < 1.f;
	if (bAtStation && !bWasStoppedAtStation)
	{
		PlayTrainEvent(StationArrivalSound);
	}
	bWasStoppedAtStation = bAtStation;
}
