// Copyright 2023 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

#include "Actors/WorkArea.h"
#include "Core/RTSLog.h"

#include "Characters/Unit/BuildingBase.h"
#include "Mass/MassUnitVisualFragments.h"
#include "EngineUtils.h"   // TActorIterator (AbandonIfUnclaimed: find a worker still walking here)
#include "Controller/PlayerController/ControllerBase.h"   // bIsAi / SelectableTeamId (AI-only orphan cleanup)
#include "Core/WorkerData.h"
#include "Characters/Unit/UnitBase.h"
#include "Components/CapsuleComponent.h"
#include "GameModes/ResourceGameMode.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Characters/Unit/WorkingUnitBase.h"
#include "Mass/Signals/MySignals.h"   // UnitSignals::Idle / GoToResourceExtraction (ReserveMiningSlotOrReassign follow-up)
#include "Engine/Texture.h"
#include "Actors/FogActor.h"   // IsWorldPositionRevealed (fog gate for planned build sites)
#include "Controller/PlayerController/CustomControllerBase.h"   // AlliedTeamsMask
// Allies: placement rules (FindPlacementBlocker, fog checks, site nav obstacle)
#include "Characters/Unit/ConstructionUnit.h"
#include "Mass/MassActorBindingComponent.h"
#include "System/PlayerTeamSubsystem.h"
#include "Core/CollisionUtils.h"
#include "Engine/OverlapResult.h"
#include "Components/BoxComponent.h"
#include "NavModifierComponent.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "NavigationSystem.h"
#include "GAS/AttributeSetBase.h"
// Allies: SpawnConstructionUnit (moved here from UUnitStateProcessor)
#include "GameModes/RTSGameModeBase.h"
#include "Characters/Unit/MassUnitBase.h"
#include "AbilitySystemComponent.h"
#include "Components/InstancedStaticMeshComponent.h"

// Sets default values
AWorkArea::AWorkArea()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	/*
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	*/
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot); // Set it as the root component
	
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(SceneRoot);
	//SetRootComponent(Mesh);
	
	// Set collision enabled 
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly); // Query Only (No Physics Collision)
	Mesh->SetCollisionObjectType(ECC_WorldStatic); // Object Type: WorldStatic
	Mesh->SetGenerateOverlapEvents(true);

	// Set collision responses
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block); // Visibility: Block
	Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Overlap); // Camera: Overlap
	Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Overlap); // WorldStatic: Overlap
	Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap); // WorldDynamic: Overlap
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap); // Pawn: Overlap
	Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Overlap); // PhysicsBody: Overlap
	Mesh->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Overlap); // Vehicle: Overlap
	Mesh->SetCollisionResponseToChannel(ECC_Destructible, ECR_Overlap); // Destructible: Overlap



	
	TriggerCapsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("TriggerCapsule"));
	TriggerCapsule->SetupAttachment(SceneRoot);
	TriggerCapsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TriggerCapsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerCapsule->InitCapsuleSize(100.f, 100.0f);

	//SceneRoot->SetVisibility(false, true);
	
	//if (HasAuthority())
	//{
		bReplicates = true;
		//bAlwaysRelevant = true;
		//SetReplicateMovement(true);
	//}

	Mesh->SetIsReplicated(false); // was false
	MaxAvailableResourceAmount = AvailableResourceAmount;
	ShrinkResource = true;
}

// Called when the game starts or when spawned
void AWorkArea::BeginPlay()
{
	Super::BeginPlay();
	if (const UWorld* W = GetWorld())
	{
		DiagBirthTime = W->GetTimeSeconds();
	}
	// A growing place keeps the full amount its spawner gave it - it may start empty (AResourceGameMode spawns
	// the procedural places before the world's BeginPlay, so this runs after that).
	if (!bRegrows)
	{
		MaxAvailableResourceAmount = AvailableResourceAmount;
	}
	OriginalActorScale = GetActorScale3D();
	SetReplicateMovement(false);

	// Areas placed in the level carry their own value and get none from the player's placement
	// (SpawnWorkAreaReplicated) - an empty ConstructionUnitClass therefore takes the Blueprint's,
	// otherwise the handover fails (bConstructionUnitBuildsAlone) and the worker keeps building itself.
	if (HasAuthority() && !ConstructionUnitClass)
	{
		if (const AWorkArea* Default = GetClass()->GetDefaultObject<AWorkArea>())
		{
			ConstructionUnitClass = Default->ConstructionUnitClass;
		}
	}

	// Spawn hidden and let the FIRST TICK decide - deliberately not here.
	//
	// Build areas are created with a plain SpawnActor, so BeginPlay runs INSIDE the spawn call and
	// TeamId is only assigned on the line after it (AWorkingUnitBase::SpawnWorkAreaReplicated).
	// Evaluating here therefore reads TeamId 0, judges the area neutral, reveals it - and the fog
	// only caught up on the next tick. That was the one frame the enemy's build site flashed
	// through the fog. Starting hidden and letting the first tick answer costs an own area a single
	// frame of invisibility, which nobody can see.
	if (Type == WorkAreaData::BuildArea || Type == WorkAreaData::Base)
	{
		ApplyFogHidden(true);
		FogCheckTimer = FogCheckInterval;   // first Tick evaluates instead of waiting an interval
	}
	if (HasAuthority())
	{
		InitWorkerOverflowTimer();

		// A build area nobody ever claims must not sit on the map forever - it blocks placement for
		// everyone (a stray BroodHive area even ended up on an enemy DataCenter). After the timeout it
		// is removed and, if it had already been paid for, refunded.
		if (Type == WorkAreaData::BuildArea && AbandonTimeoutSeconds > 0.f)
		{
			GetWorld()->GetTimerManager().SetTimer(
				AbandonTimerHandle, this, &AWorkArea::AbandonIfUnclaimed, AbandonTimeoutSeconds, false);
		}

		// Recurring orphan check for AI-owned areas. The AI ownership test lives inside the callback, not
		// here: a build area can spawn before the controllers are up, and asking too early would answer
		// "not AI" for every area and silently disable the whole thing.
		if (Type == WorkAreaData::BuildArea && AiOrphanTimeoutSeconds > 0.f && AiOrphanCheckInterval > 0.f)
		{
			GetWorld()->GetTimerManager().SetTimer(
				AiOrphanTimerHandle, this, &AWorkArea::TickAiOrphanCheck, AiOrphanCheckInterval, true);
		}
	}
}

bool AWorkArea::IsOwnedByAiTeam() const
{
	const UWorld* World = GetWorld();
	if (!World) return false;

	// A team can carry MORE than one controller - the AI test level spectates team 2 with a human
	// camera controller while an RLAgent plays it. Returning the first match answered "player" for an
	// AI team, which silently disabled the orphan cleanup below for exactly that team. The team counts
	// as AI if ANY of its controllers is one.
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (const AControllerBase* PC = Cast<AControllerBase>(It->Get()))
		{
			if (PC->SelectableTeamId == TeamId && PC->bIsAi)
			{
				return true;
			}
		}
	}
	return false;
}

