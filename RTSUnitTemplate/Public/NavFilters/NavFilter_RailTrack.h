// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavFilter_RailTrack.generated.h"

/**
 * Pathfinding for rails (ARailTrack): only the plain walkable area. Building footprints
 * (UNavArea_Obstacle) and the narrow gaps between buildings (UNavArea_BuildingGap0..9) are
 * excluded; cliffs and water have no navmesh at all. EnergyWalls stay open - the train drives
 * through them, so the rail may be laid through them too.
 */
UCLASS()
class RTSUNITTEMPLATE_API UNavFilter_RailTrack : public UNavigationQueryFilter
{
	GENERATED_BODY()

public:
	UNavFilter_RailTrack(const FObjectInitializer& ObjectInitializer);
};
