// Copyright 2026 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

// UUnitStateProcessor: cast time, repair and build progress (split from UnitStateProcessor.cpp, 22.12.2026 - no logic change).

#include "Mass/Signals/UnitStateProcessor.h"
#include "Core/RTSLog.h"
#include "AIController.h"
#include "CanvasTypes.h"
#include "MassSignalSubsystem.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "MassActorSubsystem.h"
#include "MassNavigationSubsystem.h"
#include "Characters/Unit/UnitBase.h" // Include your AUnitBase header
#include "Mass/Signals/MySignals.h" // Include your signal definition header
#include "Characters/Unit/MassUnitBase.h"
#include "Mass/MassUnitVisualFragments.h"
#include "Widgets/UnitBaseHealthBar.h"
#include "MassMovementFragments.h"
#include "MassCommonFragments.h"
#include "Mass/UnitMassTag.h"
#include "Math/Vector2D.h"
#include "MassExecutionContext.h"
#include "MassNavigationFragments.h"
#include "Characters/Unit/BuildingBase.h"
#include "Characters/Unit/ConstructionUnit.h"
#include "Core/RTSFileMeasurement.h"
#include "Components/StaticMeshComponent.h"
#include "Actors/WorkArea.h"
#include "Actors/Waypoint.h"
#include "Actors/EnergyWall.h"
#include "Characters/Unit/WorkingUnitBase.h"
#include "GameModes/ResourceGameMode.h"
#include "System/ResourceVisualManager.h"
#include "GameModes/RTSGameModeBase.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Canvas.h"
#include "Engine/TextureRenderTarget2D.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "NavModifierComponent.h"
#include "Controller/PlayerController/CustomControllerBase.h"
#include "Engine/World.h"
#include "Engine/EngineTypes.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/GameViewportClient.h"
#include "Mass/States/ChaseStateProcessor.h"
#include "Async/Async.h"
#include "NavigationSystem.h"
#include "Mass/Projectile/ProjectileVisualManager.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Characters/Unit/UnitBase.h"
#include "StructUtils/InstancedStruct.h"
#include "Mass/Signals/MySignals.h"
#include "Actors/Projectile.h"
#include "Actors/EffectArea.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "EngineUtils.h"
#include "MassReplicationFragments.h"
#include "Mass/Replication/UnitClientBubbleInfo.h"
#include "Mass/Replication/UnitRegistryReplicator.h"
#include "Mass/Replication/ReplicationSettings.h"
#include "Characters/Unit/PerformanceUnit.h"
#include "Characters/Unit/TransportUnit.h"
#include "Characters/Unit/BuildingBase.h"
#include "Components/CapsuleComponent.h"
#include "Core/CollisionUtils.h"
#include "Core/RTSUnitUtils.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "System/AutoAbilitySubsystem.h"
using namespace RTSUnitUtils;