void AWorkArea::TickAiOrphanCheck()
{
	if (!HasAuthority()) return;
	if (Type != WorkAreaData::BuildArea) return;
	if (!IsOwnedByAiTeam()) return;   // the human player manages their own areas

	// Cheap claims first. Note that StartedBuilding is deliberately NOT one of them: an area whose
	// builder died mid-build keeps StartedBuilding=true forever and is precisely what has to go.
	// Allies: a site spawned at placement that nobody has built on yet is no claim - otherwise an AI that
	// places a building and never sends a worker leaves a 0 % site forever (bSpawnConstructionUnitOnPlacement).
	const bool bUntouchedSite = IsUntouchedPlacementSite();
	if ((ConstructionUnit && !bUntouchedSite) || Building || bFinalBuildingSpawned || Workers.Num() > 0)
	{
		AiOrphanElapsed = 0.f;
		bAiOrphanWasClaimed = true;
		return;
	}

	// StartedBuilding/bConstructionUnitSpawned survive the death of the builder, so they are proof that
	// this area WAS claimed once - not proof that it still is. They only pick the timeout, never skip it.
	if (StartedBuilding || (bConstructionUnitSpawned && !bUntouchedSite))
	{
		bAiOrphanWasClaimed = true;
	}

	// A unit still walking here counts as a claim - it carries the area as its BuildArea and shows up in
	// none of the fields above. Skipping this check is what made the one-shot abandon timer delete areas
	// whose builder was merely on the way, cutting the Xeno base from ~14-22 buildings down to 5-7.
	for (TActorIterator<AUnitBase> It(GetWorld()); It; ++It)
	{
		const AUnitBase* Unit = *It;
		if (IsValid(Unit) && Unit->BuildArea == this)
		{
			AiOrphanElapsed = 0.f;
			bAiOrphanWasClaimed = true;
			return;
		}
	}

	AiOrphanElapsed += AiOrphanCheckInterval;

	// Nobody is on this area, so it must not keep claiming to be spoken for: GetClosestBuildPlaces filters
	// out everything with PlannedBuilding=true, which means a flag left over from a builder that never
	// arrived hides the area from every future worker. Clearing it gives the area one honest chance to be
	// picked up again before the timeout below removes it.
	if (PlannedBuilding && !StartedBuilding)
	{
		PlannedBuilding = false;
	}

	// An area that was claimed and lost its builder is dead and goes on the short timeout. One that was
	// never claimed at all may simply be queued behind a busy worker, so it gets the long grace period.
	const float Timeout = bAiOrphanWasClaimed ? AiOrphanTimeoutSeconds : AiUnclaimedTimeoutSeconds;
	if (Timeout <= 0.f || AiOrphanElapsed < Timeout) return;

	// Only refund what was actually taken - the cost is charged when a worker STARTS building.
	if (IsPaid)
	{
		if (AResourceGameMode* ResourceGameMode = Cast<AResourceGameMode>(GetWorld()->GetAuthGameMode()))
		{
			ResourceGameMode->ModifyResource(EResourceType::Primary,   TeamId, ConstructionCost.PrimaryCost);
			ResourceGameMode->ModifyResource(EResourceType::Secondary, TeamId, ConstructionCost.SecondaryCost);
			ResourceGameMode->ModifyResource(EResourceType::Tertiary,  TeamId, ConstructionCost.TertiaryCost);
			ResourceGameMode->ModifyResource(EResourceType::Rare,      TeamId, ConstructionCost.RareCost);
			ResourceGameMode->ModifyResource(EResourceType::Epic,      TeamId, ConstructionCost.EpicCost);
			ResourceGameMode->ModifyResource(EResourceType::Legendary, TeamId, ConstructionCost.LegendaryCost);
		}
	}


	// The worker was consumed for this area - if construction aborts, the team gets it
	// back. Otherwise every discarded build order permanently costs a worker.
	RespawnConsumedWorker();

	// Allies: an area does not remove its site on its own - take the untouched placement site with it.
	if (bUntouchedSite && IsValid(ConstructionUnit))
	{
		ConstructionUnit->Destroy();
		ConstructionUnit = nullptr;
	}

	GetWorld()->GetTimerManager().ClearTimer(AiOrphanTimerHandle);
	Destroy();
}

void AWorkArea::AbandonIfUnclaimed()
{
	if (!HasAuthority()) return;

	// Claimed in any way? Then leave it alone: a worker started, the ConstructionUnit spawned, or the
	// finished building already exists.
	// Allies: an untouched placement site (bSpawnConstructionUnitOnPlacement) is no claim, as in TickAiOrphanCheck.
	const bool bUntouchedSite = IsUntouchedPlacementSite();
	if (StartedBuilding || ((bConstructionUnitSpawned || ConstructionUnit) && !bUntouchedSite) || Building || Workers.Num() > 0)
	{
		return;
	}

	// A worker still WALKING here counts as assigned - it appears in none of the fields above, it only
	// carries this area as its BuildArea. Without this check the timer deleted areas whose builder was
	// simply still on the way; measured, it wiped CarapacePod/LarvalPod/BroodHive/Bunker areas
	// repeatedly and cut the Xeno base from ~14-22 buildings down to 5-7. The defense push (+2800)
	// made it worst for defense areas, which have the longest walk.
	for (TActorIterator<AUnitBase> It(GetWorld()); It; ++It)
	{
		AUnitBase* Unit = *It;
		if (IsValid(Unit) && Unit->BuildArea == this)
		{
			return;
		}
	}

	// Only refund what was actually taken - the cost is charged when a worker STARTS building, so an
	// area that never got that far was never paid for.
	if (IsPaid)
	{
		if (AResourceGameMode* ResourceGameMode = Cast<AResourceGameMode>(GetWorld()->GetAuthGameMode()))
		{
			ResourceGameMode->ModifyResource(EResourceType::Primary,   TeamId, ConstructionCost.PrimaryCost);
			ResourceGameMode->ModifyResource(EResourceType::Secondary, TeamId, ConstructionCost.SecondaryCost);
			ResourceGameMode->ModifyResource(EResourceType::Tertiary,  TeamId, ConstructionCost.TertiaryCost);
			ResourceGameMode->ModifyResource(EResourceType::Rare,      TeamId, ConstructionCost.RareCost);
			ResourceGameMode->ModifyResource(EResourceType::Epic,      TeamId, ConstructionCost.EpicCost);
			ResourceGameMode->ModifyResource(EResourceType::Legendary, TeamId, ConstructionCost.LegendaryCost);
		}
	}


	// The worker was consumed for this area - if construction aborts, the team gets it
	// back. Otherwise every discarded build order permanently costs a worker.
	RespawnConsumedWorker();

	// Allies: take the untouched placement site with it (see TickAiOrphanCheck).
	if (bUntouchedSite && IsValid(ConstructionUnit))
	{
		ConstructionUnit->Destroy();
		ConstructionUnit = nullptr;
	}

	Destroy();
}

void AWorkArea::InitWorkerOverflowTimer()
{
	if (Type == WorkAreaData::BuildArea && WorkerReturnDelay > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(
			OverflowWorkersTimerHandle,
			this,
			&AWorkArea::OnOverflowTimer,
			WorkerReturnDelay,
			true // loop
		);
		return;
	}

	// Resource deposits need the same tick, for the stale-entry purge at the top of OnOverflowTimer rather
	// than for overflow. This timer used to be build-areas-only, which is precisely why deposits were the
	// places that accumulated phantom workers and kept reporting "1/3" with nobody mining.
	const bool bIsResourceType = (Type == WorkAreaData::Primary || Type == WorkAreaData::Secondary ||
		Type == WorkAreaData::Tertiary || Type == WorkAreaData::Rare || Type == WorkAreaData::Epic ||
		Type == WorkAreaData::Legendary);

	if (bIsResourceType && HasAuthority())
	{
		GetWorld()->GetTimerManager().SetTimer(
			OverflowWorkersTimerHandle,
			this,
			&AWorkArea::OnOverflowTimer,
			2.0f,
			true // loop
		);
	}
}

void AWorkArea::AddAreaToGroup_Implementation()
{
	AResourceGameMode* ResourceGameMode = Cast<AResourceGameMode>(GetWorld()->GetAuthGameMode());

	if(ResourceGameMode)
	{
		switch (Type)
		{
		case WorkAreaData::Primary:
			ResourceGameMode->WorkAreaGroups.PrimaryAreas.Add(this);
			break;
		case WorkAreaData::Secondary:
			ResourceGameMode->WorkAreaGroups.SecondaryAreas.Add(this);
			break;
		case WorkAreaData::Tertiary:
			ResourceGameMode->WorkAreaGroups.TertiaryAreas.Add(this);
			break;
		case WorkAreaData::Rare:
			ResourceGameMode->WorkAreaGroups.RareAreas.Add(this);
			break;
		case WorkAreaData::Epic:
			ResourceGameMode->WorkAreaGroups.EpicAreas.Add(this);
			break;
		case WorkAreaData::Legendary:
			ResourceGameMode->WorkAreaGroups.LegendaryAreas.Add(this);
			break;
		/*case WorkAreaData::Base:
			ResourceGameMode->WorkAreaGroups.BaseAreas.Add(this);
			break;*/
		case WorkAreaData::BuildArea:
			ResourceGameMode->WorkAreaGroups.BuildAreas.Add(this);
			break;
		default:
			// Handle any cases not explicitly covered
				break;
		}
	}
}

