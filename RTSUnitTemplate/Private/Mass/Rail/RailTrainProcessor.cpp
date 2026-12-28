// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

#include "Mass/Rail/RailTrainProcessor.h"
#include "Actors/RailTrack.h"
#include "Characters/Unit/UnitBase.h"
#include "Mass/MassActorBindingComponent.h"
#include "MassExecutionContext.h"
#include "MassEntityManager.h"
#include "MassCommonFragments.h"
#include "MassActorSubsystem.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CsvProfiler.h"

URailTrainProcessor::URailTrainProcessor()
{
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::All);
	ProcessingPhase = EMassProcessingPhase::PostPhysics;
	// Last word on the pose of a car: after the actor sync (which turns units towards targets and
	// sets the ground height) and after the hover processor.
	ExecutionOrder.ExecuteAfter.Add(TEXT("ActorTransformSyncProcessor"));
	ExecutionOrder.ExecuteAfter.Add(TEXT("MassUnitHoverProcessor"));
	bAutoRegisterWithProcessingPhases = true;
	// Reads and moves actors (train cars) and runs the train logic against other units.
	bRequiresGameThreadExecution = true;
}

void URailTrainProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	EntityQuery.Initialize(EntityManager);
	EntityQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadWrite);
	EntityQuery.AddRequirement<FMassActorFragment>(EMassFragmentAccess::ReadWrite);
	EntityQuery.AddTagRequirement<FMassRailCarTag>(EMassFragmentPresence::All);
	EntityQuery.RegisterWithProcessor(*this);
}

void URailTrainProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	CSV_SCOPED_TIMING_STAT_EXCLUSIVE(URailTrainProcessor);

	UWorld* World = Context.GetWorld();
	if (!World)
	{
		return;
	}
	const bool bClient = World->IsNetMode(NM_Client);
	const float DeltaTime = Context.GetDeltaTimeSeconds();

	struct FCarSlot
	{
		ARailTrack* Track = nullptr;
		int32 Index = 0;
	};
	TMap<const AActor*, FCarSlot> Slots;

	for (TActorIterator<ARailTrack> It(World); It; ++It)
	{
		ARailTrack* Track = *It;
		if (!IsValid(Track) || Track->GetTrackLength() <= 0.f)
		{
			continue;
		}
		if (bClient)
		{
			Track->ClientTickTrain(DeltaTime);
		}
		else
		{
			Track->ServerTickTrain(DeltaTime);
		}

		for (int32 i = 0; i < Track->TrainCars.Num(); ++i)
		{
			AUnitBase* Car = Track->TrainCars[i];
			if (!IsValid(Car) || Car->GetUnitState() == UnitData::Dead)
			{
				continue;
			}
			Slots.Add(Car, { Track, i });

			// A new car: tag its entity and switch off what would push it off the rail. The entity
			// exists a few frames after the actor - retried every frame until then.
			if (!Track->ConfiguredCars.Contains(Car) && Car->MassActorBindingComponent)
			{
				const FMassEntityHandle Entity = Car->MassActorBindingComponent->GetEntityHandle();
				if (EntityManager.IsEntityValid(Entity))
				{
					Context.Defer().AddTag<FMassRailCarTag>(Entity);
					Car->ApplyStopXYMovementTag(true);
					Car->AddStopSeparationTagToEntity();
					Car->SetUnitAvoidanceEnabled(false);
					Car->EnableDynamicObstacle(false);
					Track->ConfiguredCars.Add(Car);
					UE_LOG(LogTemp, Log, TEXT("[Rail] %s is on the rail (car %d, entity tagged)"), *Car->GetName(), i);
				}
			}
		}
	}

	EntityQuery.ForEachEntityChunk(Context, [&Slots](FMassExecutionContext& ChunkContext)
	{
		const TArrayView<FTransformFragment> Transforms = ChunkContext.GetMutableFragmentView<FTransformFragment>();
		const TArrayView<FMassActorFragment> Actors = ChunkContext.GetMutableFragmentView<FMassActorFragment>();
		for (int32 i = 0; i < ChunkContext.GetNumEntities(); ++i)
		{
			AActor* Actor = Actors[i].GetMutable();
			const FCarSlot* Slot = Actor ? Slots.Find(Actor) : nullptr;
			if (!Slot)
			{
				// No longer part of a train (dead, or the train is gone).
				ChunkContext.Defer().RemoveTag<FMassRailCarTag>(ChunkContext.GetEntity(i));
				continue;
			}

			FVector Location;
			FVector Direction;
			if (!Slot->Track->SampleTrack(Slot->Track->GetCarDistance(Slot->Index), Location, Direction))
			{
				continue;
			}
			const AUnitBase* Car = static_cast<const AUnitBase*>(Actor);
			Location.Z += Slot->Track->GetCarHeight(Car);
			const FRotator Rotation(0.f, Direction.Rotation().Yaw, 0.f);

			FTransform& Transform = Transforms[i].GetMutableTransform();
			Transform.SetLocation(Location);
			Transform.SetRotation(Rotation.Quaternion());
			Actor->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
		}
	});
}
