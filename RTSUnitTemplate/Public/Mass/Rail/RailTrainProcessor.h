// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "MassProcessor.h"
#include "MassEntityQuery.h"
#include "MassEntityTypes.h"
#include "RailTrainProcessor.generated.h"

/** A unit that is a car of a train (ARailTrack::TrainCars) - placed on the rail by URailTrainProcessor. */
USTRUCT()
struct RTSUNITTEMPLATE_API FMassRailCarTag : public FMassTag
{
	GENERATED_BODY()
};

/**
 * Runs the trains (ARailTrack) and keeps their cars on the rail.
 *
 * Per frame: the server runs each train's logic (ARailTrack::ServerTickTrain - speed, stopping
 * before friendly units, overrun damage, station stop with repair, chain explosion); clients
 * follow the replicated distance (ClientTickTrain). Then every car (FMassRailCarTag) gets its pose
 * from the rail - Mass transform and actor alike. It runs after the transform sync and the hover
 * processor, so nothing else turns or moves a car afterwards; normal XY movement, separation and
 * avoidance are switched off for cars when they join a train.
 */
UCLASS()
class RTSUNITTEMPLATE_API URailTrainProcessor : public UMassProcessor
{
	GENERATED_BODY()

public:
	URailTrainProcessor();

protected:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;

	/** Never pruned: the processor itself tags the first car, so before that no entity matches its query. */
	virtual bool ShouldAllowQueryBasedPruning(const bool bRuntimeMode = true) const override { return false; }

private:
	FMassEntityQuery EntityQuery;
};