void AWorkArea::RemoveAreaFromGroup_Implementation()
{
	AResourceGameMode* ResourceGameMode = Cast<AResourceGameMode>(GetWorld()->GetAuthGameMode());

	if(ResourceGameMode)
	{
		switch (Type)
		{
		case WorkAreaData::Primary:
			ResourceGameMode->WorkAreaGroups.PrimaryAreas.Remove(this);
			break;
		case WorkAreaData::Secondary:
			ResourceGameMode->WorkAreaGroups.SecondaryAreas.Remove(this);
			break;
		case WorkAreaData::Tertiary:
			ResourceGameMode->WorkAreaGroups.TertiaryAreas.Remove(this);
			break;
		case WorkAreaData::Rare:
			ResourceGameMode->WorkAreaGroups.RareAreas.Remove(this);
			break;
		case WorkAreaData::Epic:
			ResourceGameMode->WorkAreaGroups.EpicAreas.Remove(this);
			break;
		case WorkAreaData::Legendary:
			ResourceGameMode->WorkAreaGroups.LegendaryAreas.Remove(this);
			break;
		/* case WorkAreaData::Base:
			ResourceGameMode->WorkAreaGroups.BaseAreas.Remove(this);
			break; */
		case WorkAreaData::BuildArea:
			ResourceGameMode->WorkAreaGroups.BuildAreas.Remove(this);
			break;
		default:
			// Handle any cases not explicitly covered
				break;
		}
	}
}
// Called every frame
void AWorkArea::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (FinishedBuilding && !bHiddenForFinishedBuilding)
	{
		HideWhenFinishedBuildingVisible();
	}

	
	if(Building && Building->GetUnitState() == UnitData::Dead)
	{
		PlannedBuilding = false;
		SetStartedBuilding(false);
		Building = nullptr;
	}

	// If our construction unit (e.g. the extension build drone) was killed mid-build, tear the site down too.
	if (ConstructionUnit && ConstructionUnit->GetUnitState() == UnitData::Dead)
	{
		Destroy();
		return;
	}

	
	ControlTimer += DeltaTime;
	if(ControlTimer >= ResetStartBuildTime)
	{
		if(!Building || (PlannedBuilding && !StartedBuilding))
		{
			if (Workers.Num() == 0)
			{
				PlannedBuilding = false;
				SetStartedBuilding(false);
			}
		}
		ControlTimer = 0.f;
	}

	// Kept hidden while building: if something on the client makes the mesh visible again
	// (dropping, fog, construction unit), this takes it back immediately. Just one comparison per tick.
	if (bMeshHiddenByBuildStart && Mesh && Mesh->IsVisible())
	{
		Mesh->SetVisibility(false, /*bPropagateToChildren=*/false);
	}

	if (bMIDEnabled && WorkAreaMID)
	{
		float Value = (BuildTime > 0.f) ? FMath::Pow(FMath::Clamp(CurrentBuildTime / BuildTime, 0.0f, 1.0f), MaterializePower) : 0.0f;
		WorkAreaMID->SetScalarParameterValue(MaterializeParameterName, Value);
		for (UMaterialInstanceDynamic* SlotMID : AdditionalSlotMIDs)
		{
			SlotMID->SetScalarParameterValue(MaterializeParameterName, Value);
		}
	}

	UpdateFogVisibility(DeltaTime);
}

void AWorkArea::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// There used to be a DISABLE_REPLICATED_PRIVATE_PROPERTY(AActor, bHidden) here to take bHidden out
	// of replication and keep SetActorHiddenInGame. That did NOT work -
	// the building sites stayed invisible on the dedicated server. The solution now lives in
	// ApplyFogHidden, which no longer touches any replicated flag.

	DOREPLIFETIME(AWorkArea, AreaEffect);
	DOREPLIFETIME(AWorkArea, Mesh);
	DOREPLIFETIME(AWorkArea, TeamId);
	DOREPLIFETIME(AWorkArea, bConstructionUnitBuildsAlone);
	DOREPLIFETIME(AWorkArea, IsNoBuildZone);
	DOREPLIFETIME(AWorkArea, ConstructionUnitClass);
	DOREPLIFETIME(AWorkArea, ConstructionUnit);
	DOREPLIFETIME(AWorkArea, BuildingClass);
	DOREPLIFETIME(AWorkArea, ScaleConstructionUnit);
	DOREPLIFETIME(AWorkArea, DroneVerticalOffset);
	DOREPLIFETIME(AWorkArea, DroneBuildingHeightOverride);
	DOREPLIFETIME(AWorkArea, IsExtensionArea);
	DOREPLIFETIME(AWorkArea, Workers);
	DOREPLIFETIME(AWorkArea, MaxWorkerCount);
	DOREPLIFETIME(AWorkArea, CurrentWorkers);
	DOREPLIFETIME(AWorkArea, PlannedBuilding);
	DOREPLIFETIME(AWorkArea, StartedBuilding);
	DOREPLIFETIME(AWorkArea, FinishedBuilding);
	DOREPLIFETIME(AWorkArea, bMIDEnabled);
	DOREPLIFETIME(AWorkArea, BuildTime);
	DOREPLIFETIME(AWorkArea, CurrentBuildTime);
	DOREPLIFETIME(AWorkArea, AvailableResourceAmount);
	DOREPLIFETIME(AWorkArea, bRegrows);
	DOREPLIFETIME(AWorkArea, bDepleted);
	DOREPLIFETIME(AWorkArea, MaxAvailableResourceAmount);
	DOREPLIFETIME(AWorkArea, ShrinkResource);
	DOREPLIFETIME(AWorkArea, AreaDropped);
	DOREPLIFETIME(AWorkArea, bPlaceOnResource);
	DOREPLIFETIME(AWorkArea, RequiredResourceType);
	DOREPLIFETIME(AWorkArea, TargetResourcePlace);
	DOREPLIFETIME(AWorkArea, OccupyingBuildArea);
	DOREPLIFETIME(AWorkArea, OccupyingBuilding);
}

bool AWorkArea::IsPlacementAllowed_Implementation(FText& OutReason)
{
    // Default: no extra rule. Projects override this in a child class.
    return true;
}