void UUnitStateProcessor::SyncCastTime(FName SignalName, TArray<FMassEntityHandle>& Entities)
{
	// **Keep initial checks outside AsyncTask if possible and thread-safe**
	if (!EntitySubsystem)
	{
		// Log error - This check itself is generally safe
		return;
	}
    
	TArray<FMassEntityHandle> EntitiesCopy = Entities; 
    
    TWeakObjectPtr<UUnitStateProcessor> WeakThis(this);
	AsyncTask(ENamedThreads::GameThread, [this, WeakThis, SignalName, EntitiesCopy]() mutable // mutable if you modify captures (not needed here)
	{
        // Processor alive, EntitySubsystem present, world not tearing down (CanRunGameThreadTask).
        UWorld* GTWorld = nullptr;
        if (!CanRunGameThreadTask(WeakThis, GTWorld))
        {
        	return;
        }
    
		FMassEntityManager& EntityManager = EntitySubsystem->GetMutableEntityManager();
    
		for (const FMassEntityHandle& Entity : EntitiesCopy) // Iterate the captured copy
		{
			// Check entity validity *on the game thread*
			if (!EntityManager.IsEntityValid(Entity)) 
			{
				continue;
			}
			// 4. Call the target method. This is now safe because:
			//    - We are on the Game Thread.
			//    - We have validated Worker and Worker->ResourcePlace pointers.
			FMassActorFragment* ActorFragPtr = EntityManager.GetFragmentDataPtr<FMassActorFragment>(Entity);
			FMassAIStateFragment* StateFrag =  EntityManager.GetFragmentDataPtr<FMassAIStateFragment>(Entity);

			if (ActorFragPtr)
			{
				AActor* Actor = ActorFragPtr->GetMutable(); 
				if (IsValid(Actor))
				{
					AUnitBase* UnitBase = Cast<AUnitBase>(Actor);
					if (UnitBase )
					{
						UnitBase->UnitControlTimer = StateFrag->StateTimer;

						// Extension path handled via helper when the Mass entity is the ConstructionUnit
							if (AConstructionUnit* Construction = Cast<AConstructionUnit>(UnitBase))
							{
								if (HandleExtensionCastForConstructionUnit(EntityManager, Entity, StateFrag, Construction))
								{
									continue;
								}
							}

						// Allow workers in Build state and non-worker buildings in Casting state to progress build
						if (!UnitBase->IsWorker && (!UnitBase->BuildArea || !DoesEntityHaveTag(EntityManager, Entity, FMassStateCastingTag::StaticStruct())))
						{
							continue;
						}
						
						if (!UnitBase->BuildArea || (!DoesEntityHaveTag(EntityManager, Entity, FMassStateBuildTag::StaticStruct()) && !DoesEntityHaveTag(EntityManager, Entity, FMassStateCastingTag::StaticStruct()))) continue;
						// Worker/building path handled via helper for clean code
						HandleWorkerOrBuildingCastProgress(EntityManager, Entity, StateFrag, UnitBase);
						
					}
				}
			}
		}
	}); 
}


 void UUnitStateProcessor::EndCast(FName SignalName, TArray<FMassEntityHandle>& Entities)
{
	// **Keep initial checks outside AsyncTask if possible and thread-safe**
	if (!EntitySubsystem)
	{
		// Log error - This check itself is generally safe
		return;
	}
    
	TArray<FMassEntityHandle> EntitiesCopy = Entities; 
    
    TWeakObjectPtr<UUnitStateProcessor> WeakThis(this);
	AsyncTask(ENamedThreads::GameThread, [this, WeakThis, SignalName, EntitiesCopy]() mutable // mutable if you modify captures (not needed here)
	{
        // Processor alive, EntitySubsystem present, world not tearing down (CanRunGameThreadTask).
        UWorld* GTWorld = nullptr;
        if (!CanRunGameThreadTask(WeakThis, GTWorld))
        {
        	return;
        }
    
		FMassEntityManager& EntityManager = EntitySubsystem->GetMutableEntityManager();
    
		for (FMassEntityHandle& Entity : EntitiesCopy) // Iterate the captured copy
		{
			// Check entity validity *on the game thread*
			if (!EntityManager.IsEntityValid(Entity)) 
			{
				continue;
			}
			// 4. Call the target method. This is now safe because:
			//    - We are on the Game Thread.
			//    - We have validated Worker and Worker->ResourcePlace pointers.
			FMassActorFragment* ActorFragPtr = EntityManager.GetFragmentDataPtr<FMassActorFragment>(Entity);
			FMassAIStateFragment* StateFrag = EntityManager.GetFragmentDataPtr<FMassAIStateFragment>(Entity);
			if (ActorFragPtr)
			{
				AActor* Actor = ActorFragPtr->GetMutable(); 
				if (IsValid(Actor))
				{
					AUnitBase* UnitBase = Cast<AUnitBase>(Actor);
					if (UnitBase )
					{
									// The ONLY regular way a cast gets finished. If the line is missing,
									// the cast never reached its CastTime.

									if (UnitBase->ActivatedAbilityInstance)
									{
										UnitBase->ActivatedAbilityInstance->HandleCastComplete();
									}
									StateFrag->StateTimer = 0.f;
									UnitBase->UnitControlTimer = 0.f;

									if (UnitBase->BuildArea)
									{
										UnitBase->BuildArea->Workers.Empty();
									}

									// Stop ConstructionUnit pulsation when casting ends
									if (UnitBase->BuildArea && UnitBase->BuildArea->ConstructionUnit)
									{
										if (AConstructionUnit* CU_Stop = Cast<AConstructionUnit>(UnitBase->BuildArea->ConstructionUnit))
										{
											CU_Stop->MulticastPulsateScale(CU_Stop->PulsateMinMultiplier, CU_Stop->PulsateMaxMultiplier, CU_Stop->PulsateTimeMinToMax, false);
										}
									}

									// If this was a non-worker building casting to build an extension, trigger final spawn now
									if (!UnitBase->IsWorker && UnitBase->BuildArea && DoesEntityHaveTag(EntityManager, Entity, FMassStateCastingTag::StaticStruct()))
									{
										if (SignalSubsystem)
										{
											SignalSubsystem->SignalEntity(UnitSignals::SpawnBuildingRequest, Entity);
										}
									}

									SwitchState(StateFrag->PlaceholderSignal, Entity, EntityManager);
					}
				}
			}
		}
	}); 
}


