// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

#include "System/RailStationComponent.h"
#include "Actors/RailTrack.h"
#include "Characters/Unit/BuildingBase.h"
#include "NavFilters/NavFilter_RailTrack.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NavigationData.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "GAS/RailStationAbility.h"

URailStationComponent::URailStationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void URailStationComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(URailStationComponent, TrackLevel);
	DOREPLIFETIME(URailStationComponent, Track);
}

URailStationComponent* URailStationComponent::FindOrAdd(ABuildingBase* Station)
{
	if (!Station)
	{
		return nullptr;
	}
	if (URailStationComponent* Existing = Station->FindComponentByClass<URailStationComponent>())
	{
		return Existing;
	}
	if (!Station->HasAuthority())
	{
		return nullptr;
	}
	URailStationComponent* Component = NewObject<URailStationComponent>(Station, TEXT("RailStation"));
	Component->RegisterComponent();
	Station->AddInstanceComponent(Component);
	return Component;
}

void URailStationComponent::ScheduleInitialTrack(TSubclassOf<URailStationAbility> LayAbility)
{
	ABuildingBase* Station = Cast<ABuildingBase>(GetOwner());
	if (!LayAbility || !Station || !Station->HasAuthority() || TrackLevel > 0 || InitialTrackTimer.IsValid())
	{
		return;
	}
	InitialLayAbility = LayAbility;
	InitialTrackAttempts = 0;
	// Not at once: the navmesh around the new building is rebuilt a moment after it appears.
	GetWorld()->GetTimerManager().SetTimer(InitialTrackTimer, this, &URailStationComponent::TryLayInitialTrack,
		InitialTrackRetrySeconds, /*bLoop=*/true, InitialTrackRetrySeconds);
}

void URailStationComponent::TryLayInitialTrack()
{
	ABuildingBase* Station = Cast<ABuildingBase>(GetOwner());
	const URailStationAbility* Ability = InitialLayAbility ? InitialLayAbility->GetDefaultObject<URailStationAbility>() : nullptr;
	++InitialTrackAttempts;
	const bool bGiveUp = InitialTrackAttempts >= InitialTrackTries;
	if (!Station || !Ability || TrackLevel > 0 || Station->GetUnitState() == UnitData::Dead
		|| (Ability->LayOrUpgradeTrack(Station) || bGiveUp))
	{
		if (bGiveUp && TrackLevel == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Rail] %s: no free first ring after %d tries - the ability can lay it"),
				*GetNameSafe(Station), InitialTrackAttempts);
		}
		GetWorld()->GetTimerManager().ClearTimer(InitialTrackTimer);
	}
}

namespace RailStationInternal
{
	struct FRailNav
	{
		UNavigationSystemV1* NavSys = nullptr;
		const ANavigationData* NavData = nullptr;
		FSharedConstNavQueryFilter Filter;

		explicit FRailNav(UWorld* World)
		{
			NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
			NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
			if (NavData)
			{
				Filter = UNavigationQueryFilter::GetQueryFilter(*NavData, World, UNavFilter_RailTrack::StaticClass());
			}
		}

		bool IsValid() const { return NavSys && NavData; }

		bool Project(const FVector& Point, const FVector& Extent, FVector& Out) const
		{
			FNavLocation NavLocation;
			if (NavSys->ProjectPointToNavigation(Point, NavLocation, Extent, NavData, Filter))
			{
				Out = NavLocation.Location;
				return true;
			}
			return false;
		}

		/** True when the straight line from A to B stays on allowed navmesh. */
		bool IsStraightClear(const FVector& A, const FVector& B) const
		{
			FVector Hit;
			return !NavData->Raycast(A, B, Hit, Filter);
		}
	};
}

bool URailStationComponent::ComputeStationRing(UWorld* World, const FVector& StationLocation, const FVector& PreferredForward,
	float Clearance, float Radius, int32 NumWaypoints, FRailStationRing& Out)
{
	Out = FRailStationRing();
	FVector Forward = PreferredForward.GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::ForwardVector;
	}

	// The preferred junction direction first; the others when the ring needs a long detour or has no branch.
	const float Circumference = 2.f * PI * Radius;
	float BestRatio = TNumericLimits<float>::Max();
	bool bBestHasBranch = false;
	for (int32 Step = 0; Step < 8; ++Step)
	{
		const float Yaw = (Step % 2 == 0 ? 1.f : -1.f) * 45.f * ((Step + 1) / 2);
		const FVector Direction = Forward.RotateAngleAxis(Yaw, FVector::UpVector);
		FRailStationRing Candidate;
		if (!ComputeRing(World, StationLocation, Direction, Radius, NumWaypoints, Candidate.Ring))
		{
			continue;
		}
		const bool bHasBranch = ComputeBranch(World, StationLocation, Clearance, Candidate.Ring, Candidate.Branch, Candidate.StopPoint);
		if (!bHasBranch)
		{
			Candidate.Branch.Reset();
			Candidate.StopPoint = Candidate.Ring[0];
		}
		TArray<float> Lengths;
		ARailTrack::BuildCumulativeLengths(Candidate.Ring, Lengths);
		const float Ratio = Lengths.Last() / FMath::Max(1.f, Circumference);
		// A branch beats any ring without one.
		if ((bHasBranch && !bBestHasBranch) || (bHasBranch == bBestHasBranch && Ratio < BestRatio))
		{
			BestRatio = Ratio;
			bBestHasBranch = bHasBranch;
			Out = MoveTemp(Candidate);
		}
		if (bBestHasBranch && BestRatio < 1.35f)
		{
			break;
		}
	}
	return Out.Ring.Num() >= 4;
}