void AWorkArea::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Allies: a cancelled, refused or finished site gives its ground back on every machine.
	RemoveSiteObstacleLocal();

	// [Bauweg] Stage 2.5: balance per building site. An area that vanishes without a building has
	// either never seen a worker (then it is the assignment) or it has (then it is the way
	// or the abort). Only with this distinction can the 9 percent rate be explained.
	if (HasAuthority() && ConstructionCost.PrimaryCost + ConstructionCost.SecondaryCost > 0.f)
	{
		const UWorld* W = GetWorld();
		const float Lifetime = (W && DiagBirthTime >= 0.f) ? (W->GetTimeSeconds() - DiagBirthTime) : -1.f;

		UE_LOG(LogRTSActor, Warning,
			TEXT("[Bauweg] Team=%d Flaeche ENDE: %s fertig=%d ArbeiterMax=%d ArbeiterJetzt=%d Lebensdauer=%.0fs Grund=%d"),
			TeamId, *GetName(), bFinalBuildingSpawned ? 1 : 0, DiagMaxWorkers, Workers.Num(),
			Lifetime, (int32)EndPlayReason);

		// [Bauweg] WHO destroys an area that has only just been created?
		//
		// Measured on 18.08.: of 32 fired LaravalPod rules only 20 became a building site, and
		// EVERY failed area carried the same signature - ArbeiterMax=0, lifetime≈0s, Grund=0
		// (Destroyed). So it dies in the same tick in which it is created, before a worker can be
		// assigned to it. All known paths are ruled out individually: drop rejection (0
		// for pods), displacement ([Bauwahl] VERDRAENGT: 0), rule rejection (the rule fired),
		// ability activation (0 rejections for this team). That leaves the caller as the only
		// remaining unknown - and the line alone cannot name it.
		//
		// Narrowly scoped so it does not become a permanent barrage: only areas without a building, without ever
		// a worker and with less than one second of lifetime. According to the measurement that is about 16 to 20
		// per match. Diagnostics - remove before shipping.
		if (EndPlayReason == EEndPlayReason::Destroyed
			&& !bFinalBuildingSpawned
			&& DiagMaxWorkers == 0
			&& Lifetime >= 0.f && Lifetime < 1.f)
		{
			FDebug::DumpStackTraceToLog(TEXT("[Bauweg] Flaeche STARB SOFORT - Aufrufer:"), ELogVerbosity::Warning);
		}
	}

	// Release the resource-place links. A BuildArea that ends (built, cancelled, rejected) frees its
	// place - the finished building took over by then. A resource place that ends (depleted) leaves
	// its building and BuildArea without a place.
	if (HasAuthority())
	{
		if (IsValid(TargetResourcePlace) && TargetResourcePlace->OccupyingBuildArea == this)
		{
			TargetResourcePlace->OccupyingBuildArea = nullptr;
		}
		TargetResourcePlace = nullptr;

		if (IsValid(OccupyingBuildArea) && OccupyingBuildArea->TargetResourcePlace == this)
		{
			OccupyingBuildArea->TargetResourcePlace = nullptr;
		}
		OccupyingBuildArea = nullptr;

		if (IsValid(OccupyingBuilding) && OccupyingBuilding->ExtractionResourcePlace == this)
		{
			OccupyingBuilding->ExtractionResourcePlace = nullptr;
		}
		OccupyingBuilding = nullptr;
	}

	Super::EndPlay(EndPlayReason);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(OverflowWorkersTimerHandle);
	}
}

bool AWorkArea::HandOverToConstructionUnit(AWorkingUnitBase* Worker)
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || !IsValid(Worker))
	{
		return false;
	}

	// Enable the extension path BEFORE the ConstructionUnit is created:
	// Server_SpawnExtensionConstructionUnit bails out immediately on !IsExtensionArea, and the
	// progress path in the UnitStateProcessor uses the same flag to decide who drives the counter.
	IsExtensionArea = true;

	AExtendedControllerBase* Controller = nullptr;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (AExtendedControllerBase* AsExtended = Cast<AExtendedControllerBase>(It->Get()))
		{
			Controller = AsExtended;
			break;
		}
	}

	if (!Controller)
	{
		// Without a controller no ConstructionUnit - then better stick with the old path than
		// leave the area with IsExtensionArea set and without a builder.
		IsExtensionArea = false;
		return false;
	}

	// AWorkingUnitBase is the PARENT TYPE of AUnitBase, hence a downcast instead of a
	// silent conversion.
	AUnitBase* WorkerAsUnit = Cast<AUnitBase>(Worker);
	if (!WorkerAsUnit)
	{
		IsExtensionArea = false;
		return false;
	}

	// Server_SpawnExtensionConstructionUnit derives the rotation from the worker's position relative to the
	// area - right for extensions (they should attach to the host building), wrong
	// here: then every Xeno building would face the direction the worker happened to come from.
	// So remember the intended rotation and restore it afterwards.
	const FRotator IntendedRotation = ServerMeshRotationBuilding;
	Controller->Server_SpawnExtensionConstructionUnit(WorkerAsUnit, this);
	ServerMeshRotationBuilding = IntendedRotation;
	if (ConstructionUnit)
	{
		ConstructionUnit->SetActorRotation(IntendedRotation);
		// Server_SpawnExtensionConstructionUnit also set the mesh rotation to the worker direction
		// (visible only on the server) - back to that of the class, as on the clients.
		if (const AUnitBase* ClassDefault = ConstructionUnit->GetClass()->GetDefaultObject<AUnitBase>())
		{
			ConstructionUnit->ServerMeshRotation = ClassDefault->ServerMeshRotation;
			ConstructionUnit->SetMeshRotationServer();
		}
	}

	if (!ConstructionUnit)
	{
		IsExtensionArea = false;
		return false;
	}

	// Only now consume the worker. The class is remembered so an abort can put a replacement
	// at the building site.
	ConsumedWorkerClass = Worker->GetClass();
	RemoveWorkerFromArray(Worker);
	Worker->BuildArea = nullptr;


	// Via the hit points, because the whole cleanup chain hangs on them (supply back,
	// state Dead, collision off). A mere SetUnitState(Dead) would skip half
	// of that.
	Worker->SetHealth(0.f);
	return true;
}

void AWorkArea::RespawnConsumedWorker()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || !ConsumedWorkerClass)
	{
		return;
	}

	ARTSGameModeBase* GameMode = Cast<ARTSGameModeBase>(World->GetAuthGameMode());
	if (!GameMode)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const FVector BuildingLocation = GetActorLocation();
	AUnitBase* Fallback = World->SpawnActor<AUnitBase>(ConsumedWorkerClass, BuildingLocation, GetActorRotation(), SpawnParams);
	if (!Fallback)
	{
		return;
	}

	Fallback->TeamId = TeamId;
	Fallback->SetUnitState(UnitData::Idle);
	GameMode->AddUnitIndexAndAssignToAllUnitsArray(Fallback);


	// Replace only once.
	ConsumedWorkerClass = nullptr;
}

// =================================================================================================
// Allies: Generals style placement rules (bStrictPlacement, bPlacementRequiresVision, bBlockSiteForUnits)
// =================================================================================================

namespace AlliesPlacement
{
	/** A footprint on the ground: center, half size along its own axes, and those axes. */
	struct FFoot
	{
		FVector2D Center = FVector2D::ZeroVector;
		FVector2D Half = FVector2D::ZeroVector;
		FVector2D AxisX = FVector2D(1.f, 0.f);
		FVector2D AxisY = FVector2D(0.f, 1.f);

		FFoot() = default;
		FFoot(const FVector& InCenter, const FVector2D& InHalf, float Yaw)
			: Center(InCenter.X, InCenter.Y), Half(InHalf)
		{
			const float Rad = FMath::DegreesToRadians(Yaw);
			AxisX = FVector2D(FMath::Cos(Rad), FMath::Sin(Rad));
			AxisY = FVector2D(-AxisX.Y, AxisX.X);
		}

		float ProjectedRadius(const FVector2D& Axis) const
		{
			return Half.X * FMath::Abs(FVector2D::DotProduct(AxisX, Axis))
				 + Half.Y * FMath::Abs(FVector2D::DotProduct(AxisY, Axis));
		}

		FVector2D Corner(float SX, float SY) const
		{
			return Center + AxisX * (Half.X * SX) + AxisY * (Half.Y * SY);
		}
	};

	/** Two turned boxes overlap (separating axis test on the four box axes). */
	bool Overlaps(const FFoot& A, const FFoot& B)
	{
		const FVector2D D = B.Center - A.Center;
		const FVector2D Axes[4] = { A.AxisX, A.AxisY, B.AxisX, B.AxisY };
		for (const FVector2D& Axis : Axes)
		{
			if (FMath::Abs(FVector2D::DotProduct(D, Axis)) >= A.ProjectedRadius(Axis) + B.ProjectedRadius(Axis))
			{
				return false;
			}
		}
		return true;
	}

	/** A circle (unit) reaches into the turned box. */
	bool Overlaps(const FFoot& Box, const FVector2D& P, float Radius)
	{
		const FVector2D D = P - Box.Center;
		const FVector2D Local(FVector2D::DotProduct(D, Box.AxisX), FVector2D::DotProduct(D, Box.AxisY));
		const FVector2D Closest(FMath::Clamp(Local.X, -Box.Half.X, Box.Half.X), FMath::Clamp(Local.Y, -Box.Half.Y, Box.Half.Y));
		return FVector2D::DistSquared(Local, Closest) < FMath::Square(FMath::Max(Radius, 0.f));
	}