void UUnitStateProcessor::SyncRepairTime(FName SignalName, TArray<FMassEntityHandle>& Entities)
{
	if (!EntitySubsystem)
	{
		return;
	}

	TArray<FMassEntityHandle> EntitiesCopy = Entities;
	TWeakObjectPtr<UUnitStateProcessor> WeakThis(this);
	AsyncTask(ENamedThreads::GameThread, [this, WeakThis, EntitiesCopy]() mutable
	{
		if (!WeakThis.IsValid() || bIsShuttingDown) { return; }
		if (!EntitySubsystem) { return; }
		FMassEntityManager& EntityManager = EntitySubsystem->GetMutableEntityManager();

		for (const FMassEntityHandle& Entity : EntitiesCopy)
		{
			if (!EntityManager.IsEntityValid(Entity)) { continue; }
			FMassActorFragment* ActorFragPtr = EntityManager.GetFragmentDataPtr<FMassActorFragment>(Entity);
			FMassAIStateFragment* StateFrag = EntityManager.GetFragmentDataPtr<FMassAIStateFragment>(Entity);
			if (!ActorFragPtr || !StateFrag) { continue; }

			AUnitBase* UnitBase = Cast<AUnitBase>(ActorFragPtr->GetMutable());
			if (!UnitBase) { continue; }

			// Only workers can repair
			if (!UnitBase->IsWorker) { continue; }

			// Require a valid repair target and not building
			if (UnitBase->BuildArea || !UnitBase->FollowUnit || !UnitBase->CanRepair || !UnitBase->FollowUnit->CanBeRepaired)
			{
				continue;
			}

			AUnitBase* Target = UnitBase->FollowUnit;
			
			FVector Dir = (Target->GetMassActorLocation() - UnitBase->GetMassActorLocation());
			Dir.Z = 0.f;
			float MyRadius = UnitBase->GetCollisionRadiusInDirection(Dir);
			float TargetRadius = Target->GetCollisionRadiusInDirection(-Dir);

			const AWorkingUnitBase* Worker = Cast<AWorkingUnitBase>(UnitBase);
			const float RepairReach = MyRadius + TargetRadius + (Worker ? Worker->RepairDistance : 50.f);
			const float Dist2D = FVector::Dist2D(UnitBase->GetMassActorLocation(), Target->GetMassActorLocation());

			// If out of range while repairing, go back to GoToRepair to re-approach (with hysteresis). Not while the worker
			// stands on its repair slot - see URepairStateProcessor (slots may lie beyond the plain reach).
			const float ExitBuffer = 40.f;
			const FMassWorkerStatsFragment* SlotStats = EntityManager.GetFragmentDataPtr<FMassWorkerStatsFragment>(Entity);
			const FMassAITargetFragment* SlotTarget = EntityManager.GetFragmentDataPtr<FMassAITargetFragment>(Entity);
			const bool bOnSlot = SlotStats && SlotTarget && SlotStats->RepairSlotTarget == SlotTarget->FriendlyTargetEntity
				&& FVector::Dist2D(UnitBase->GetMassActorLocation(), SlotStats->RepairSlot) <= 100.f;
			if (Dist2D > (RepairReach + ExitBuffer) && !bOnSlot)
			{
				FMassEntityHandle MutableEntity = Entity;
				SwitchState(UnitSignals::GoToRepair, MutableEntity, EntityManager);
				continue;
			}

			// Compute CastTime and progress from target health
			const float RepairRate = FMath::Max((Worker ? Worker->RepairHealth : 10.f), 0.001f);
			if (Target->Attributes)
			{
				const float MaxHP = Target->Attributes->GetMaxHealth();
				if (MaxHP > 0.f)
				{
					UnitBase->CastTime = MaxHP / RepairRate;
					if (FMassCombatStatsFragment* StatsFrag = EntityManager.GetFragmentDataPtr<FMassCombatStatsFragment>(Entity))
					{
						StatsFrag->CastTime = UnitBase->CastTime;
					}
				}
				const float CurrHPNow = Target->Attributes->GetHealth();
				const float Elapsed = CurrHPNow / RepairRate;
				UnitBase->UnitControlTimer = Elapsed;
				StateFrag->StateTimer = Elapsed;
			}

			// Apply heal once per second
			static TMap<AUnitBase*, float> LastRepairTick;
			const float Now = World ? World->GetTimeSeconds() : 0.f;
			float& LastTick = LastRepairTick.FindOrAdd(UnitBase);
			if (World && (Now - LastTick) >= 1.0f)
			{
				LastTick = Now;
				if (Target->Attributes)
				{
					const float MaxHP = Target->Attributes->GetMaxHealth();
					const float CurrHP = Target->Attributes->GetHealth();
					const float HealAmt = Worker ? Worker->RepairHealth : 10.f;
					const float NewHP = FMath::Clamp(CurrHP + HealAmt, 0.f, MaxHP);
					Target->SetHealth(NewHP);
				}
			}

			// If target fully repaired: clear follow and return to Idle
			if (!Target->Attributes || Target->Attributes->GetHealth() >= Target->Attributes->GetMaxHealth())
			{
				UnitBase->FollowUnit = nullptr;
				FMassEntityHandle MutableEntity = Entity;
				SwitchState(UnitSignals::GoToBase, MutableEntity, EntityManager);
				continue;
			}
		}
	});
}