bool URailStationComponent::ComputeRing(UWorld* World, const FVector& Center, const FVector& StartDirection,
	float Radius, int32 NumWaypoints, TArray<FVector>& OutRing)
{
	const RailStationInternal::FRailNav Nav(World);
	if (!Nav.IsValid())
	{
		return false;
	}
	const FVector Extent(400.f, 400.f, 1500.f);

	// The ring points, the junction first.
	TArray<FVector> Waypoints;
	FVector First;
	const FVector Start = Center + StartDirection * Radius;
	if (!Nav.Project(Start, Extent, First) && !Nav.Project(Start, Extent * 2.f, First))
	{
		return false;
	}
	Waypoints.Add(First);
	const int32 Count = FMath::Clamp(NumWaypoints, 6, 64);
	for (int32 k = 1; k < Count; ++k)
	{
		const FVector Spoke = StartDirection.RotateAngleAxis(360.f * k / Count, FVector::UpVector);
		FVector Projected;
		if (Nav.Project(Center + Spoke * Radius, Extent, Projected))
		{
			Waypoints.Add(Projected);
		}
	}
	if (Waypoints.Num() < 4)
	{
		return false;
	}
	Waypoints.Add(First);

	// The shortest rail path between neighbouring ring points. A point that cannot be reached is
	// skipped (the path runs from the one before it to the next).
	OutRing.Reset();
	OutRing.Add(First);
	FVector From = First;
	int32 Joined = 0;
	for (int32 k = 1; k < Waypoints.Num(); ++k)
	{
		const bool bLast = (k == Waypoints.Num() - 1);
		UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, From, Waypoints[k], nullptr, UNavFilter_RailTrack::StaticClass());
		if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 2)
		{
			if (bLast)
			{
				return false;
			}
			continue;
		}
		for (int32 p = 1; p < Path->PathPoints.Num(); ++p)
		{
			OutRing.Add(Path->PathPoints[p]);
		}
		From = Waypoints[k];
		++Joined;
	}
	if (Joined < 3)
	{
		return false;
	}
	OutRing.Last() = OutRing[0];

	SmoothLoopOnNav(World, OutRing, 4);
	TArray<FVector> Even;
	ARailTrack::ResampleLoop(OutRing, 150.f, Even);
	OutRing = MoveTemp(Even);
	DropLoopToGround(World, OutRing);
	return OutRing.Num() >= 4;
}