	bool IsDead(const AUnitBase* Unit)
	{
		return !IsValid(Unit) || Unit->GetUnitState() == UnitData::Dead
			|| (Unit->Attributes && Unit->Attributes->GetHealth() <= 0.f);
	}

	/** A dead building that still blocks its spot, e.g. while it collapses. */
	bool IsBlockingRuin(const AUnitBase* Unit)
	{
		const ABuildingBase* Building = Cast<ABuildingBase>(Unit);
		return IsValid(Building) && Building->bBlocksPlacementWhenDead && IsDead(Building);
	}

	/** Footprint of a placed building: its BoxCollision-tagged box, else its capsule as a square. */
	FFoot BuildingFoot(const AUnitBase* Building)
	{
		if (const UBoxComponent* Box = FCollisionUtils::FindTaggedBoxComponent(Building))
		{
			const FVector Ext = Box->GetScaledBoxExtent();
			return FFoot(Box->GetComponentLocation(), FVector2D(Ext.X, Ext.Y), Box->GetComponentRotation().Yaw);
		}
		float R = 50.f;
		if (const UCapsuleComponent* Capsule = Building->GetCapsuleComponent())
		{
			R = Capsule->GetScaledCapsuleRadius();
		}
		return FFoot(Building->GetMassActorLocation(), FVector2D(R, R), Building->GetActorRotation().Yaw);
	}

	/** One unit or building stands on the footprint. Flying units never block; a site's own construction
	 *  unit is covered by the site check in FindPlacementBlocker. */
	bool UnitBlocks(const AUnitBase* Unit, const FFoot& Own)
	{
		if ((IsDead(Unit) && !IsBlockingRuin(Unit)) || Unit->IsUnitFlying() || Unit->IsA(AConstructionUnit::StaticClass()))
		{
			return false;
		}
		const float Reach = Own.Half.Size();
		if (Unit->IsA(ABuildingBase::StaticClass()))
		{
			const FFoot Other = BuildingFoot(Unit);
			return FVector2D::Distance(Own.Center, Other.Center) < Reach + Other.Half.Size() && Overlaps(Own, Other);
		}
		const FVector Loc = Unit->GetMassActorLocation();
		const float Radius = Unit->GetCapsuleComponent() ? Unit->GetCapsuleComponent()->GetScaledCapsuleRadius() : 50.f;
		const FVector2D P(Loc.X, Loc.Y);
		return FVector2D::Distance(Own.Center, P) < Reach + Radius && Overlaps(Own, P, Radius);
	}

	/** Nine sample points over the footprint: center, edge middles, corners (slightly inside). */
	void SamplePoints(const FFoot& Foot, TArray<FVector2D, TInlineAllocator<9>>& Out)
	{
		static const float S = 0.95f;
		for (int32 X = -1; X <= 1; ++X)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				Out.Add(Foot.Corner(X * S, Y * S));
			}
		}
	}
}

bool AWorkArea::GetPlacementFootprint(FVector& OutCenter, FVector& OutHalfSize, float& OutYaw) const
{
	if (!Mesh)
	{
		return false;
	}
	// The mesh box in the area's own frame - turning the area must not grow it (a world box would).
	const FBoxSphereBounds Local = Mesh->CalcBounds(Mesh->GetRelativeTransform());
	OutCenter = GetActorTransform().TransformPosition(Local.Origin);
	OutHalfSize = Local.BoxExtent * GetActorScale3D().GetAbs();
	OutYaw = GetActorRotation().Yaw;
	return OutHalfSize.X > 1.f && OutHalfSize.Y > 1.f;
}

const AActor* AWorkArea::FindPlacementBlocker(float ExtraTolerance, bool bNearbyOnly) const
{
	using namespace AlliesPlacement;

	UWorld* World = GetWorld();
	FVector Center, Half;
	float Yaw = 0.f;
	if (!World || !GetPlacementFootprint(Center, Half, Yaw))
	{
		return nullptr;
	}
	const float Tol = FMath::Max(0.f, PlacementTolerance + ExtraTolerance);
	const FFoot Own(Center, FVector2D(FMath::Max(1.f, Half.X - Tol), FMath::Max(1.f, Half.Y - Tol)), Yaw);
	const float Reach = Own.Half.Size();

	// Units and buildings.
	if (bNearbyOnly)
	{
		// The dragged ghost asks ten times a second, so it only looks at what stands near it: unit capsules
		// (Pawn) and the footprint boxes of buildings (WorldDynamic). The padding covers capsules that trail
		// their Mass position (up to 0.5 s with many units); UnitBlocks then tests the exact position. The
		// height is generous because the rule is flat (X/Y only).
		constexpr float Padding = 400.f;
		constexpr float HalfHeight = 10000.f;
		FCollisionObjectQueryParams Objects(ECC_Pawn);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AlliesPlacementNearby), false);
		Params.AddIgnoredActor(this);
		TArray<FOverlapResult> Found;
		World->OverlapMultiByObjectType(Found, Center, FRotator(0.f, Yaw, 0.f).Quaternion(), Objects,
			FCollisionShape::MakeBox(FVector(Own.Half.X + Padding, Own.Half.Y + Padding, HalfHeight)), Params);
		for (const FOverlapResult& Result : Found)
		{
			const AUnitBase* Unit = Cast<AUnitBase>(Result.GetActor());
			if (Unit && UnitBlocks(Unit, Own))
			{
				return Unit;
			}
		}
		// Death switches a building's collision off, so the query above misses ruins. This walks buildings only
		// (never units), and almost all of them drop out at the first check.
		for (TActorIterator<ABuildingBase> It(World); It; ++It)
		{
			if (IsBlockingRuin(*It) && UnitBlocks(*It, Own))
			{
				return *It;
			}
		}
	}
	else
	{
		for (TActorIterator<AUnitBase> It(World); It; ++It)
		{
			if (UnitBlocks(*It, Own))
			{
				return *It;
			}
		}
	}

	// Other build sites (placed, not just someone's ghost) and no-build zones.
	for (TActorIterator<AWorkArea> It(World); It; ++It)
	{
		const AWorkArea* Other = *It;
		if (!IsValid(Other) || Other == this || Other->FinishedBuilding)
		{
			continue;
		}
		const bool bSite = Other->Type == WorkAreaData::BuildArea
			&& (Other->PlannedBuilding || Other->AreaDropped || Other->ConstructionUnit);
		if (!bSite && !Other->IsNoBuildZone)
		{
			continue;
		}
		FVector OC, OH;
		float OYaw = 0.f;
		if (!Other->GetPlacementFootprint(OC, OH, OYaw))
		{
			continue;
		}
		const FFoot OtherFoot(OC, FVector2D(OH.X, OH.Y), OYaw);
		if (FVector2D::Distance(Own.Center, OtherFoot.Center) < Reach + OtherFoot.Half.Size() && Overlaps(Own, OtherFoot))
		{
			return Other;
		}
	}
	return nullptr;
}