// === Extracted helper: handles casting/build progress for ConstructionUnit path ===
bool UUnitStateProcessor::HandleExtensionCastForConstructionUnit(FMassEntityManager& EntityManager, const FMassEntityHandle& Entity, FMassAIStateFragment* StateFrag, AConstructionUnit* Construction)
{
	if (!Construction || !StateFrag)
	{
		return false; // not handled
	}
	AWorkArea* WA = Construction->BuildArea ? Construction->BuildArea : Construction->WorkArea;
	float BuildTimeLimit = WA ? WA->BuildTime : Construction->CastTime;

	// For construction units, we always skip the worker path regardless
	if (!WA && BuildTimeLimit <= 0.f)
	{
		return true; // handled (skip worker path)
	}

	// Ensure visibility while construction is active
	Construction->OpenHealthWidget = true;
	Construction->bShowLevelOnly = false;

	// Keep timers in sync with WA if present
	if (WA)
	{
		if (WA->CurrentBuildTime > Construction->UnitControlTimer)
		{
			StateFrag->StateTimer = WA->CurrentBuildTime;
			Construction->UnitControlTimer = WA->CurrentBuildTime;
		}
		else
		{
			WA->CurrentBuildTime = Construction->UnitControlTimer;
		}
	}

	// Drone Behavior Stage 6 (Despawn) trigger
	if (Construction->DroneBehavior)
	{
		const float Remaining = BuildTimeLimit - Construction->UnitControlTimer;
		if (Construction->Rep_DroneStage < 5 && BuildTimeLimit > 0.f && (Construction->UnitControlTimer > BuildTimeLimit * 0.9f || Remaining < 2.0f)) // 10% before end or 2s before end
		{
			Construction->Rep_DroneStage = 5;
			Construction->ForceNetUpdate();
		}
	}
	// If CU died, hide and lock out respawn
	if (Construction->Attributes)
	{
		if (Construction->Attributes->GetHealth() <= 0.f)
		{
			Construction->SetHidden(true);
			if (WA)
			{
				WA->bConstructionUnitSpawned = true;
			}
			return true; // handled
		}
	}
	// Health/shield growth based on progress
	const float Progress = FMath::Clamp(Construction->UnitControlTimer / FMath::Max(0.001f, BuildTimeLimit), 0.f, 1.f);
	if (Construction->Attributes)
	{
		const float MaxHP = Construction->Attributes->GetMaxHealth();
		const float MaxShield = Construction->Attributes->GetMaxShield();
		// FIRST sync (LastAppliedBuildProgress <= 0): SET health/shield to the progress fraction so a CU that
		// spawned at FULL health (the target building's DefaultAttributeEffect) drops to the correct low start
		// value instead of the additive ramp seeing full health and adding nothing. AFTER that use the ADDITIVE
		// step so damage taken during construction is preserved.
		const float PreviousProgress = WA ? WA->LastAppliedBuildProgress : 0.f;

		// MEASUREMENT (stays until cancelled) -> Saved/Bauprozess.csv
		//
		// User finding from 24.09.2026: in SHIPPING the ConstructionUnit always shows FULL health,
		// not in the Dev build. It cannot be measured there via the log (UE_LOG is compiled out
		// in Shipping, see AstraHelix.Target.cs), hence via FFileHelper.
		//
		// The line separates three cases: does this calculation run at all in Shipping; does it compute
		// with other values; or does it compute correctly and only the DISPLAY stays full.
		// MEASUREMENT COMMENTED OUT (24.09.2026, user request) - to re-enable, uncomment the
		// following lines. They write to Saved/*.csv and are the only measurement that
		// survives the Shipping build (UE_LOG is compiled out there).
//		RTSFileMeasurement::Schreibe(TEXT("Bauprozess.csv"), FString::Printf(
//			TEXT("Extension;%s;Timer=%.2f;Limit=%.2f;Progress=%.3f;Vorher=%.3f;MaxHP=%.1f;HP_vor=%.1f"),
//			*Construction->GetName(), Construction->UnitControlTimer, BuildTimeLimit,
//			Progress, PreviousProgress, MaxHP, Construction->Attributes->GetHealth()));

		if (PreviousProgress <= 0.f)
		{
			Construction->ApplySpawnHealthFraction(FMath::Max(Progress, 0.05f), FMath::Max(Progress, 0.05f));
			Construction->UpdateWidget();
			// MEASUREMENT COMMENTED OUT (24.09.2026, user request) - to re-enable, uncomment the
			// following lines. They write to Saved/*.csv and are the only measurement that
			// survives the Shipping build (UE_LOG is compiled out there).
//			RTSFileMeasurement::Schreibe(TEXT("Bauprozess.csv"), FString::Printf(
//				TEXT("Extension_ERST;%s;gesetzt=%.1f;HP_nach=%.1f"),
//				*Construction->GetName(), MaxHP * FMath::Max(Progress, 0.05f),
//				Construction->Attributes->GetHealth()));
			if (WA) { WA->LastAppliedBuildProgress = FMath::Max(Progress, 0.05f); }
		}
		else
		{
			const float StepProgress = FMath::Max(0.f, Progress - PreviousProgress);
			if (StepProgress > 0.f || Construction->Attributes->GetHealth() > MaxHP * FMath::Max(Progress, 0.05f) + 1.f)
			{
				// Capped at the build progress - see the worker path in HandleWorkerOrBuildingCastProgress.
				const float Cap = FMath::Max(Progress, 0.05f);
				const float NewHealth = FMath::Min(FMath::Clamp(Construction->Attributes->GetHealth() + MaxHP * StepProgress, 0.f, MaxHP), MaxHP * Cap);
				const float NewShield = FMath::Min(FMath::Clamp(Construction->Attributes->GetShield() + MaxShield * StepProgress, 0.f, MaxShield), MaxShield * Cap);
				Construction->ApplySpawnHealthFraction(
					MaxHP > KINDA_SMALL_NUMBER ? NewHealth / MaxHP : -1.f,
					MaxShield > KINDA_SMALL_NUMBER ? NewShield / MaxShield : 0.f);
				Construction->UpdateWidget();
				// MEASUREMENT COMMENTED OUT (24.09.2026, user request) - to re-enable, uncomment the
				// following lines. They write to Saved/*.csv and are the only measurement that
				// survives the Shipping build (UE_LOG is compiled out there).
//				RTSFileMeasurement::Schreibe(TEXT("Bauprozess.csv"), FString::Printf(
//					TEXT("Extension_SCHRITT;%s;Schritt=%.3f;HP_nach=%.1f"),
//					*Construction->GetName(), StepProgress, Construction->Attributes->GetHealth()));
				if (WA) { WA->LastAppliedBuildProgress = Progress; }
			}
		}
	}
	return true; // handled
}

