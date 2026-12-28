// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

// Rail geometry (26.12.2026): the train places every car from ARailTrack::SampleLoop on a closed loop - a wrong
// wrap or a jump at the closing point would teleport cars every lap.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Actors/RailTrack.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace RTSRailTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A closed square 1000 x 1000 (length 4000), starting at the origin, counter-clockwise. */
	TArray<FVector> MakeSquare()
	{
		return { FVector(0, 0, 0), FVector(1000, 0, 0), FVector(1000, 1000, 0), FVector(0, 1000, 0), FVector(0, 0, 0) };
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSRailLoopSamplingTest, "RTSUnitTemplate.Logic.Rail.LoopSampling", RTSRailTests::TestFlags)

bool FRTSRailLoopSamplingTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Square = RTSRailTests::MakeSquare();
	TArray<float> Lengths;
	ARailTrack::BuildCumulativeLengths(Square, Lengths);
	TestEqual(TEXT("Loop length"), Lengths.Last(), 4000.f, 0.01f);

	// Wrapping: negative, beyond one lap, exactly one lap.
	TestEqual(TEXT("Wrap -100"), ARailTrack::WrapDistance(-100.f, 4000.f), 3900.f, 0.01f);
	TestEqual(TEXT("Wrap 4100"), ARailTrack::WrapDistance(4100.f, 4000.f), 100.f, 0.01f);
	TestEqual(TEXT("Wrap 4000"), ARailTrack::WrapDistance(4000.f, 4000.f), 0.f, 0.01f);
	TestEqual(TEXT("Wrap on empty loop"), ARailTrack::WrapDistance(123.f, 0.f), 0.f);

	FVector Location;
	FVector Direction;
	TestTrue(TEXT("Sample mid first side"), ARailTrack::SampleLoop(Square, Lengths, 500.f, Location, Direction));
	TestTrue(TEXT("Mid first side location"), Location.Equals(FVector(500, 0, 0), 0.5f));
	TestTrue(TEXT("Mid first side heads +X"), Direction.Equals(FVector(1, 0, 0), 0.01f));

	ARailTrack::SampleLoop(Square, Lengths, 1500.f, Location, Direction);
	TestTrue(TEXT("Second side location"), Location.Equals(FVector(1000, 500, 0), 0.5f));
	TestTrue(TEXT("Second side heads +Y"), Direction.Equals(FVector(0, 1, 0), 0.01f));

	// Across the closing point the location is continuous: a car right before and right after the station
	// stop stands close together.
	FVector Before;
	FVector After;
	ARailTrack::SampleLoop(Square, Lengths, 3990.f, Before, Direction);
	ARailTrack::SampleLoop(Square, Lengths, 10.f, After, Direction);
	TestTrue(TEXT("No jump across the closing point"), FVector::Dist(Before, After) < 25.f);

	// Corners are rounded in the direction: at a corner it points between both sides.
	ARailTrack::SampleLoop(Square, Lengths, 1000.f, Location, Direction);
	TestTrue(TEXT("Corner direction is diagonal"), Direction.Equals(FVector(1, 1, 0).GetSafeNormal(), 0.05f));

	// Closest distance (2D) of points beside the rail.
	TestEqual(TEXT("Closest on first side"), ARailTrack::FindClosestLoopDistance(Square, Lengths, FVector(300, -50, 99)), 300.f, 0.5f);
	TestEqual(TEXT("Closest on last side"), ARailTrack::FindClosestLoopDistance(Square, Lengths, FVector(-40, 250, 0)), 3750.f, 0.5f);

	// Too few points: no sample.
	TArray<float> NoLengths;
	TestFalse(TEXT("Empty loop gives no sample"), ARailTrack::SampleLoop(TArray<FVector>(), NoLengths, 0.f, Location, Direction));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSRailResampleTest, "RTSUnitTemplate.Logic.Rail.Resample", RTSRailTests::TestFlags)

bool FRTSRailResampleTest::RunTest(const FString& Parameters)
{
	TArray<FVector> Even;
	ARailTrack::ResampleLoop(RTSRailTests::MakeSquare(), 150.f, Even);

	TestTrue(TEXT("Closed again"), Even.Num() > 3 && Even[0].Equals(Even.Last(), 0.01f));
	TestTrue(TEXT("Starts at the station stop"), Even[0].Equals(FVector::ZeroVector, 0.01f));

	TArray<float> Lengths;
	ARailTrack::BuildCumulativeLengths(Even, Lengths);
	// Corners are cut a little by even spacing - the length stays within one spacing of the original.
	TestTrue(TEXT("Length kept"), FMath::Abs(Lengths.Last() - 4000.f) < 150.f);

	float MaxStep = 0.f;
	for (int32 i = 1; i < Even.Num(); ++i)
	{
		MaxStep = FMath::Max(MaxStep, FVector::Dist(Even[i - 1], Even[i]));
	}
	TestTrue(TEXT("No step longer than the spacing"), MaxStep <= 150.f + 1.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