bool AWorkArea::IsGroundSuitableForPlacement(float ExtraStepTolerance, FString* OutReason) const
{
	using namespace AlliesPlacement;

	if (!bRequireFlatGround && !bRequireNavMeshUnderFootprint)
	{
		return true;
	}
	UWorld* World = GetWorld();
	FVector Center, Half;
	float Yaw = 0.f;
	if (!World || !GetPlacementFootprint(Center, Half, Yaw))
	{
		return true;
	}
	const FFoot Foot(Center, FVector2D(Half.X, Half.Y), Yaw);

	// A grid over the turned footprint, edges included (slightly inside, like the fog samples).
	const float Spacing = FMath::Max(25.f, GroundProbeSpacing);
	const int32 NX = FMath::Clamp(FMath::CeilToInt(2.f * Half.X / Spacing) + 1, 3, 9);
	const int32 NY = FMath::Clamp(FMath::CeilToInt(2.f * Half.Y / Spacing) + 1, 3, 9);

	// Only the static world counts as ground: landscape, rocks, cliffs. Units, buildings and ghosts are the
	// other rules' business (and are not WorldStatic).
	const FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AlliesGroundProbe), false);
	Params.AddIgnoredActor(this);

	UNavigationSystemV1* NavSys = bRequireNavMeshUnderFootprint
		? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;

	float MinZ = TNumericLimits<float>::Max();
	float MaxZ = TNumericLimits<float>::Lowest();
	for (int32 IX = 0; IX < NX; ++IX)
	{
		for (int32 IY = 0; IY < NY; ++IY)
		{
			const float SX = (-1.f + 2.f * IX / (NX - 1)) * 0.95f;
			const float SY = (-1.f + 2.f * IY / (NY - 1)) * 0.95f;
			const FVector2D P = Foot.Corner(SX, SY);

			FHitResult Hit;
			if (!World->LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, Center.Z + 3000.f),
				FVector(P.X, P.Y, Center.Z - 5000.f), GroundObjects, Params))
			{
				if (OutReason) *OutReason = TEXT("no ground under the footprint");
				return false;
			}
			MinZ = FMath::Min(MinZ, (float)Hit.ImpactPoint.Z);
			MaxZ = FMath::Max(MaxZ, (float)Hit.ImpactPoint.Z);

			if (NavSys)
			{
				FNavLocation NavLoc;
				if (!NavSys->ProjectPointToNavigation(Hit.ImpactPoint, NavLoc, FVector(50.f, 50.f, 150.f)))
				{
					if (OutReason) *OutReason = FString::Printf(TEXT("off navmesh at (%.0f, %.0f)"), P.X, P.Y);
					return false;
				}
			}
		}
	}

	if (bRequireFlatGround && MaxZ - MinZ > MaxGroundStep + FMath::Max(0.f, ExtraStepTolerance))
	{
		if (OutReason) *OutReason = FString::Printf(TEXT("ground step %.0f cm (max %.0f)"), MaxZ - MinZ, MaxGroundStep);
		return false;
	}
	return true;
}

bool AWorkArea::IsGroundSuitableForGhost() const
{
	UWorld* World = GetWorld();
	FVector Center, Half;
	float Yaw = 0.f;
	if (!World || !GetPlacementFootprint(Center, Half, Yaw))
	{
		return true;
	}
	const double Now = World->GetTimeSeconds();
	const bool bStill = Center.Equals(GhostGroundCenter, 1.f) && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, GhostGroundYaw)) < 0.1f;
	if (!bStill || GhostGroundTime < 0.0 || Now - GhostGroundTime >= 1.0)
	{
		GhostGroundCenter = Center;
		GhostGroundYaw = Yaw;
		GhostGroundTime = Now;
		bGhostGroundSuitable = IsGroundSuitableForPlacement(0.f);
	}
	return bGhostGroundSuitable;
}

bool AWorkArea::IsFootprintRevealedLocally(int32 ViewerTeamId) const
{
	using namespace AlliesPlacement;

	UWorld* World = GetWorld();
	FVector Center, Half;
	float Yaw = 0.f;
	if (!World || !GetPlacementFootprint(Center, Half, Yaw))
	{
		return true;
	}
	// Same fog actor choice as the fog gate above: the viewer's team, else the single untagged one.
	AFogActor* Fog = nullptr;
	AFogActor* AnyFog = nullptr;
	for (TActorIterator<AFogActor> It(World); It; ++It)
	{
		AnyFog = *It;
		if (AnyFog->TeamId == ViewerTeamId)
		{
			Fog = AnyFog;
			break;
		}
	}
	if (!Fog) Fog = AnyFog;
	if (!Fog)
	{
		return true;   // level without fog of war
	}

	TArray<FVector2D, TInlineAllocator<9>> Points;
	SamplePoints(FFoot(Center, FVector2D(Half.X, Half.Y), Yaw), Points);
	for (const FVector2D& P : Points)
	{
		if (!Fog->IsWorldPositionRevealed(FVector(P.X, P.Y, Center.Z)))
		{
			return false;
		}
	}
	return true;
}

bool AWorkArea::IsFootprintSeenByTeam(int32 InTeamId) const
{
	using namespace AlliesPlacement;

	UWorld* World = GetWorld();
	FVector Center, Half;
	float Yaw = 0.f;
	if (!World || !GetPlacementFootprint(Center, Half, Yaw))
	{
		return true;
	}
	const FFoot Foot(Center, FVector2D(Half.X, Half.Y), Yaw);
	const float FootReach = Foot.Half.Size();
	// The fog texture is coarse; on the server a little extra sight keeps a green ghost from being refused.
	const float SightLeniency = 100.f;

	// Allies: reach a seer's sight exactly as far as the fog mask draws it, so the server is never stricter
	// than the client's green/red ghost (which reads that mask, IsFootprintRevealedLocally). The mask rounds
	// the radius to whole pixels and adds a 10 % soft edge (AFogActor::UpdateFogMaskWithCircles_Local); any
	// lit pixel counts as revealed. The flat +100 cm stayed ~1 m short of that (2100 vs ~2200 cm at sight
	// 2000, 78 cm pixels), so a clear ghost right at the fog edge was refused silently (2026-12-16).
	// +1.5 px covers the rounding of the circle centre and of the sample point. No fog actor: the old +100.
	const AFogActor* MaskFog = nullptr;
	for (TActorIterator<AFogActor> It(World); It; ++It)
	{
		if (!MaskFog || It->TeamId == InTeamId)
		{
			MaskFog = *It;
		}
		if (It->TeamId == InTeamId)
		{
			break;
		}
	}
	auto RevealReach = [MaskFog, SightLeniency](float Sight) -> float
	{
		if (MaskFog && MaskFog->FogTexSize > 0)
		{
			const float ExtentX = MaskFog->FogMaxBounds.X - MaskFog->FogMinBounds.X;
			if (ExtentX > KINDA_SMALL_NUMBER)
			{
				const float PixelSize = ExtentX / MaskFog->FogTexSize;
				const int32 HardRadius = FMath::Clamp(FMath::RoundToInt(Sight / ExtentX * MaskFog->FogTexSize), 0, MaskFog->FogTexSize - 1);
				const int32 FalloffPixels = FMath::Max(1, HardRadius / 10);
				return FMath::Max(Sight + SightLeniency, (HardRadius + FalloffPixels + 1.5f) * PixelSize);
			}
		}
		return Sight + SightLeniency;
	};

	const UPlayerTeamSubsystem* Teams = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPlayerTeamSubsystem>() : nullptr;

	struct FSeer { FVector2D Pos; float Radius; };
	TArray<FSeer, TInlineAllocator<32>> Seers;
	for (TActorIterator<AUnitBase> It(World); It; ++It)
	{
		const AUnitBase* Unit = *It;
		if (IsDead(Unit) || !Unit->MassActorBindingComponent)
		{
			continue;
		}
		const bool bFriendly = Unit->TeamId == InTeamId || (Teams && Teams->IsAllied(InTeamId, Unit->TeamId));
		if (!bFriendly)
		{
			continue;
		}
		const FVector Loc = Unit->GetMassActorLocation();
		const float Sight = RevealReach(Unit->MassActorBindingComponent->SightRadius); // Allies: was SightRadius + SightLeniency
		const FVector2D P(Loc.X, Loc.Y);
		if (FVector2D::Distance(P, Foot.Center) < Sight + FootReach)
		{
			Seers.Add({ P, Sight });
		}
	}

	TArray<FVector2D, TInlineAllocator<9>> Points;
	SamplePoints(Foot, Points);
	for (const FVector2D& P : Points)
	{
		bool bSeen = false;
		for (const FSeer& Seer : Seers)
		{
			if (FVector2D::DistSquared(P, Seer.Pos) <= FMath::Square(Seer.Radius))
			{
				bSeen = true;
				break;
			}
		}
		if (!bSeen)
		{
			return false;
		}
	}
	return true;
}

