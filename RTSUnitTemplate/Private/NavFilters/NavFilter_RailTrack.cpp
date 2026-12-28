// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

#include "NavFilters/NavFilter_RailTrack.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "NavAreas/NavArea_BuildingGap.h"

UNavFilter_RailTrack::UNavFilter_RailTrack(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Every area class has its own identifier: a derived area is not covered by its parent's line.
	const TArray<UClass*> Excluded = {
		UNavArea_Obstacle::StaticClass(),
		UNavArea_BuildingGap0::StaticClass(), UNavArea_BuildingGap1::StaticClass(),
		UNavArea_BuildingGap2::StaticClass(), UNavArea_BuildingGap3::StaticClass(),
		UNavArea_BuildingGap4::StaticClass(), UNavArea_BuildingGap5::StaticClass(),
		UNavArea_BuildingGap6::StaticClass(), UNavArea_BuildingGap7::StaticClass(),
		UNavArea_BuildingGap8::StaticClass(), UNavArea_BuildingGap9::StaticClass(),
	};
	for (UClass* AreaClass : Excluded)
	{
		FNavigationFilterArea Area;
		Area.AreaClass = AreaClass;
		Area.bIsExcluded = true;
		Areas.Add(Area);
	}
}