bool URailStationComponent::ComputeBranch(UWorld* World, const FVector& Center, float Clearance, const TArray<FVector>& Ring,
	TArray<FVector>& OutBranch, FVector& OutStopPoint)
{
	OutBranch.Reset();
	const RailStationInternal::FRailNav Nav(World);
	if (!Nav.IsValid() || Ring.Num() < 4)
	{
		return false;
	}
	TArray<float> Lengths;
	ARailTrack::BuildCumulativeLengths(Ring, Lengths);

	// Junction A (the ring's start) and the far junction B (the ring point opposite A).
	const FVector A = Ring[0];
	FVector DirA;
	FVector Unused;
	ARailTrack::SampleLoop(Ring, Lengths, 0.f, Unused, DirA);
	const FVector Opposite(2.f * Center.X - A.X, 2.f * Center.Y - A.Y, A.Z);
	const float JoinDistance = ARailTrack::FindClosestLoopDistance(Ring, Lengths, Opposite);
	FVector B;
	FVector DirB;
	ARailTrack::SampleLoop(Ring, Lengths, JoinDistance, B, DirB);
	FVector AB = B - A;
	AB.Z = 0.f;
	if (AB.Size() < 500.f || JoinDistance < Lengths.Last() * 0.25f || JoinDistance > Lengths.Last() * 0.75f)
	{
		return false;
	}
	const FVector Across = AB.GetSafeNormal();

	// The train passes the station on the side the ring leaves A to, Clearance from its centre.
	FVector Side = DirA - Across * FVector::DotProduct(DirA, Across);
	Side.Z = 0.f;
	if (!Side.Normalize())
	{
		Side = FVector::CrossProduct(FVector::UpVector, Across);
	}
	OutStopPoint = FVector(Center.X, Center.Y, Center.Z) + Side * Clearance;

	// Two Hermite curves: A along the ring -> the stop along AB -> B along the ring.
	TArray<FVector> Curve;
	auto AddHermite = [&Curve](const FVector& P0, const FVector& T0, const FVector& P1, const FVector& T1, bool bFirst)
	{
		const float Length = FVector::Dist2D(P0, P1);
		const FVector M0 = T0 * Length;
		const FVector M1 = T1 * Length;
		const int32 Steps = FMath::Max(4, FMath::CeilToInt(Length / 100.f));
		for (int32 s = bFirst ? 0 : 1; s <= Steps; ++s)
		{
			const float t = static_cast<float>(s) / Steps;
			const float t2 = t * t;
			const float t3 = t2 * t;
			Curve.Add((2.f * t3 - 3.f * t2 + 1.f) * P0 + (t3 - 2.f * t2 + t) * M0 + (-2.f * t3 + 3.f * t2) * P1 + (t3 - t2) * M1);
		}
	};
	const FVector Stop(OutStopPoint.X, OutStopPoint.Y, (A.Z + B.Z) * 0.5f);
	AddHermite(A, DirA, Stop, Across, true);
	AddHermite(Stop, Across, B, DirB, false);

	// On allowed navmesh all the way (no building, no cliff in between).
	const FVector Extent(150.f, 150.f, 1500.f);
	for (int32 i = 0; i < Curve.Num(); ++i)
	{
		FVector OnNav;
		if (!Nav.Project(Curve[i], Extent, OnNav) || FVector::Dist2D(OnNav, Curve[i]) > 60.f)
		{
			return false;
		}
		if (i > 0 && !Nav.IsStraightClear(OutBranch.Last(), OnNav))
		{
			OutBranch.Reset();
			return false;
		}
		OutBranch.Add(OnNav);
	}
	OutBranch[0] = A;
	OutBranch.Last() = B;
	DropLoopToGround(World, OutBranch);
	OutBranch[0] = A;
	OutBranch.Last() = B;
	return OutBranch.Num() >= 4;
}

void URailStationComponent::SmoothLoopOnNav(UWorld* World, TArray<FVector>& InOutLoop, int32 Iterations)
{
	const RailStationInternal::FRailNav Nav(World);
	if (!Nav.IsValid() || InOutLoop.Num() < 4)
	{
		return;
	}

	// Work on the open ring (without the closing duplicate).
	TArray<FVector> Ring = InOutLoop;
	Ring.Pop();
	for (int32 Iteration = 0; Iteration < Iterations; ++Iteration)
	{
		const int32 N = Ring.Num();
		TArray<FVector> Next;
		Next.Reserve(N * 2);
		for (int32 i = 0; i < N; ++i)
		{
			const FVector& Prev = Ring[(i - 1 + N) % N];
			const FVector& Corner = Ring[i];
			const FVector& After = Ring[(i + 1) % N];
			// The station stop stays where it is (the train halts there).
			if (i == 0)
			{
				Next.Add(Corner);
				continue;
			}
			const FVector CutIn = FMath::Lerp(Corner, Prev, 0.25f);
			const FVector CutOut = FMath::Lerp(Corner, After, 0.25f);
			if (Nav.IsStraightClear(CutIn, CutOut))
			{
				Next.Add(CutIn);
				Next.Add(CutOut);
			}
			else
			{
				// The cut would leave the allowed area (a building corner, a cliff edge): keep the corner.
				Next.Add(Corner);
			}
		}
		Ring = MoveTemp(Next);
	}
	// A copy: Add() may reallocate the array the reference points into.
	const FVector Closing = Ring[0];
	Ring.Add(Closing);
	InOutLoop = MoveTemp(Ring);
}

void URailStationComponent::DropLoopToGround(UWorld* World, TArray<FVector>& InOutLoop)
{
	const RailStationInternal::FRailNav Nav(World);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RailTrackGround), false);

	for (FVector& Point : InOutLoop)
	{
		FVector OnNav = Point;
		if (Nav.IsValid())
		{
			Nav.Project(Point, FVector(100.f, 100.f, 800.f), OnNav);
		}
		// The navmesh height is a few units off the surface; a trace finds the surface. A hit far
		// from the navmesh is something else (a roof, a volume) and is ignored.
		FHitResult Hit;
		const FVector Start = OnNav + FVector(0.f, 0.f, 400.f);
		const FVector End = OnNav - FVector(0.f, 0.f, 800.f);
		if (World->LineTraceSingleByObjectType(Hit, Start, End, Objects, Params) && FMath::Abs(Hit.ImpactPoint.Z - OnNav.Z) < 150.f)
		{
			OnNav.Z = Hit.ImpactPoint.Z;
		}
		Point = OnNav;
	}
}