void AWorkArea::Multicast_RegisterSiteObstacle_Implementation(FVector Center, FVector Extent, float Yaw)
{
	if (IsValid(SiteObstacleProxy))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	SiteObstacleProxy = World->SpawnActor<AActor>();
	if (!SiteObstacleProxy)
	{
		return;
	}

	// The NavModifier has no collision to measure, so it uses FailsafeExtent turned by the proxy's rotation.
	UBoxComponent* BoxComp = NewObject<UBoxComponent>(SiteObstacleProxy);
	BoxComp->SetWorldLocationAndRotation(Center, FRotator(0.f, Yaw, 0.f));
	BoxComp->SetBoxExtent(Extent, false);
	BoxComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SiteObstacleProxy->SetRootComponent(BoxComp);
	BoxComp->RegisterComponent();

	UNavModifierComponent* ModComp = NewObject<UNavModifierComponent>(SiteObstacleProxy);
	ModComp->SetAreaClass(UNavArea_Obstacle::StaticClass());
	ModComp->FailsafeExtent = Extent;
	ModComp->RegisterComponent();

	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		NavSys->AddDirtyArea(BoxComp->Bounds.GetBox(), ENavigationDirtyFlag::All);
	}
}

void AWorkArea::Multicast_UnregisterSiteObstacle_Implementation()
{
	RemoveSiteObstacleLocal();
}

void AWorkArea::RemoveSiteObstacleLocal()
{
	if (!IsValid(SiteObstacleProxy))
	{
		SiteObstacleProxy = nullptr;
		return;
	}
	FBox Dirty(ForceInit);
	if (const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(SiteObstacleProxy->GetRootComponent()))
	{
		Dirty = Root->Bounds.GetBox();
	}
	SiteObstacleProxy->Destroy();
	SiteObstacleProxy = nullptr;

	UWorld* World = GetWorld();
	if (Dirty.IsValid && World)
	{
		if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			NavSys->AddDirtyArea(Dirty, ENavigationDirtyFlag::All);
		}
	}
}

// Allies: an area whose site was spawned at placement and that no worker has built on yet. StartedBuilding
// drops back to false whenever the worker stops, CurrentBuildTime does not - so it is the honest marker.
bool AWorkArea::IsUntouchedPlacementSite() const
{
	return bConstructionUnitSpawnedOnPlacement && !StartedBuilding && CurrentBuildTime <= KINDA_SMALL_NUMBER;
}