// === Extracted helper: worker/building path to progress build and manage optional construction site ===
void UUnitStateProcessor::HandleWorkerOrBuildingCastProgress(FMassEntityManager& EntityManager, const FMassEntityHandle& Entity, FMassAIStateFragment* StateFrag, AUnitBase* UnitBase)
{
	if (!UnitBase || !StateFrag) return;

	if (!UnitBase->BuildArea || (!UnitBase->BuildArea->AllowAddingWorkers && UnitBase->BuildArea->Origin != UnitBase))
	{
		if (DoesEntityHaveTag(EntityManager, Entity, FMassStateRunTag::StaticStruct()))
		{
			return;
		}
		UnitBase->SwitchEntityTag(FMassStateGoToBaseTag::StaticStruct());
		return;
	}

	//if (UnitBase->BuildArea->IsExtensionArea && UnitBase->BuildArea->Origin == UnitBase)
	//{
		// For extension areas, the Origin building does NOT progress the build itself.
		// The spawned ConstructionUnit handles the build progress via HandleExtensionCastForConstructionUnit.
		// We only need to keep the Origin's state timer at 0 so it doesn't interfere with future actions (like building workers).
		//StateFrag->StateTimer = 0.f;
		//UnitBase->UnitControlTimer = 0.f;
		//return;
	//}

	// Ensure worker is registered in the WorkArea while building
	if (AWorkingUnitBase* Worker = Cast<AWorkingUnitBase>(UnitBase))
	{
		if (Worker->BuildArea && Worker->IsWorker)
		{
			// Check capacity to prevent overcrowding
			if (Worker->BuildArea->Workers.Num() >= Worker->BuildArea->MaxWorkerCount && !Worker->BuildArea->Workers.Contains(Worker))
			{
				FMassEntityHandle MutableEntity = Entity;
				SwitchState(UnitSignals::GoToBase, MutableEntity, EntityManager);
				Worker->BuildArea = nullptr;
				return;
			}
			Worker->BuildArea->AddWorkerToArray(Worker);
		}
	}
	// If more than one worker is currently building at this area (clamped by MaxWorkerCount),
	// increase this worker's build timer additively by 0.5x per second using stored DeltaTime.
	if (UnitBase->BuildArea && !UnitBase->BuildArea->IsExtensionArea)
	{
		// Allies: only workers that are actually building count for the speed bonus. Workers are added to
		// the list when ordered (reserve early), so a dozer still driving to the site sped it up already.
		int32 BuildingWorkers = 0;
		for (AWorkingUnitBase* W : UnitBase->BuildArea->Workers) { if (IsValid(W) && W->GetUnitState() == UnitData::Build) ++BuildingWorkers; }
		const int32 MaxAllowed = UnitBase->BuildArea->MaxWorkerCount > 0 ? UnitBase->BuildArea->MaxWorkerCount : UnitBase->BuildArea->Workers.Num();
		const int32 EffectiveWorkers = FMath::Min(BuildingWorkers, MaxAllowed);
		if (EffectiveWorkers > 1)
		{
			StateFrag->StateTimer += 0.5f * StateFrag->DeltaTime*(EffectiveWorkers-1.f);
			UnitBase->UnitControlTimer = StateFrag->StateTimer;
		}
	}
	if (UnitBase->BuildArea->CurrentBuildTime > UnitBase->UnitControlTimer && !UnitBase->BuildArea->IsExtensionArea)
	{
		StateFrag->StateTimer = UnitBase->BuildArea->CurrentBuildTime;
		UnitBase->UnitControlTimer = UnitBase->BuildArea->CurrentBuildTime;
	}
	else if (!UnitBase->BuildArea->IsExtensionArea)
	{
		UnitBase->BuildArea->CurrentBuildTime = UnitBase->UnitControlTimer;
	}

	// Construction site handling (optional)
	if (UnitBase->BuildArea && UnitBase->BuildArea->ConstructionUnitClass && !UnitBase->BuildArea->IsExtensionArea)
	{
		const float Progress = FMath::Clamp(UnitBase->UnitControlTimer / UnitBase->BuildArea->BuildTime, 0.f, 1.f);
		// Early safeguard: if a construction unit exists but is dead, hide and prevent any respawn
		if (UnitBase->BuildArea->ConstructionUnit && UnitBase->BuildArea->ConstructionUnit->Attributes)
		{
			const float CurrHP = UnitBase->BuildArea->ConstructionUnit->Attributes->GetHealth();
			if (CurrHP <= 0.f)
			{
				UnitBase->BuildArea->ConstructionUnit->SetHidden(true);
				UnitBase->BuildArea->bConstructionUnitSpawned = true; // lock out respawn
				return;
			}
		}
		// spawn at 5-10% only once
		if (!UnitBase->BuildArea->ConstructionUnit && !UnitBase->BuildArea->bConstructionUnitSpawned && Progress >= 0.05f && Progress <= 0.10f)
		{
			// Allies: the spawn code moved to AWorkArea::SpawnConstructionUnit, unchanged, so the
			// placement path (bSpawnConstructionUnitOnPlacement) runs the same code.
			UnitBase->BuildArea->SpawnConstructionUnit(UnitBase, Progress);
		}
		// Drone Stage 5 Trigger for normal builds
		if (UnitBase->BuildArea->ConstructionUnit)
		{
			if (AConstructionUnit* CU_Drone = Cast<AConstructionUnit>(UnitBase->BuildArea->ConstructionUnit))
			{
				if (CU_Drone->DroneBehavior && CU_Drone->Rep_DroneStage < 5)
				{
					const float BuildTimeLimit = UnitBase->BuildArea->BuildTime;
					const float Remaining = BuildTimeLimit - UnitBase->UnitControlTimer;
					if (UnitBase->UnitControlTimer > BuildTimeLimit * 0.9f || Remaining < 2.0f)
					{
						CU_Drone->Rep_DroneStage = 5;
						CU_Drone->ForceNetUpdate();
					}
				}
			}
		}

		// Update health and shield over time additively based on progress delta
		if (UnitBase->BuildArea->ConstructionUnit && UnitBase->BuildArea->ConstructionUnit->Attributes)
		{
			const float MaxHP = UnitBase->BuildArea->ConstructionUnit->Attributes->GetMaxHealth();
			const float MaxShield = UnitBase->BuildArea->ConstructionUnit->Attributes->GetMaxShield();
			float PreviousProgress = UnitBase->BuildArea->LastAppliedBuildProgress;
			const float CurrentHealth = UnitBase->BuildArea->ConstructionUnit->Attributes->GetHealth();
			const float CurrentShield = UnitBase->BuildArea->ConstructionUnit->Attributes->GetShield();
			if (CurrentHealth <= 0.f)
			{
				UnitBase->BuildArea->ConstructionUnit->SetHidden(true);
				UnitBase->BuildArea->bConstructionUnitSpawned = true;
				return;
			}
			if (PreviousProgress <= 0.f && MaxHP > KINDA_SMALL_NUMBER)
			{
				PreviousProgress = FMath::Clamp(CurrentHealth / MaxHP, 0.f, 1.f);
			}
			const float StepProgress = FMath::Max(0.f, Progress - PreviousProgress);
			if (StepProgress > 0.f || CurrentHealth > MaxHP * FMath::Max(Progress, 0.05f) + 1.f)
			{
				// Never above the build progress: something refills a fresh site (the team's attribute-tree
				// Stamina point right after spawn, regeneration, an attribute re-init) and the additive step then
				// kept it at FULL health (12.11.2026). The cap only limits upwards - damage taken stays.
				const float Cap = FMath::Max(Progress, 0.05f);
				const float StepHealth = MaxHP * StepProgress;
				const float NewHealth = FMath::Min(FMath::Clamp(CurrentHealth + StepHealth, 0.f, MaxHP), MaxHP * Cap);
				const float StepShield = MaxShield * StepProgress;
				const float NewShield = FMath::Min(FMath::Clamp(CurrentShield + StepShield, 0.f, MaxShield), MaxShield * Cap);
				// As a fraction, so a step that lands before the Mass binding is re-applied after its reset.
				UnitBase->BuildArea->ConstructionUnit->ApplySpawnHealthFraction(
					MaxHP > KINDA_SMALL_NUMBER ? NewHealth / MaxHP : -1.f,
					MaxShield > KINDA_SMALL_NUMBER ? NewShield / MaxShield : 0.f);
				UnitBase->BuildArea->ConstructionUnit->OpenHealthWidget = true;
				UnitBase->BuildArea->ConstructionUnit->bShowLevelOnly = false;
				UnitBase->BuildArea->ConstructionUnit->UpdateWidget();
				UnitBase->BuildArea->LastAppliedBuildProgress = Progress;
			}
		}
	}
}