// Allies: moved verbatim from UUnitStateProcessor::HandleWorkerOrBuildingCastProgress (the 5-10 % spawn),
// so the placement path (bSpawnConstructionUnitOnPlacement) and the template path share one copy.
// Changes: UnitBase->BuildArea -> this; the builder is optional (TeamId / CastTime fall back to the area).
AUnitBase* AWorkArea::SpawnConstructionUnit(AUnitBase* Builder, float Progress)
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || !ConstructionUnitClass || ConstructionUnit) return nullptr;

	const FVector BaseLoc = GetActorLocation();
	// Allies: a turned ghost (Zero Hour style placement) turns its site the same way. Yaw only; an
	// unturned area keeps the template's zero rotation and every size below is measured as before.
	const float SiteYaw = GetActorRotation().Yaw;
	const bool bTurnedSite = !FMath::IsNearlyZero(SiteYaw, 0.01f);
	const FTransform SpawnTM(FRotator(0.f, bTurnedSite ? SiteYaw : 0.f, 0.f), BaseLoc);
	AUnitBase* NewConstruction = World->SpawnActorDeferred<AUnitBase>(ConstructionUnitClass, SpawnTM, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!NewConstruction) return nullptr;

	NewConstruction->SetCharacterVisibility(false);
	// Ground trace at the WorkArea ACTOR pivot — the same XY reference
	// SpawnSingleUnit later uses for the finished building. (The channels still
	// differ: this traces ECC_Visibility, the building trace is WorldStatic-only —
	// left as-is to not change existing grounding behavior.) AreaBox still provides
	// the footprint size for the fit scale below.
	FHitResult Hit;
	const FBox AreaBox = Mesh ? Mesh->Bounds.GetBox() : GetComponentsBoundingBox(true);
	FVector AreaSize = AreaBox.GetSize();
	// Allies: the world box of a turned area is wider than the area. Measure it in its own frame.
	if (bTurnedSite && Mesh)
	{
		AreaSize = Mesh->CalcBounds(Mesh->GetRelativeTransform()).GetBox().GetSize()
			* GetActorScale3D().GetAbs();
	}
	FVector Start = BaseLoc + FVector(0, 0, 10000.f);
	FVector End   = BaseLoc - FVector(0, 0, 10000.f);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(NewConstruction);
	const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	const float GroundZ = bHit ? Hit.Location.Z : BaseLoc.Z;

	// Assign critical properties BEFORE finishing spawn so they're valid during BeginPlay/replication
	NewConstruction->FlyHeight = BaseLoc.Z - GroundZ;
	NewConstruction->TeamId = Builder ? Builder->TeamId : TeamId;

	// Ensure every runtime-spawned construction unit gets a unique UnitIndex on the server.
	// Without this, registry/linking can become unstable under lag.
	if (ARTSGameModeBase* GM = World->GetAuthGameMode<ARTSGameModeBase>())
	{
		if (NewConstruction->UnitIndex <= 0)
		{
			GM->AddUnitIndexAndAssignToAllUnitsArrayWithIndex(NewConstruction, INDEX_NONE, FUnitSpawnParameter());
		}
		else
		{
			if (!GM->AllUnits.Contains(NewConstruction))
			{
				GM->AllUnits.Add(NewConstruction);
			}
		}
	}

	// Assign the BuildingClass DefaultAttributeEffect to the ConstructionUnit so it gets the same attributes
	if (BuildingClass)
	{
		if (ABuildingBase* BuildingCDO = BuildingClass->GetDefaultObject<ABuildingBase>())
		{
			NewConstruction->DefaultAttributeEffect = BuildingCDO->DefaultAttributeEffect;
			// The building's talent effects too: the team's attribute tree hands the site a point right
			// after spawn - with the site's own (soldier) Stamina effect its MaxHealth ended at 510
			// while the finished building had 600 (12.11.2026).
			NewConstruction->StaminaInvestmentEffect = BuildingCDO->StaminaInvestmentEffect;
			NewConstruction->AttackPowerInvestmentEffect = BuildingCDO->AttackPowerInvestmentEffect;
			NewConstruction->WillpowerInvestmentEffect = BuildingCDO->WillpowerInvestmentEffect;
			NewConstruction->HasteInvestmentEffect = BuildingCDO->HasteInvestmentEffect;
			NewConstruction->ArmorInvestmentEffect = BuildingCDO->ArmorInvestmentEffect;
			NewConstruction->MagicResistanceInvestmentEffect = BuildingCDO->MagicResistanceInvestmentEffect;
		}
	}
	// Assign pointers if it is a AConstructionUnit
	if (AConstructionUnit* CU = Cast<AConstructionUnit>(NewConstruction))
	{
		CU->Worker = Builder;
		CU->WorkArea = this;
		CU->CastTime = Builder ? Builder->CastTime : BuildTime;

		// Seed the HUD-indicator footprint from the finished building BEFORE
		// FinishSpawning, so the values ride in the initial spawn bunch to clients.
		CU->SeedIndicatorFootprint(this);
		CU->ApplyBuildingFootprintScale(this);

		if (IsExtensionArea)
		{
			CU->UnitState = UnitData::Casting;
			CU->UnitStatePlaceholder = UnitData::Idle;
			CU->StoredUnitState = UnitData::Casting;
			CU->SwitchEntityTagByState(UnitData::Casting, UnitData::Idle);
		}
		else
		{
			CU->UnitState = UnitData::Idle;
			CU->UnitStatePlaceholder = UnitData::Idle;
			CU->StoredUnitState = UnitData::Idle;
			CU->SwitchEntityTagByState(UnitData::Idle, UnitData::Idle);
		}

		if (CU->SetOffsetsDueToWorkAreaBounds && Mesh)
		{
			const FBoxSphereBounds MeshBounds = Mesh->CalcBounds(Mesh->GetRelativeTransform());
			CU->DefaultOscOffsetA.Z = MeshBounds.Origin.Z - MeshBounds.BoxExtent.Z;
			CU->DefaultOscOffsetB.Z = MeshBounds.Origin.Z + MeshBounds.BoxExtent.Z;
		}
	}
	// Step 1: Compute the target scale BEFORE FinishSpawning
	// so that when RegisterVisualsToMass captures BaseOffset, it gets the correct scale
	{
		NewConstruction->GetRootComponent()->UpdateComponentToWorld(); // ensure bounds are valid pre-spawn
		FBox PreBox = NewConstruction->GetComponentsBoundingBox(true);
		FVector UnitSize = PreBox.GetSize();
		// Allies: same for the turned site itself - its own frame, not the world box.
		if (bTurnedSite)
		{
			UnitSize = NewConstruction->CalculateComponentsBoundingBoxInLocalSpace(true).GetSize()
				* NewConstruction->GetActorScale3D().GetAbs();
		}
		bool bIsDrone = false;
		if (const AConstructionUnit* CU_DroneCheck = Cast<AConstructionUnit>(NewConstruction))
		{
			bIsDrone = CU_DroneCheck->DroneBehavior;
		}

		if (!bIsDrone && !UnitSize.IsNearlyZero(1e-3f) && AreaSize.X > KINDA_SMALL_NUMBER && AreaSize.Y > KINDA_SMALL_NUMBER)
		{
			const float Margin = 0.98f;
			const float ScaleX = (AreaSize.X * Margin) / UnitSize.X;
			const float ScaleY = (AreaSize.Y * Margin) / UnitSize.Y;
			const float ScaleZ = (AreaSize.Z * Margin) / UnitSize.Z;
			const float Uniform = FMath::Max(FMath::Min(ScaleX, ScaleY), 0.1f);
			FVector NewScale = NewConstruction->GetActorScale3D();
			NewScale.X = Uniform;
			NewScale.Y = Uniform;
			NewScale.Z = Uniform;
			if (const AConstructionUnit* CU_ScaleCheck = Cast<AConstructionUnit>(NewConstruction))
			{
				if (CU_ScaleCheck->ScaleZ)
				{
					NewScale.Z = ScaleZ;
				}
			}
			// Grenzen der Baustelle (MinConstructionScale/MaxConstructionScale), wie im BuildStateProcessor.
			FVector BauScale = NewScale * 2.f * ScaleConstructionUnit;
			if (const AConstructionUnit* GrenzCU = Cast<AConstructionUnit>(NewConstruction))
			{
				BauScale = GrenzCU->ClampConstructionScale(BauScale);
			}
			NewConstruction->SetActorScale3D(BauScale);

			// Blockierende Kapsel getrennt von der Optik verkleinern (siehe ConstructionUnitCollisionScale):
			// die Kollision waechst nur zu diesem ANTEIL mit der Skalierung, sonst kommt der Arbeiter nie
			// nah genug an die Baustelle heran.
			if (UCapsuleComponent* CUKapsel = NewConstruction->GetCapsuleComponent())
			{
				const float Anteil = FMath::Clamp(ConstructionUnitCollisionScale, 0.f, 1.f);
				const float Skalierung = FMath::Max(0.01f, NewConstruction->GetActorScale3D().X);
				const float Grundradius = CUKapsel->GetUnscaledCapsuleRadius();
				const float Grundhoehe = CUKapsel->GetUnscaledCapsuleHalfHeight();
				const float ZielWeltRadius = Grundradius * (1.f + (Skalierung - 1.f) * Anteil);
				const float ZielWeltHoehe = Grundhoehe * (1.f + (Skalierung - 1.f) * Anteil);
				CUKapsel->SetCapsuleRadius(ZielWeltRadius / Skalierung, false);
				CUKapsel->SetCapsuleHalfHeight(ZielWeltHoehe / Skalierung, false);
			}
		}
		else if (bIsDrone && AreaSize.X > KINDA_SMALL_NUMBER && AreaSize.Y > KINDA_SMALL_NUMBER)
		{
			// Drones intentionally keep ActorScale = 1: the Mass drone simulation (orbit radius,
			// spawn/cruise heights, offsets) is authored in unscaled actor-local space, so scaling
			// the actor would inflate the entire flight path by ActorScale. Instead size ONLY the
			// CapsuleComponent so the clickable/collision volume matches the WorkArea, leaving the
			// drone mesh, projection, and flight untouched. Living flying units derive their Z from
			// FlyHeight (NOT the capsule half-height — see UActorTransformSyncProcessor::
			// HandleGroundAndHeight), so growing the capsule does not lift the orbiting drone.
			if (UCapsuleComponent* Capsule = NewConstruction->GetCapsuleComponent())
			{
				const float CapMargin = 0.98f;
				const float NewRadius = FMath::Max(AreaSize.X, AreaSize.Y) * 0.5f * CapMargin;
				// SetCapsuleSize requires HalfHeight >= Radius; clamp up so a flat WorkArea stays valid.
				const float NewHalfHeight = FMath::Max(AreaSize.Z * 0.5f, NewRadius);
				Capsule->SetCapsuleSize(NewRadius, NewHalfHeight, true);
			}
		}
	}

	// Step 2: Finish spawning — BeginPlay/RegisterVisualsToMass will now see the correct scale
	NewConstruction->FinishSpawning(SpawnTM);
	if (NewConstruction->AbilitySystemComponent)
	{
		NewConstruction->AbilitySystemComponent->InitAbilityActorInfo(NewConstruction, NewConstruction);
		NewConstruction->InitializeAttributes();
	}

	// Step 3: Position/center and ground-align (scale is already applied).
	// Anchor the VISUAL bounds on the WorkArea actor pivot — the finished building
	// spawns at exactly that pivot (SpawnSingleUnit), so site and building share one
	// reference point.
	AConstructionUnit::AlignConstructionToArea(NewConstruction, BaseLoc, GroundZ);

	// Step 4: Safety net — re-sync VisualISM BaseOffset after final transform
	if (AMassUnitBase* MassUnit = Cast<AMassUnitBase>(NewConstruction))
	{
		if (FMassUnitVisualFragment* VF = MassUnit->GetMutableVisualFragment())
		{
			for (FMassUnitVisualInstance& Inst : VF->VisualInstances)
			{
				if (Inst.TemplateISM.IsValid())
				{
					Inst.BaseOffset = Inst.TemplateISM->GetRelativeTransform();
					Inst.CurrentRelativeTransform = Inst.BaseOffset;
				}
			}
		}
	}
	// store pointer on area
	ConstructionUnit = NewConstruction;
	bConstructionUnitSpawned = true;

	// start construction animations (rotate + oscillate) for remaining build time (95%)
	if (AConstructionUnit* CU_Anim = Cast<AConstructionUnit>(NewConstruction))
	{
		if (!CU_Anim->DroneBehavior)
		{
			const float AnimDuration = BuildTime * 0.95f; // BuildTime minus 5%
			CU_Anim->MulticastStartRotateVisual(CU_Anim->DefaultRotateAxis, CU_Anim->DefaultRotateDegreesPerSecond, AnimDuration);
			CU_Anim->MulticastStartOscillateVisual(CU_Anim->DefaultOscOffsetA, CU_Anim->DefaultOscOffsetB, CU_Anim->DefaultOscillationCyclesPerSecond, AnimDuration);
			// Start multiplicative pulsating scale around base (configured on construction unit)
			if (CU_Anim->bPulsateScaleDuringBuild)
			{
				CU_Anim->MulticastPulsateScale(CU_Anim->PulsateMinMultiplier, CU_Anim->PulsateMaxMultiplier, CU_Anim->PulsateTimeMinToMax, true);
			}
		}
	}
	// set initial health (>=5%)
	if (NewConstruction->Attributes)
	{
		// Not SetHealth: the Mass binding runs InitializeAttributes once more AFTER this spawn and put
		// the site back to the building's FULL health (12.11.2026). The fraction survives that reset.
		NewConstruction->ApplySpawnHealthFraction(FMath::Max(Progress, 0.05f), FMath::Max(Progress, 0.05f));
		NewConstruction->OpenHealthWidget = true;
		NewConstruction->bShowLevelOnly = false;
		NewConstruction->UpdateWidget();
		LastAppliedBuildProgress = FMath::Max(Progress, 0.05f);
	}
	return NewConstruction;
}
