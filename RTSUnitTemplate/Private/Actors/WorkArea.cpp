// Copyright 2023 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.

#include "Actors/WorkArea.h"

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


namespace
{
	/**
	 * 1 = build areas of a foreign team follow the fog of war.
	 * 0 = the old behaviour (always drawn), kept so the two states can be measured against each other.
	 */
	static int32 GRTSFogHidesWorkAreas = 1;
	static FAutoConsoleVariableRef CVarRTSFogHidesWorkAreas(
		TEXT("rts.fow.workareas"),
		GRTSFogHidesWorkAreas,
		TEXT("Hide foreign build areas the local alliance cannot currently see. 0 = always visible (pre-fix behaviour)."),
		ECVF_Default);

	/**
	 * Aggregated over all areas, so the log gets one line per interval instead of one per actor.
	 *
	 * Deliberately counted in accumulated delta time rather than against the world clock: a static
	 * holding a world timestamp survives the PIE session that produced it, while the clock restarts
	 * at zero - the report would then sit in the future forever and never fire again.
	 */
	struct FWorkAreaFogDiag
	{
		float  ReportTimer        = 0.f;
		uint64 LastFrame          = 0;
		int32  SamplesForeign     = 0;   // foreign build areas sampled
		int32  SamplesInFog       = 0;   // ... of those, standing outside the local alliance's vision
		double SecondsInFog       = 0.0; // actor-seconds spent in fog
		double SecondsShownInFog  = 0.0; // ... of those, actor-seconds actually rendered
	};
	static FWorkAreaFogDiag GWorkAreaFogDiag;

	static constexpr float WorkAreaFogReportInterval = 20.f;
}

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
		DiagGeburtszeit = W->GetTimeSeconds();
	}
	// A growing place keeps the full amount its spawner gave it - it may start empty (AResourceGameMode spawns
	// the procedural places before the world's BeginPlay, so this runs after that).
	if (!bRegrows)
	{
		MaxAvailableResourceAmount = AvailableResourceAmount;
	}
	OriginalActorScale = GetActorScale3D();
	SetReplicateMovement(false);

	// Im Level platzierte Flaechen tragen ihren eigenen Wert und bekommen keinen vom Platzieren durch den
	// Spieler (SpawnWorkAreaReplicated) - ein leerer ConstructionUnitClass nimmt deshalb den des Blueprints,
	// sonst scheitert die Uebergabe (bConstructionUnitBuildsAlone) und der Arbeiter baut selbst weiter.
	if (HasAuthority() && !ConstructionUnitClass)
	{
		if (const AWorkArea* Vorgabe = GetClass()->GetDefaultObject<AWorkArea>())
		{
			ConstructionUnitClass = Vorgabe->ConstructionUnitClass;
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

	UE_LOG(LogTemp, Warning, TEXT("[WorkArea] %s removed: orphaned %.0fs (AI team %d, wasClaimed=%d, started=%d, refunded=%d)."),
	       *GetName(), AiOrphanElapsed, TeamId, bAiOrphanWasClaimed ? 1 : 0, StartedBuilding ? 1 : 0, IsPaid ? 1 : 0);

	// Der Arbeiter wurde fuer diese Flaeche verbraucht - bricht der Bau ab, bekommt das Team ihn
	// zurueck. Sonst kostet jeder verworfene Bauauftrag dauerhaft einen Arbeiter.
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

	UE_LOG(LogTemp, Warning, TEXT("[WorkArea] %s abandoned after %.0fs (team %d, refunded=%d)."),
	       *GetName(), AbandonTimeoutSeconds, TeamId, IsPaid ? 1 : 0);

	// Der Arbeiter wurde fuer diese Flaeche verbraucht - bricht der Bau ab, bekommt das Team ihn
	// zurueck. Sonst kostet jeder verworfene Bauauftrag dauerhaft einen Arbeiter.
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

	// Versteckt gehalten, solange gebaut wird: setzt etwas auf dem Client das Mesh wieder sichtbar
	// (Ablegen, Fog, Bau-Einheit), holt es hier sofort zurueck. Nur ein Vergleich je Tick.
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

void AWorkArea::UpdateFogVisibility(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World) return;

	// A dedicated server draws nothing and keeps no fog mask - there is nothing to decide here.
	if (World->GetNetMode() == NM_DedicatedServer) return;

	// Resource areas belong to the map and stay visible; this gate is about planned build sites.
	if (Type != WorkAreaData::BuildArea && Type != WorkAreaData::Base) return;

	FogCheckTimer += DeltaTime;
	if (FogCheckTimer < FogCheckInterval) return;
	const float Elapsed = FogCheckTimer;
	FogCheckTimer = 0.f;

	// The report is advanced by whichever area runs first in a frame, so the interval stays wall
	// clock and does not scale with the number of areas alive.
	const bool bFirstThisFrame = (GWorkAreaFogDiag.LastFrame != GFrameCounter);
	if (bFirstThisFrame)
	{
		GWorkAreaFogDiag.LastFrame = GFrameCounter;
		// The frame's own delta, not this actor's accumulated interval: every area carries its own
		// timer, so whichever ran first contributed a value that had nothing to do with the frame
		// and the report fired far too early.
		GWorkAreaFogDiag.ReportTimer += World->GetDeltaSeconds();
	}

	ACustomControllerBase* LocalPC = nullptr;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController())
		{
			LocalPC = Cast<ACustomControllerBase>(PC);
			break;
		}
	}
	if (!LocalPC)
	{
		ApplyFogHidden(false);   // no local view to judge with - never hide on a guess
		return;
	}

	// A neutral area (TeamId 0) is placed by the level, not planned by a team - always visible.
	// So is anything the local alliance owns, and everything at all for a spectator (team 0).
	int64 AllianceMask = LocalPC->AlliedTeamsMask;
	if (AllianceMask == 0 && LocalPC->SelectableTeamId != 0)
	{
		AllianceMask = (1LL << LocalPC->SelectableTeamId);
	}
	const bool bAlwaysVisible =
		   (TeamId == 0)
		|| (LocalPC->SelectableTeamId == 0)
		|| (TeamId == LocalPC->SelectableTeamId)
		|| ((AllianceMask & (1LL << TeamId)) != 0);

	if (bAlwaysVisible)
	{
		ApplyFogHidden(false);
		return;
	}

	AFogActor* Fog = CachedFogActor.Get();
	if (!Fog)
	{
		AFogActor* AnyFog = nullptr;
		for (TActorIterator<AFogActor> It(World); It; ++It)
		{
			AnyFog = *It;
			if (AnyFog->TeamId == LocalPC->SelectableTeamId)
			{
				Fog = AnyFog;
				break;
			}
		}
		if (!Fog) Fog = AnyFog;   // single-fog levels do not tag a team
		if (!Fog)
		{
			ApplyFogHidden(false);   // level without fog of war
			return;
		}
		CachedFogActor = Fog;
	}

	const bool bRevealed = Fog->IsWorldPositionRevealed(GetActorLocation());

	++GWorkAreaFogDiag.SamplesForeign;
	if (!bRevealed)
	{
		++GWorkAreaFogDiag.SamplesInFog;
		GWorkAreaFogDiag.SecondsInFog += Elapsed;
		if (!GRTSFogHidesWorkAreas)
		{
			GWorkAreaFogDiag.SecondsShownInFog += Elapsed;
		}
	}

	ApplyFogHidden(GRTSFogHidesWorkAreas != 0 && !bRevealed);

	if (bFirstThisFrame && GWorkAreaFogDiag.ReportTimer >= WorkAreaFogReportInterval)
	{
		const float Share = GWorkAreaFogDiag.SamplesForeign > 0
			? 100.f * float(GWorkAreaFogDiag.SamplesInFog) / float(GWorkAreaFogDiag.SamplesForeign)
			: 0.f;
		UE_LOG(LogTemp, Warning,
			TEXT("[FogWorkArea] gate=%d  foreign samples=%d  in fog=%d (%.0f%%)  actor-seconds in fog=%.1f  of those rendered=%.1f"),
			GRTSFogHidesWorkAreas, GWorkAreaFogDiag.SamplesForeign, GWorkAreaFogDiag.SamplesInFog, Share,
			GWorkAreaFogDiag.SecondsInFog, GWorkAreaFogDiag.SecondsShownInFog);

		GWorkAreaFogDiag.ReportTimer = 0.f;
		GWorkAreaFogDiag.SamplesForeign = 0;
		GWorkAreaFogDiag.SamplesInFog = 0;
		GWorkAreaFogDiag.SecondsInFog = 0.0;
		GWorkAreaFogDiag.SecondsShownInFog = 0.0;
	}
}

void AWorkArea::ApplyFogHidden(bool bHide)
{
	if (bFogHidden == bHide) return;
	bFogHidden = bHide;

	// Ueber die KOMPONENTEN und nicht ueber SetActorHiddenInGame - der Unterschied ist die
	// Replikation.
	//
	// Nebelsichtbarkeit ist eine Entscheidung PRO ZUSCHAUER: zwei Spieler in verschiedenen Teams
	// muessen dieselbe Baustelle unterschiedlich sehen. AActor::bHidden ist aber ein Wert pro
	// AKTOR und in Actor.h als `Replicated` deklariert - was der Server schreibt, bekommen alle.
	// Beim Dedicated Server war das fatal: BeginPlay versteckt jede Baustelle, und die einzige
	// Ruecknahmestelle (UpdateFogVisibility) steigt fuer NM_DedicatedServer aus - zu Recht, denn
	// ohne Rendering gibt es keine Nebelmaske. Der Server hielt bHidden dauerhaft fest und
	// schickte es an jeden Client.
	//
	// Ein Versuch, das ueber DISABLE_REPLICATED_PRIVATE_PROPERTY(AActor, bHidden) zu loesen und
	// SetActorHiddenInGame zu behalten, hat NICHT gewirkt - die Baustellen blieben unsichtbar.
	// USceneComponent::bHiddenInGame traegt dagegen keinen Replicated-Vermerk und bleibt lokal.
	//
	// Die urspruengliche Eigenschaft bleibt erhalten: der Schalter liegt UEBER der Sichtbarkeit,
	// die das Blueprint beim Baubeginn selbst setzt (das nutzt bVisible, nicht bHiddenInGame).
	// Die Kollision bleibt unberuehrt, der ECC_Visibility-Klickkanal funktioniert weiter.
	//
	// SetHiddenInGame(..., Propagate) allein reicht NICHT: es UEBERSCHREIBT das Flag jedes Kindes
	// (SceneComponent.cpp) und loeschte damit das bHiddenInGame=true, das die TriggerCapsule aus
	// UShapeComponent mitbringt - die Kollisionskapsel wurde im Spiel sichtbar. Deshalb wird der
	// Ausgangszustand jeder Komponente einmal gemerkt und beim Aufdecken wiederhergestellt,
	// statt ihn pauschal auf "sichtbar" zu setzen.
	TInlineComponentArray<USceneComponent*> Komponenten;
	GetComponents(Komponenten);

	if (!bFogEigenzustandGemerkt)
	{
		FogEigenzustand.Reset();
		for (USceneComponent* K : Komponenten)
		{
			if (K) FogEigenzustand.Add(K, K->bHiddenInGame);
		}
		bFogEigenzustandGemerkt = true;
	}

	for (USceneComponent* K : Komponenten)
	{
		if (!K) continue;
		// Beim Verstecken alles aus; beim Aufdecken zurueck auf das, was die Komponente selbst
		// wollte. Nach dem Merken hinzugekommene Komponenten kennen wir nicht - die gelten als
		// sichtbar, was dem alten Verhalten von SetActorHiddenInGame entspricht.
		const bool* Eigen = FogEigenzustand.Find(K);
		K->SetHiddenInGame(bHide ? true : (Eigen ? *Eigen : false), /*bPropagateToChildren=*/false);
	}
}

void AWorkArea::HideWhenFinishedBuildingVisible()
{
	// Allies: bridge the hand-off gap. At 100 % the template destroys the construction site (and with it our
	// risen RiseMesh) at once, while the finished building only draws a few frames later (Mass init, fog).
	// With bHideMeshOnBuildStart the area's own mesh is hidden too, so nothing stood there and the building
	// blinked away. Show the placeholder once more, with its own asset materials (no ghost/MID look) - it is
	// the same mesh at the same spot as the risen site. The code below hides it as soon as the building draws.
	if (bMeshHiddenByBuildStart && Mesh)
	{
		bMeshHiddenByBuildStart = false;   // also stops Tick from hiding it again
		Mesh->EmptyOverrideMaterials();
		Mesh->SetVisibility(true, /*bPropagateToChildren=*/false);
	}

	// Sichtbar gezeichnet = der Placement-Prozessor hat eine Visual-Instanz des Gebaeudes einmal sichtbar
	// gesetzt (bWasVisible). Bei Skeletal-Einheiten genuegt der sichtbare Aktor.
	bool bGebaeudeSichtbar = false;
	if (const AMassUnitBase* MassGebaeude = Cast<AMassUnitBase>(FinishedBuilding))
	{
		if (MassGebaeude->bUseSkeletalMovement)
		{
			bGebaeudeSichtbar = !MassGebaeude->IsHidden();
		}
		else if (const FMassUnitVisualFragment* Visual = MassGebaeude->GetVisualFragment())
		{
			for (const FMassUnitVisualInstance& Instanz : Visual->VisualInstances)
			{
				if (Instanz.bWasVisible)
				{
					bGebaeudeSichtbar = true;
					break;
				}
			}
		}
	}
	else
	{
		bGebaeudeSichtbar = FinishedBuilding && !FinishedBuilding->IsHidden();
	}

	if (!bGebaeudeSichtbar)
	{
		return;
	}

	bHiddenForFinishedBuilding = true;
	if (RootComponent)
	{
		RootComponent->SetVisibility(false, /*bPropagateToChildren=*/true);
	}
}

void AWorkArea::SetStartedBuilding(bool bNewStarted)
{
	// Nur der Server schreibt den Zustand. Der Tick laeuft auch auf Clients und setzte dort
	// StartedBuilding lokal zurueck (Building ist nicht repliziert, also auf dem Client immer leer) -
	// das holte das ausgeblendete Mesh auf dem Client sofort wieder hervor (Dedicated Server, 02.10.2026).
	// Clients bekommen den Wert ausschliesslich ueber OnRep_StartedBuilding.
	if (!HasAuthority())
	{
		return;
	}
	if (StartedBuilding == bNewStarted)
	{
		return;
	}
	StartedBuilding = bNewStarted;
	ApplyStartedBuildingVisuals();
}

void AWorkArea::OnRep_StartedBuilding()
{
	ApplyStartedBuildingVisuals();
}

void AWorkArea::ApplyStartedBuildingVisuals()
{
	if (bHideMeshOnBuildStart && Mesh)
	{
		if (StartedBuilding)
		{
			// Immer verstecken und merken - nicht nur, wenn das Mesh gerade sichtbar ist. War es in dem
			// Moment aus anderem Grund aus, blieb der Merker sonst leer und nichts hielt es spaeter versteckt.
			Mesh->SetVisibility(false, /*bPropagateToChildren=*/false);
			bMeshHiddenByBuildStart = true;
		}
		else if (bMeshHiddenByBuildStart)
		{
			Mesh->SetVisibility(true, /*bPropagateToChildren=*/false);
			bMeshHiddenByBuildStart = false;
		}
	}
	OnBuildStarted(StartedBuilding);
}

void AWorkArea::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Hier stand einmal DISABLE_REPLICATED_PRIVATE_PROPERTY(AActor, bHidden), um bHidden aus der
	// Replikation zu nehmen und SetActorHiddenInGame behalten zu koennen. Das hat NICHT gewirkt -
	// die Baustellen blieben beim Dedicated Server unsichtbar. Die Loesung sitzt jetzt in
	// ApplyFogHidden, das gar kein repliziertes Flag mehr anfasst.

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

void AWorkArea::OnOverlapBegin(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    // Early return if OtherActor is not a AWorkingUnitBase
    AWorkingUnitBase* Worker = Cast<AWorkingUnitBase>(OtherActor);
    if (!Worker) return;

    // Since Worker is already AWorkingUnitBase, no need to cast again
    AUnitBase* UnitBase = Cast<AUnitBase>(Worker);
    if (!UnitBase) return;

    // Check for work area types that involve resource extraction
    bool isResourceExtractionArea = Type == WorkAreaData::Primary || Type == WorkAreaData::Secondary || 
                                     Type == WorkAreaData::Tertiary || Type == WorkAreaData::Rare ||
                                     Type == WorkAreaData::Epic || Type == WorkAreaData::Legendary;
    bool isValidStateForExtraction = UnitBase->GetUnitState() == UnitData::GoToResourceExtraction || 
                                     UnitBase->GetUnitState() == UnitData::Evasion;
	
	AResourceGameMode* ResourceGameMode = Cast<AResourceGameMode>(GetWorld()->GetAuthGameMode());

	if(!ResourceGameMode) return;

	bool CanAffordConstruction;
	
	if(IsPaid)
		CanAffordConstruction = true;
	else	
		CanAffordConstruction = Worker->BuildArea? ResourceGameMode->CanAffordConstruction(Worker->BuildArea->ConstructionCost, Worker->TeamId) : false;//Worker->BuildArea->CanAffordConstruction(Worker->TeamId, ResourceGameMode->NumberOfTeams,ResourceGameMode->TeamResources) : false;
	
    if (isResourceExtractionArea && isValidStateForExtraction && Worker->GetUnitState() != UnitData::GoToBuild)
    {
        HandleResourceExtractionArea(UnitBase);
    }
    else if (Type == WorkAreaData::Base && ResourceGameMode && Worker->GetUnitState() != UnitData::GoToBuild)
    {
        HandleBaseArea(Worker, UnitBase, ResourceGameMode, CanAffordConstruction);
    }
    else if (Type == WorkAreaData::BuildArea && ResourceGameMode)
    {
        HandleBuildArea(Worker, UnitBase, ResourceGameMode, CanAffordConstruction);
    }
}

void AWorkArea::HandleResourceExtractionArea(AUnitBase* UnitBase)
{

		if (this != UnitBase->ResourcePlace) return;

		// Final gate: whatever route set ResourcePlace, extraction never starts on a resource this
		// worker is not permitted to gather.
		if (!UnitBase->CanMineWorkArea(this)) return;

		// Enforce the per-resource worker cap: an overflow worker is reassigned/idled here (returns
		// false) instead of starting extraction.
		if (AWorkingUnitBase* Worker = Cast<AWorkingUnitBase>(UnitBase))
		{
			if (!ReserveMiningSlotOrReassign(Worker)) return;
		}

		UnitBase->UnitControlTimer = 0;
		UnitBase->ExtractingWorkResourceType = ConvertWorkAreaTypeToResourceType(Type);
		UnitBase->SetUnitState(UnitData::ResourceExtraction);
		StartedResourceExtraction();
}

void AWorkArea::HandleBaseArea(AWorkingUnitBase* Worker, AUnitBase* UnitBase, AResourceGameMode* ResourceGameMode, bool CanAffordConstruction)
{
	
			UnitBase->UnitControlTimer = 0;
			UnitBase->SetUEPathfinding = true;

			// Remove from current resource place while at base to allow better redistribution
			if (IsValid(Worker->ResourcePlace))
			{
				Worker->ResourcePlace->RemoveWorkerFromArray(Worker);
			}

			if (IsValid(Worker->BuildArea))
			{
				Worker->BuildArea->RemoveWorkerFromArray(Worker);
			}
	
			if(Worker->WorkResource)
			{
				//ResourceGameMode->ModifyTeamResourceAttributes(Worker->TeamId, Worker->WorkResource->ResourceType, Worker->WorkResource->Amount);
				ResourceGameMode->ModifyResource(Worker->WorkResource->ResourceType, Worker->TeamId, Worker->WorkResource->Amount);
				DespawnWorkResource(UnitBase->WorkResource);
			}
	
	
			if (!SwitchBuildArea(Worker, UnitBase, ResourceGameMode))
			{
				SwitchResourceArea(Worker, UnitBase, ResourceGameMode);
			}
	
	
}

void AWorkArea::SwitchResourceArea(AWorkingUnitBase* Worker, AUnitBase* UnitBase, AResourceGameMode* ResourceGameMode)
{
	if (!ResourceGameMode) return;

	// A held-but-depleted deposit (emptied without being destroyed, e.g. loaded from a save) is not
	// extractable. Release it up front - decrement our per-type worker slot (symmetric with the +1
	// paid on assignment) and forget it - so the logic below treats this worker as unassigned and
	// never re-registers it onto a dead deposit. GetAllResourcePlaces already filters such places.
	// Also release a deposit this worker is no longer permitted to mine (its MineableResourceTypes
	// changed, or no base of its team accepts that resource any more). Without this the "keep the
	// current resource" branch further down would pin the worker to a now-forbidden deposit forever.
	const bool bHoldsForbiddenPlace =
		IsValid(UnitBase->ResourcePlace) &&
		(!UnitBase->CanMineWorkArea(UnitBase->ResourcePlace) ||
		 !ResourceGameMode->CanTeamDeliverResourceType(UnitBase->TeamId, ConvertToResourceType(UnitBase->ResourcePlace->Type)));

	if (IsValid(UnitBase->ResourcePlace) && (UnitBase->ResourcePlace->AvailableResourceAmount <= 0.f || bHoldsForbiddenPlace))
	{
		ResourceGameMode->AddCurrentWorkersForResourceType(UnitBase->TeamId, ConvertToResourceType(UnitBase->ResourcePlace->Type), -1.0f);
		UnitBase->ResourcePlace->RemoveWorkerFromArray(Worker);
		UnitBase->ResourcePlace = nullptr;
	}

	const bool bWorkerDistributionSet = ResourceGameMode->IsWorkerDistributionSet(Worker->TeamId);

	TArray<AWorkArea*> AllWorkPlaces = ResourceGameMode->GetAllResourcePlaces(Worker);

	if (AllWorkPlaces.Num() == 0)
	{
		UnitBase->SetUEPathfinding = true;
		Worker->SetUnitState(UnitData::Idle);
		return;
	}

	const FVector BaseLocation = IsValid(UnitBase->Base) ? UnitBase->Base->GetActorLocation() : UnitBase->GetMassActorLocation();
	const float ClosestDistance = FVector::Dist(BaseLocation, AllWorkPlaces[0]->GetActorLocation());
	const float DistanceThreshold = ClosestDistance * ResourceGameMode->ResourceDistanceMultiplier;

	TArray<AWorkArea*> CloseWorkPlaces;
	for (AWorkArea* WorkPlace : AllWorkPlaces)
	{
		if (!IsValid(WorkPlace)) continue;
		const float WorkPlaceDistance = FVector::Dist(BaseLocation, WorkPlace->GetActorLocation());
		if (WorkPlaceDistance <= DistanceThreshold)
		{
			CloseWorkPlaces.Add(WorkPlace);
		}
	}

	if (CloseWorkPlaces.Num() == 0 && AllWorkPlaces.Num() > 0)
	{
		CloseWorkPlaces.Add(AllWorkPlaces[0]);
	}

	TArray<AWorkArea*> WorkPlacesForDistribution = bWorkerDistributionSet ? AllWorkPlaces : CloseWorkPlaces;

	AWorkArea* NewResourcePlace = ResourceGameMode->GetSuitableWorkAreaToWorker(Worker->TeamId, WorkPlacesForDistribution,
		IsValid(UnitBase->ResourcePlace) ? ConvertToResourceType(UnitBase->ResourcePlace->Type) : EResourceType::MAX);

	if (NewResourcePlace)
	{
		if(UnitBase->ResourcePlace && UnitBase->ResourcePlace->Type != NewResourcePlace->Type)
		{
			ResourceGameMode->AddCurrentWorkersForResourceType(UnitBase->TeamId, ConvertToResourceType(UnitBase->ResourcePlace->Type), -1.0f);
			ResourceGameMode->AddCurrentWorkersForResourceType(UnitBase->TeamId, ConvertToResourceType(NewResourcePlace->Type), +1.0f);
		}
		else if(!UnitBase->ResourcePlace)
		{
			ResourceGameMode->AddCurrentWorkersForResourceType(UnitBase->TeamId, ConvertToResourceType(NewResourcePlace->Type), +1.0f);
		}
		// SetResourcePlace, not a raw assignment: HandleBaseArea releases the old slot on the normal
		// route, but SwitchResourceArea is also reached from paths that did not (the AutoMining rescan,
		// a re-pick after the old deposit was destroyed). A raw assignment there left the worker in the
		// old node's Workers array and produced a phantom "N/Max".
		UnitBase->SetResourcePlace(NewResourcePlace, /*bRegisterOnNewPlace=*/true);
	}
	else if (!UnitBase->ResourcePlace)
	{
		// Fallback: pick the one with fewest workers from close list (extra workers)
		AWorkArea* BestFallback = nullptr;
		int32 LowestWorkerCount = INT_MAX;
		
		for (AWorkArea* WorkPlace : CloseWorkPlaces)
		{
			if (!IsValid(WorkPlace)) continue;

			// For extra workers (who fall back here), we ignore the distribution type check
			// as they should just pick any close resource that has space.
			
			const int32 WorkerCount = WorkPlace->Workers.Num();
			if (WorkerCount < LowestWorkerCount && WorkerCount < WorkPlace->MaxWorkerCount)
			{
				LowestWorkerCount = WorkerCount;
				BestFallback = WorkPlace;
			}
		}

		// No uncapped second fallback here: taking a node that is already at MaxWorkerCount only sends
		// the worker on a walk that ends in ReserveMiningSlotOrReassign bouncing it straight back.
		// Leaving BestFallback null idles the worker instead; the AutoMining rescan retries later.

		if (BestFallback)
		{
			ResourceGameMode->AddCurrentWorkersForResourceType(UnitBase->TeamId, ConvertToResourceType(BestFallback->Type), +1.0f);
			UnitBase->SetResourcePlace(BestFallback, /*bRegisterOnNewPlace=*/true);
		}
		else
		{
			UnitBase->SetUEPathfinding = true;
			Worker->SetUnitState(UnitData::Idle);
			return;
		}
	}
	else
	{
		// Even if keeping the same resource, re-register it since we removed it in HandleBaseArea
		if (IsValid(UnitBase->ResourcePlace))
		{
			UnitBase->ResourcePlace->AddWorkerToArray(Worker);
		}
	}

	UnitBase->SetUEPathfinding = true;
	Worker->SetUnitState(UnitData::GoToResourceExtraction);
	Worker->SwitchEntityTagByState(UnitData::GoToResourceExtraction, Worker->UnitStatePlaceholder);
}

bool AWorkArea::SwitchBuildArea(AWorkingUnitBase* Worker, AUnitBase* UnitBase, AResourceGameMode* ResourceGameMode)
{
	if (!HasAuthority()) return false;
	// A worker that still carries an unfinished build area RESUMES it instead of re-rolling.
	// ABuildingBase::HandleBaseArea unregisters the worker from its area right before calling in here, and
	// GetClosestBuildPlaces hides every area with PlannedBuilding=true - including this worker's own. So
	// whenever nothing else happened to be free, the worker silently dropped the job it already had, and
	// the area was left behind with PlannedBuilding=true forever: invisible to every future worker, no
	// builder, never built. Measured: 15 of 21 areas removed by the orphan cleanup carried exactly this
	// signature (wasClaimed=1, started=0 - a worker had been assigned and nothing was ever built).
	if (IsValid(Worker->BuildArea)
		&& !Worker->BuildArea->IsExtensionArea
		&& !Worker->BuildArea->bFinalBuildingSpawned
		&& !IsValid(Worker->BuildArea->Building)
		&& (Worker->BuildArea->TeamId == 0 || Worker->BuildArea->TeamId == Worker->TeamId))
	{
		AWorkArea* Existing = Worker->BuildArea;
		Worker->ReleaseResourcePlace();
		Existing->PlannedBuilding = true;
		Existing->AddWorkerToArray(Worker);
		UnitBase->SetUEPathfinding = true;
		Worker->SetUnitState(UnitData::GoToBuild);
		Worker->SwitchEntityTagByState(UnitData::GoToBuild, Worker->UnitStatePlaceholder);
		return true;
	}

	TArray<AWorkArea*> BuildAreas = ResourceGameMode->GetClosestBuildPlaces(Worker);

	// Keep only the three closest candidates - but SHRINK ONLY. SetNum(3) also PADS with nullptr when
	// fewer than three are available, and GetRandomClosestWorkArea returns whatever slot it draws. With
	// a single free build area the worker was therefore turned away two times out of three although the
	// area was right in front of it: BuildArea=nullptr, walk back to base, try again. That is the
	// "workers get sent back and forth instead of gathering" report, and it also produced build areas
	// that never got a builder at all.
	if (BuildAreas.Num() > 3)
	{
		BuildAreas.SetNum(3);
	}

	AWorkArea* SelectedArea = ResourceGameMode->GetRandomClosestWorkArea(BuildAreas);

	// [Bauwahl] Der Arbeiter sieht nur die drei naechstgelegenen Flaechen und wuerfelt darunter.
	// Genau hier entscheidet sich, ob eine Gebaeudeklasse je gebaut wird - eine Flaeche, die nie
	// unter die ersten drei kommt, bekommt nie einen Arbeiter, egal wie oft sie gesetzt wird.
	{
		FString Kandidaten;
		for (const AWorkArea* K : BuildAreas)
		{
			Kandidaten += FString::Printf(TEXT("%s "), K ? *K->GetClass()->GetName() : TEXT("<leer>"));
		}
		UE_LOG(LogTemp, Warning, TEXT("[Bauwahl] Team=%d Kandidaten=[%s] gewaehlt=%s"),
			Worker->TeamId, *Kandidaten,
			SelectedArea ? *SelectedArea->GetClass()->GetName() : TEXT("<keine>"));
	}

	if (!SelectedArea || SelectedArea->IsExtensionArea)
	{
		Worker->BuildArea = nullptr;
		return false;
	}

	bool CanAffordConstruction;
	if(IsPaid)
		CanAffordConstruction = true;
	else	
		CanAffordConstruction = ResourceGameMode->CanAffordConstruction(SelectedArea->ConstructionCost, Worker->TeamId);

	bool AreaIsForTeam = (SelectedArea->TeamId == 0) || (Worker->TeamId == SelectedArea->TeamId);

	if(CanAffordConstruction && AreaIsForTeam)
	{
		// Only if no one is working there yet, or we can add more workers
		bool bCanWork = false;
		if (SelectedArea->Workers.Num() == 0 && !SelectedArea->PlannedBuilding)
		{
			SelectedArea->PlannedBuilding = true;
			SelectedArea->ControlTimer = 0.f;
			bCanWork = true;
		}
		else if (SelectedArea->AllowAddingWorkers && SelectedArea->Workers.Num() < SelectedArea->MaxWorkerCount)
		{
			bCanWork = true;
		}

		if (bCanWork)
		{
			// Leaving to build means it stops mining, so give the deposit's slot back. SendWorkerToWorkArea
			// (the explicit player order) already did this; this auto-assignment path - the one the AI takes
			// via ReachedBase - never did. The worker stayed registered on its deposit forever, which is why
			// nodes kept showing "1/3" for workers that had long since walked off, and why the slots filled
			// up with phantoms until nobody could mine there any more.
			Worker->ReleaseResourcePlace();

			Worker->BuildArea = SelectedArea;
			SelectedArea->AddWorkerToArray(Worker); // Reserve early
			UnitBase->SetUEPathfinding = true;
			Worker->SetUnitState(UnitData::GoToBuild);
			Worker->SwitchEntityTagByState(UnitData::GoToBuild, Worker->UnitStatePlaceholder);
			return true;
		}
		else
		{
		}
	}
	
	Worker->BuildArea = nullptr;
	return false;
}

void AWorkArea::HandleBuildArea(AWorkingUnitBase* Worker, AUnitBase* UnitBase, AResourceGameMode* ResourceGameMode, bool CanAffordConstruction)
{
		
		if(!ResourceGameMode || !Worker) return; // Exit if the cast fails or game mode is not set

		bool AreaIsForTeam = false;
		if (Worker->BuildArea)
		{
			AreaIsForTeam = 
				(Worker->BuildArea->TeamId == 0) || 
				(Worker->TeamId == Worker->BuildArea->TeamId);
		}

		if(this == Worker->BuildArea && !IsExtensionArea && CanAffordConstruction && Building == nullptr && !StartedBuilding && AreaIsForTeam)
		{
			if (Workers.Num() >= MaxWorkerCount && !Workers.Contains(Worker))
			{
				SwitchBuildArea(Worker, UnitBase, ResourceGameMode);
				return;
			}

			SetStartedBuilding(true);
			StartedBuild();


			if(!IsPaid)
			{
				ResourceGameMode->ModifyResource(EResourceType::Primary, Worker->TeamId, -Worker->BuildArea->ConstructionCost.PrimaryCost);
				ResourceGameMode->ModifyResource(EResourceType::Secondary, Worker->TeamId, -Worker->BuildArea->ConstructionCost.SecondaryCost);
				ResourceGameMode->ModifyResource(EResourceType::Tertiary, Worker->TeamId, -Worker->BuildArea->ConstructionCost.TertiaryCost);
				ResourceGameMode->ModifyResource(EResourceType::Rare, Worker->TeamId, -Worker->BuildArea->ConstructionCost.RareCost);
				ResourceGameMode->ModifyResource(EResourceType::Epic, Worker->TeamId, -Worker->BuildArea->ConstructionCost.EpicCost);
				ResourceGameMode->ModifyResource(EResourceType::Legendary, Worker->TeamId, -Worker->BuildArea->ConstructionCost.LegendaryCost);
			}
			
			UnitBase->UnitControlTimer = 0;
			UnitBase->SetUEPathfinding = true;
			if (UnitBase->BuildArea)
			{
				UnitBase->CastTime = UnitBase->BuildArea->BuildTime;
			}

			// Uebergabe an die ConstructionUnit. Ab hier haengt der Bau nicht mehr am Arbeiter -
			// siehe bConstructionUnitBuildsAlone. Der Umweg ueber IsExtensionArea ist Absicht: das
			// ist genau der Schalter, den der Fortschrittspfad ohnehin abfragt, und der
			// Extension-Weg ist erprobt. Kein zweiter Mechanismus fuer dieselbe Sache.
			if (bConstructionUnitBuildsAlone)
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[Bauuebergabe] %s: Ankunft, Klasse=%s -> Uebergabe wird versucht."),
					*GetName(), *GetNameSafe(ConstructionUnitClass));

				if (ConstructionUnitClass && UebergebeAnConstructionUnit(Worker))
				{
					return;
				}

				UE_LOG(LogTemp, Warning,
					TEXT("[Bauuebergabe] %s: FEHLGESCHLAGEN - der Arbeiter baut wie bisher weiter."),
					*GetName());
			}

			UnitBase->SetUnitState(UnitData::Build);
		}else if (this == Worker->BuildArea && (Building != nullptr || !StartedBuilding) && CanAffordConstruction)
		{
			SwitchBuildArea(Worker, UnitBase, ResourceGameMode);
		}else if (this == Worker->BuildArea && StartedBuilding && Building == nullptr && !bFinalBuildingSpawned
			&& !IsExtensionArea && !bConstructionUnitBuildsAlone && AllowAddingWorkers
			&& (Workers.Contains(Worker) || MaxWorkerCount <= 0 || Workers.Num() < MaxWorkerCount))
		{
			// A helper for a site that is already being built: it joins. Its own arrival (GoToBuild -> Build signal)
			// starts the build cast and the build processor speeds the site up per extra worker. This overlap comes
			// earlier - at the edge of the area - and the branch below used to throw every helper out again
			// ("someone else already builds"), so several workers sent to one site ended with one builder
			// (reported 10.12.2026). Paid already at the start, nothing to charge here.
			AddWorkerToArray(Worker);
		}else if(this == Worker->BuildArea &&  Worker->GetUnitState() != UnitData::Build)
		{
			UnitBase->SetUEPathfinding = true;
			// This worker cannot build here (unaffordable / someone else already builds). Drop the area, otherwise
			// the worker processors send it straight back to GoToBuild and it shuttles between here and the base.
			RemoveWorkerFromArray(Worker);
			Worker->BuildArea = nullptr;
			if(Worker->WorkResource)
			{
				Worker->SetUnitState(UnitData::GoToBase);
				Worker->SwitchEntityTagByState(UnitData::GoToBase, Worker->UnitStatePlaceholder);
			}
			else
			{
				Worker->SetUnitState(UnitData::GoToResourceExtraction);
				Worker->SwitchEntityTagByState(UnitData::GoToResourceExtraction, Worker->UnitStatePlaceholder);
			}
		}

}

EResourceType AWorkArea::ConvertWorkAreaTypeToResourceType(WorkAreaData::WorkAreaType WorkAreaType)
{
    switch (WorkAreaType)
    {
    case WorkAreaData::Primary: return EResourceType::Primary;
    case WorkAreaData::Secondary: return EResourceType::Secondary;
    case WorkAreaData::Tertiary: return EResourceType::Tertiary;
    case WorkAreaData::Rare: return EResourceType::Rare;
    case WorkAreaData::Epic: return EResourceType::Epic;
    case WorkAreaData::Legendary: return EResourceType::Legendary;
    default: return EResourceType::Primary; // Assuming EResourceType::None exists for error handling
    }
}


void AWorkArea::DespawnWorkResource(AWorkResource* WorkResource)
{
	if (WorkResource != nullptr)
	{
		WorkResource->Destroy();
		WorkResource = nullptr;
		//WorkResource->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
}

void AWorkArea::Multicast_SetScale_Implementation(FVector NewScale)
{
	SetActorScale3D(OriginalActorScale * NewScale);
}

void AWorkArea::OnRep_Depleted()
{
	SetActorHiddenInGame(bDepleted);
	SetActorEnableCollision(!bDepleted);
}

void AWorkArea::SetDepleted(bool bInDepleted)
{
	bDepleted = bInDepleted;
	OnRep_Depleted();
	ForceNetUpdate();
}

void AWorkArea::HandleDepleted()
{
	if (!HasAuthority())
	{
		return;
	}
	if (!bRegrows)
	{
		Destroy();
		return;
	}
	// The workers on it look for another place; the place itself waits, invisible, until it has grown.
	for (int32 i = Workers.Num() - 1; i >= 0; --i)
	{
		if (AWorkingUnitBase* Worker = Workers[i])
		{
			RemoveWorkerFromArray(Worker);
		}
	}
	AvailableResourceAmount = 0.f;
	SetDepleted(true);
}

void AWorkArea::AddResourceAmount(float Amount)
{
	if (!HasAuthority() || Amount <= 0.f)
	{
		return;
	}
	AvailableResourceAmount = FMath::Min(MaxAvailableResourceAmount, AvailableResourceAmount + Amount);
	if (bDepleted && AvailableResourceAmount > 0.f)
	{
		SetDepleted(false);
	}
	if (ShrinkResource)
	{
		const float Ratio = MaxAvailableResourceAmount > KINDA_SMALL_NUMBER ? AvailableResourceAmount / MaxAvailableResourceAmount : 0.f;
		Multicast_SetScale(FVector(FMath::Lerp(0.4f, 1.0f, FMath::Clamp(Ratio, 0.f, 1.f))));
	}
}

bool AWorkArea::IsPlacementAllowed_Implementation(FText& OutReason)
{
    // Default: no extra rule. Projects override this in a child class.
    return true;
}

void AWorkArea::TemporarilyChangeMaterial()
{
    // Ensure the Mesh component and the temporary material are valid
    if (!Mesh || !TemporaryHighlightMaterial)
    {
        UE_LOG(LogTemp, Warning, TEXT("AWorkArea::TemporarilyChangeMaterial: Mesh or TemporaryHighlightMaterial is not set."));
        return;
    }

    // If a revert timer is already active, clear it. This handles rapidly calling the function.
    GetWorld()->GetTimerManager().ClearTimer(ChangeMaterialTimerHandle);

    // If we haven't stored the original material yet, store it now.
    // This prevents overwriting the true original material if the function is called multiple times.
    if (!OriginalMaterial)
    {
        // We assume the material is on element index 0.
        OriginalMaterial = Mesh->GetMaterial(0); 
    }
    
    // Apply the temporary material
    Mesh->SetMaterial(0, TemporaryHighlightMaterial);

    // Dauer aus der Einstellung statt fest verdrahtet - siehe HighlightDuration.
    const float RevertDelay = FMath::Max(0.05f, HighlightDuration);
    GetWorld()->GetTimerManager().SetTimer(
        ChangeMaterialTimerHandle,      // The handle to manage this timer
        this,                           // The object to call the function on
        &AWorkArea::RevertMaterial,     // The function to call
        RevertDelay,                    // The delay in seconds
        false                           // Do not loop
    );
}

/**
 * Reverts the material back to the one stored in OriginalMaterial.
 */
void AWorkArea::RevertMaterial()
{
    // Den laufenden Zeitgeber mit abraeumen. Sonst feuert er nach einem vorgezogenen
    // Zuruecksetzen (z.B. beim Ablegen) ein zweites Mal und setzt ein inzwischen gueltiges
    // Material erneut zurueck.
    if (UWorld* W = GetWorld())
    {
        W->GetTimerManager().ClearTimer(ChangeMaterialTimerHandle);
    }

    // Ensure the Mesh and the stored OriginalMaterial are still valid
    if (Mesh && OriginalMaterial)
    {
        // Apply the original material back to the mesh
        Mesh->SetMaterial(0, OriginalMaterial);
    }
    else
    {
        UE_LOG(LogTemp, Log, TEXT("AWorkArea::RevertMaterial: Could not revert material as Mesh or OriginalMaterial is no longer valid."));
    }
    
    // Clear the stored material pointer now that we are done with it.
    // This makes the logic in TemporarilyChangeMaterial correct for the next time it's called.
    OriginalMaterial = nullptr;

    // It's good practice to clear the handle after the timer has finished its job.
    GetWorld()->GetTimerManager().ClearTimer(ChangeMaterialTimerHandle);
}

void AWorkArea::EnableMID()
{
	if (!bMIDEnabled)
	{
		bMIDEnabled = true;
		SetupMID();
	}
}

void AWorkArea::OnRep_MIDEnabled()
{
	SetupMID();
}

void AWorkArea::SetupMID()
{
	// Das Bau-Material kommt beim Baustart (EnableMID) - auf jedem Client zuverlaessig ueber
	// OnRep_MIDEnabled. Flaechen, die beim Baustart verschwinden sollen (Xeno), verstecken sich
	// deshalb auch hier und nicht nur ueber StartedBuilding (Dedicated Server, 16.10.2026).
	if (bHideMeshOnBuildStart && Mesh)
	{
		Mesh->SetVisibility(false, /*bPropagateToChildren=*/false);
		bMeshHiddenByBuildStart = true;
	}

	if (Mesh && !WorkAreaMID)
	{
		UMaterialInterface* SourceMaterial = BuildMaterial ? BuildMaterial : Mesh->GetMaterial(0);
		if (SourceMaterial)
		{
			WorkAreaMID = Mesh->CreateDynamicMaterialInstance(0, SourceMaterial);
			WorkAreaMID->SetScalarParameterValue(OffsetParameterName, OffsetParameterValue);
			if (BaseTexParameterValue)
				WorkAreaMID->SetTextureParameterValue(BaseTexParameterName, BaseTexParameterValue);
			if (MetallicTexParameterValue)
				WorkAreaMID->SetTextureParameterValue(MetallicTexParameterName, MetallicTexParameterValue);
			if (NormalTexParameterValue)
				WorkAreaMID->SetTextureParameterValue(NormalTexParameterName, NormalTexParameterValue);
			if (SpecTexParameterValue)
				WorkAreaMID->SetTextureParameterValue(SpecTexParameterName, SpecTexParameterValue);
			if (BuildColorTint.A > 0.f)
				WorkAreaMID->SetVectorParameterValue(ColorTintParameterName, BuildColorTint);
			if (!GetWorld()->GetTimerManager().IsTimerActive(ChangeMaterialTimerHandle))
			{
				Mesh->SetMaterial(0, WorkAreaMID);
			}
			else
			{
				OriginalMaterial = WorkAreaMID;
			}
		}

		// Further slots (merged meshes): the same build material, with the textures of that slot.
		const int32 SlotCount = FMath::Min(AdditionalSlotTextures.Num(), Mesh->GetNumMaterials() - 1);
		for (int32 i = 0; i < SlotCount; ++i)
		{
			const int32 Slot = i + 1;
			UMaterialInterface* SlotSource = BuildMaterial ? BuildMaterial : Mesh->GetMaterial(Slot);
			if (!SlotSource)
			{
				continue;
			}
			const FWorkAreaSlotTextures& Tex = AdditionalSlotTextures[i];
			UMaterialInstanceDynamic* SlotMID = Mesh->CreateDynamicMaterialInstance(Slot, SlotSource);
			SlotMID->SetScalarParameterValue(OffsetParameterName, OffsetParameterValue);
			if (Tex.Base)
				SlotMID->SetTextureParameterValue(BaseTexParameterName, Tex.Base);
			if (Tex.Metallic)
				SlotMID->SetTextureParameterValue(MetallicTexParameterName, Tex.Metallic);
			if (Tex.Normal)
				SlotMID->SetTextureParameterValue(NormalTexParameterName, Tex.Normal);
			if (Tex.Spec)
				SlotMID->SetTextureParameterValue(SpecTexParameterName, Tex.Spec);
			if (BuildColorTint.A > 0.f)
				SlotMID->SetVectorParameterValue(ColorTintParameterName, BuildColorTint);
			AdditionalSlotMIDs.Add(SlotMID);
		}
	}
}

void AWorkArea::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Allies: a cancelled, refused or finished site gives its ground back on every machine.
	RemoveSiteObstacleLocal();

	// [Bauweg] Stufe 2.5: Bilanz je Baustelle. Eine Flaeche, die ohne Gebaeude verschwindet, hat
	// entweder nie einen Arbeiter gesehen (dann liegt es an der Zuweisung) oder doch (dann am Weg
	// oder am Abbruch). Nur mit dieser Unterscheidung ist die 9-Prozent-Quote zu erklaeren.
	if (HasAuthority() && ConstructionCost.PrimaryCost + ConstructionCost.SecondaryCost > 0.f)
	{
		const UWorld* W = GetWorld();
		const float Lebensdauer = (W && DiagGeburtszeit >= 0.f) ? (W->GetTimeSeconds() - DiagGeburtszeit) : -1.f;

		UE_LOG(LogTemp, Warning,
			TEXT("[Bauweg] Team=%d Flaeche ENDE: %s fertig=%d ArbeiterMax=%d ArbeiterJetzt=%d Lebensdauer=%.0fs Grund=%d"),
			TeamId, *GetName(), bFinalBuildingSpawned ? 1 : 0, DiagMaxWorkers, Workers.Num(),
			Lebensdauer, (int32)EndPlayReason);

		// [Bauweg] WER zerstoert eine Flaeche, die gerade erst entstanden ist?
		//
		// Gemessen am 18.08.: von 32 gefeuerten LaravalPod-Regeln wurden nur 20 zu einem Bauplatz, und
		// JEDE gescheiterte Flaeche trug dieselbe Signatur - ArbeiterMax=0, Lebensdauer≈0s, Grund=0
		// (Destroyed). Sie stirbt also im selben Takt, in dem sie entsteht, bevor ihr ein Arbeiter
		// zugewiesen werden kann. Alle bekannten Wege sind einzeln ausgeschlossen: Drop-Ablehnung (0
		// fuer Pods), Verdraengung ([Bauwahl] VERDRAENGT: 0), Regelablehnung (die Regel feuerte),
		// Ability-Aktivierung (0 Ablehnungen bei diesem Team). Damit ist der Aufrufer die einzige
		// verbliebene Unbekannte - und die Zeile allein kann ihn nicht nennen.
		//
		// Eng gefasst, damit es kein Dauerfeuer wird: nur Flaechen ohne Gebaeude, ohne je einen
		// Arbeiter und mit unter einer Sekunde Lebensdauer. Das sind nach der Messung rund 16 bis 20
		// je Partie. Diagnose - vor der Auslieferung raus.
		if (EndPlayReason == EEndPlayReason::Destroyed
			&& !bFinalBuildingSpawned
			&& DiagMaxWorkers == 0
			&& Lebensdauer >= 0.f && Lebensdauer < 1.f)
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

bool AWorkArea::IsResourcePlace() const
{
	return Type == WorkAreaData::Primary || Type == WorkAreaData::Secondary || Type == WorkAreaData::Tertiary
		|| Type == WorkAreaData::Rare || Type == WorkAreaData::Epic || Type == WorkAreaData::Legendary;
}

bool AWorkArea::IsOccupiedByBuilding() const
{
	if (IsValid(OccupyingBuildArea))
	{
		return true;
	}
	return IsValid(OccupyingBuilding) && OccupyingBuilding->GetUnitState() != UnitData::Dead;
}

AWorkArea* AWorkArea::FindFreeResourcePlace(const UWorld* World, const FVector& Location, EResourceType ResourceType,
	float MaxDistance, const AWorkArea* IgnoreBuildArea, const TFunction<bool(const AWorkArea*)>& Accept)
{
	if (!World)
	{
		return nullptr;
	}

	AWorkArea* Best = nullptr;
	float BestDistSq = MaxDistance > 0.f ? FMath::Square(MaxDistance) : TNumericLimits<float>::Max();
	for (TActorIterator<AWorkArea> It(World); It; ++It)
	{
		AWorkArea* Place = *It;
		if (!IsValid(Place) || !Place->IsResourcePlace() || ConvertToResourceType(Place->Type) != ResourceType)
		{
			continue;
		}
		if (Place->AvailableResourceAmount <= 0.f)
		{
			continue;
		}
		const bool bOccupiedByOther = Place->IsOccupiedByBuilding()
			&& !(IgnoreBuildArea && Place->OccupyingBuildArea == IgnoreBuildArea && !IsValid(Place->OccupyingBuilding));
		if (bOccupiedByOther)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(Place->GetActorLocation(), Location);
		if (DistSq < BestDistSq && (!Accept || Accept(Place)))
		{
			BestDistSq = DistSq;
			Best = Place;
		}
	}
	return Best;
}

void AWorkArea::SetTargetResourcePlace(AWorkArea* Place)
{
	if (!HasAuthority() || Place == TargetResourcePlace)
	{
		return;
	}
	if (IsValid(TargetResourcePlace) && TargetResourcePlace->OccupyingBuildArea == this)
	{
		TargetResourcePlace->OccupyingBuildArea = nullptr;
	}
	TargetResourcePlace = Place;
	if (IsValid(Place))
	{
		Place->OccupyingBuildArea = this;
	}
}

// --- Worker array management and return timer ---
void AWorkArea::AddWorkerToArray(AWorkingUnitBase* Worker)
{
	if (!Worker) return;

	// Avoid duplicates only; hard capacity is enforced at the mining slot (ReserveMiningSlotOrReassign).
	if (Workers.Contains(Worker))
	{
		return; // already tracked
	}

	Workers.Add(Worker);
	DiagMaxWorkers = FMath::Max(DiagMaxWorkers, Workers.Num());
	CurrentWorkers = Workers.Num(); // replicated -> drives the HUD N/Max display
	// Timer runs independently (looping). No immediate action needed here.
}

void AWorkArea::RemoveWorkerFromArray(AWorkingUnitBase* Worker)
{
	if (!Worker) return;
	Workers.Remove(Worker);
	CurrentWorkers = Workers.Num();
	// Timer runs independently (looping). No immediate action needed here.
}

void AWorkArea::OnRep_WorkerCount()
{
	// Replicated count changed on a client; the HUD reads CurrentWorkers directly each frame, so
	// nothing to do here. Hook kept for future per-node client-side reactions.
}

bool AWorkArea::HasFreeMiningSlotFor(const AWorkArea* Area, const AWorkingUnitBase* Worker)
{
	if (!IsValid(Area) || Area->AvailableResourceAmount <= 0.f)
	{
		return false;
	}

	// A building extracts this place (or is being built on it) - no worker slots left.
	if (Area->IsOccupiedByBuilding())
	{
		return false;
	}

	// MaxWorkerCount <= 0 means "unlimited".
	if (Area->MaxWorkerCount <= 0)
	{
		return true;
	}

	// Already registered here -> the worker owns one of the slots, it does not need a new one.
	if (Worker && Area->Workers.Contains(Worker))
	{
		return true;
	}

	return Area->Workers.Num() < Area->MaxWorkerCount;
}

bool AWorkArea::ReserveMiningSlotOrReassign(AWorkingUnitBase* Worker, FName* OutFollowUpSignal)
{
	if (OutFollowUpSignal)
	{
		*OutFollowUpSignal = NAME_None;
	}

	if (!Worker) return true;
	if (!HasAuthority()) return true; // server owns the slot decision; clients just render

	// Make sure this worker is tracked here, then decide by its position in the slot order.
	if (!Workers.Contains(Worker))
	{
		AddWorkerToArray(Worker);
	}

	const int32 SlotIndex = Workers.IndexOfByKey(Worker);
	// MaxWorkerCount <= 0 means "unlimited". Otherwise only the first MaxWorkerCount workers may mine.
	if (MaxWorkerCount <= 0 || (SlotIndex >= 0 && SlotIndex < MaxWorkerCount))
	{
		return true; // within capacity -> mine here
	}

	// --- Overflow: this worker exceeds the cap on this node -> give up the slot and reassign. ---
	RemoveWorkerFromArray(Worker);

	AResourceGameMode* RGM = Cast<AResourceGameMode>(GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr);

	// First try a nearby deposit of the SAME type (cheapest, keeps the worker's job unchanged).
	AWorkArea* Alt = RGM ? RGM->GetNearestAvailableResourceOfTypeWithin(Worker, Type, 3000.f) : nullptr;

	// Widen the search when that fails: ANY deposit this worker is allowed to work and that still has a
	// free slot, at any distance. GetAllResourcePlaces is already permission-filtered and distance
	// sorted. Without this the same-type/3000-unit window almost never hit on a normal map, so the
	// overflow worker went Idle and stopped contributing entirely.
	if (!Alt && RGM)
	{
		for (AWorkArea* Candidate : RGM->GetAllResourcePlaces(Worker))
		{
			if (Candidate != this && HasFreeMiningSlotFor(Candidate, Worker))
			{
				Alt = Candidate;
				break;
			}
		}
	}

	// Release the per-type team slot we paid for on this node's type before moving on.
	if (RGM && IsValid(Worker->ResourcePlace))
	{
		RGM->AddCurrentWorkersForResourceType(Worker->TeamId, ConvertToResourceType(Worker->ResourcePlace->Type), -1.0f);
	}

	// Which state the worker should end up in. Applied directly here for the actor-overlap caller, or
	// handed back via OutFollowUpSignal for the Mass caller (see the header comment).
	TEnumAsByte<UnitData::EState> NewState = UnitData::Idle;
	FName FollowUpSignal = UnitSignals::Idle;

	if (Alt && RGM)
	{
		Worker->SetResourcePlace(Alt, /*bRegisterOnNewPlace=*/true);
		RGM->AddCurrentWorkersForResourceType(Worker->TeamId, ConvertToResourceType(Alt->Type), +1.0f);
		NewState = UnitData::GoToResourceExtraction;
		FollowUpSignal = UnitSignals::GoToResourceExtraction;
	}
	else
	{
		// Nothing this worker may work has room -> idle. SynchronizeUnitState's AutoMining rescan
		// retries later, once a slot frees up.
		Worker->SetResourcePlace(nullptr);
	}

	if (AUnitBase* WU = Cast<AUnitBase>(Worker)) WU->SetUEPathfinding = true;
	Worker->SetUnitState(NewState);

	if (OutFollowUpSignal)
	{
		// Caller is inside a command-buffer window that would strip the tag again - let it re-signal.
		*OutFollowUpSignal = FollowUpSignal;
	}
	else
	{
		Worker->SwitchEntityTagByState(NewState, Worker->UnitStatePlaceholder);
	}
	return false; // do NOT mine here
}

void AWorkArea::OnOverflowTimer()
{
	// Purge stale entries first. A worker can leave this deposit through many routes - dying, morphing into
	// a building, being re-tasked - and every one of them has to remember to unregister. They did not, which
	// left nodes advertising "1/3" with nobody actually mining and eventually filled every slot with ghosts
	// so real workers were turned away. Rather than trust each caller, verify: an entry is only valid while
	// the worker exists and still points back at this area.
	{
		// Which pointer proves membership depends on what this area IS: a deposit is referenced through
		// ResourcePlace, a construction site through BuildArea. Checking only ResourcePlace purged every
		// worker from every build site within seconds - construction stopped dead for both factions.
		const bool bIsBuildArea = (Type == WorkAreaData::BuildArea);

		const int32 Before = Workers.Num();
		Workers.RemoveAll([this, bIsBuildArea](AWorkingUnitBase* Worker)
		{
			if (!IsValid(Worker))
			{
				return true;
			}
			return bIsBuildArea ? (Worker->BuildArea != this) : (Worker->ResourcePlace != this);
		});

		if (!bIsBuildArea)
		{
			// A worker sent off to construct still points at this deposit through ResourcePlace, so the
			// check above keeps it - and the node keeps advertising an occupied slot for someone who is
			// nowhere near it. Releasing the slot here is deliberately independent of the assignment path:
			// there are several places that hand a worker a BuildArea, and relying on each of them to
			// release first is what produced the stale "1/3" in the first place. Collect before releasing,
			// because ReleaseResourcePlace mutates Workers.
			// The state has to agree, not just the pointer: BuildArea is cleared by a good dozen call sites
			// and a leftover value on a worker that is mining again would otherwise get its slot revoked
			// every two seconds.
			TArray<AWorkingUnitBase*> Builders;
			for (AWorkingUnitBase* Worker : Workers)
			{
				if (!IsValid(Worker) || Worker->BuildArea == nullptr)
				{
					continue;
				}

				const TEnumAsByte<UnitData::EState> State = Worker->GetUnitState();
				if (State == UnitData::GoToBuild || State == UnitData::Build || State == UnitData::Casting)
				{
					Builders.Add(Worker);
				}
			}
			for (AWorkingUnitBase* Worker : Builders)
			{
				Worker->ReleaseResourcePlace();
			}
		}

		if (Workers.Num() != Before)
		{
			CurrentWorkers = Workers.Num();

			// The per-team totals the HUD reads are maintained separately, so they need the same correction.
			if (AResourceGameMode* ResourceGameMode = Cast<AResourceGameMode>(GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr))
			{
				ResourceGameMode->SetAllCurrentWorkers(TeamId);
			}
		}
	}

	// Process overflow: send extra workers back until within capacity
	const int32 Allowed = MaxWorkerCount;
	if (Allowed <= 0)
	{
		// Unlimited capacity, nothing to do
		return;
	}

	// While more workers than allowed, remove from the end
	while (Workers.Num() > Allowed)
	{
		AWorkingUnitBase* Worker = Workers.Last();
		if (!Worker)
		{
			Workers.Pop();
			continue;
		}

		if (AUnitBase* Unit = Cast<AUnitBase>(Worker))
		{
			Unit->SwitchEntityTagByState(UnitData::GoToBase, Unit->UnitStatePlaceholder);
			if (AWorkingUnitBase* W = Cast<AWorkingUnitBase>(Unit))
			{
				W->BuildArea = nullptr;
				// If this overflow eviction pulls the worker off a resource deposit it is counted on,
				// give back its per-type worker slot and clear the assignment so CurrentWorkers stays
				// symmetric (it is leaving this->Workers just below) and it re-seeks a new place.
				if (W->ResourcePlace == this)
				{
					if (AResourceGameMode* RGM = Cast<AResourceGameMode>(GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr))
					{
						RGM->AddCurrentWorkersForResourceType(W->TeamId, ConvertToResourceType(Type), -1.0f);
						W->ResourcePlace = nullptr;
					}
				}
			}
		}
		// Remove worker from array via helper (ensures consistent behavior)
		RemoveWorkerFromArray(Worker);
	}
}

float AWorkArea::GetCollisionRadiusInDirection(const FVector& Direction) const
{
	if (TriggerCapsule)
	{
		return TriggerCapsule->GetScaledCapsuleRadius();
	}

	FVector MyOrigin, BoxExtent;
	GetActorBounds(false, MyOrigin, BoxExtent);
	return FMath::Max(BoxExtent.X, BoxExtent.Y);
}

bool AWorkArea::UebergebeAnConstructionUnit(AWorkingUnitBase* Worker)
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || !IsValid(Worker))
	{
		return false;
	}

	// Den Extension-Weg einschalten, BEVOR die ConstructionUnit entsteht:
	// Server_SpawnExtensionConstructionUnit steigt bei !IsExtensionArea sofort wieder aus, und der
	// Fortschrittspfad im UnitStateProcessor entscheidet an derselben Fahne, wer den Zaehler treibt.
	IsExtensionArea = true;

	AExtendedControllerBase* Controller = nullptr;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (AExtendedControllerBase* AlsErweitert = Cast<AExtendedControllerBase>(It->Get()))
		{
			Controller = AlsErweitert;
			break;
		}
	}

	if (!Controller)
	{
		// Ohne Controller keine ConstructionUnit - dann lieber beim alten Weg bleiben, als die
		// Flaeche mit gesetztem IsExtensionArea und ohne Bautraeger stehen zu lassen.
		UE_LOG(LogTemp, Warning, TEXT("[Bauuebergabe] %s: kein AExtendedControllerBase gefunden."), *GetName());
		IsExtensionArea = false;
		return false;
	}

	// AWorkingUnitBase ist der ELTERNTYP von AUnitBase, deshalb ein Abwaertscast statt einer
	// stillschweigenden Umwandlung.
	AUnitBase* WorkerAlsUnit = Cast<AUnitBase>(Worker);
	if (!WorkerAlsUnit)
	{
		IsExtensionArea = false;
		return false;
	}

	// Server_SpawnExtensionConstructionUnit leitet die Drehung aus der Lage des Arbeiters zur
	// Flaeche ab - bei Extensions richtig (sie sollen sich an das Wirtsgebaeude anlegen), hier
	// falsch: dann stuende jedes Xeno-Gebaeude in der Richtung, aus der zufaellig der Arbeiter kam.
	// Deshalb die vorgesehene Drehung merken und danach zuruecksetzen.
	const FRotator GewollteDrehung = ServerMeshRotationBuilding;
	Controller->Server_SpawnExtensionConstructionUnit(WorkerAlsUnit, this);
	ServerMeshRotationBuilding = GewollteDrehung;
	if (ConstructionUnit)
	{
		ConstructionUnit->SetActorRotation(GewollteDrehung);
		// Server_SpawnExtensionConstructionUnit hat auch die Mesh-Drehung auf die Arbeiter-Richtung gesetzt
		// (nur auf dem Server sichtbar) - zurueck auf die der Klasse, wie bei den Clients.
		if (const AUnitBase* KlassenVorgabe = ConstructionUnit->GetClass()->GetDefaultObject<AUnitBase>())
		{
			ConstructionUnit->ServerMeshRotation = KlassenVorgabe->ServerMeshRotation;
			ConstructionUnit->SetMeshRotationServer();
		}
	}

	if (!ConstructionUnit)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[Bauuebergabe] %s: Server_SpawnExtensionConstructionUnit hat keine Einheit geliefert."),
			*GetName());
		IsExtensionArea = false;
		return false;
	}

	// Erst jetzt den Arbeiter verbrauchen. Die Klasse wird gemerkt, damit ein Abbruch Ersatz an
	// der Baustelle aufstellen kann.
	ConsumedWorkerClass = Worker->GetClass();
	RemoveWorkerFromArray(Worker);
	Worker->BuildArea = nullptr;

	UE_LOG(LogTemp, Log, TEXT("[Bauuebergabe] %s: %s verbraucht, ConstructionUnit uebernimmt."),
		*GetName(), *Worker->GetName());

	// Ueber die Lebenspunkte, weil daran die gesamte Aufraeumkette haengt (Versorgung zurueck,
	// Zustand Dead, Kollision aus). Ein blosses SetUnitState(Dead) wuerde die Haelfte davon
	// ueberspringen.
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

	const FVector Ort = GetActorLocation();
	AUnitBase* Ersatz = World->SpawnActor<AUnitBase>(ConsumedWorkerClass, Ort, GetActorRotation(), SpawnParams);
	if (!Ersatz)
	{
		return;
	}

	Ersatz->TeamId = TeamId;
	Ersatz->SetUnitState(UnitData::Idle);
	GameMode->AddUnitIndexAndAssignToAllUnitsArray(Ersatz);

	UE_LOG(LogTemp, Warning, TEXT("[Bauuebergabe] %s: Bau abgebrochen, Arbeiter %s an der Baustelle ersetzt."),
		*GetName(), *ConsumedWorkerClass->GetName());

	// Nur einmal ersetzen.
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

const AActor* AWorkArea::FindPlacementBlocker(float ExtraTolerance) const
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

	// Units and buildings. Flying units never block; the site's own construction unit is covered by the
	// site check below.
	for (TActorIterator<AUnitBase> It(World); It; ++It)
	{
		const AUnitBase* Unit = *It;
		if (IsDead(Unit) || Unit->IsUnitFlying() || Unit->IsA(AConstructionUnit::StaticClass()))
		{
			continue;
		}
		const FVector Loc = Unit->GetMassActorLocation();
		if (Unit->IsA(ABuildingBase::StaticClass()))
		{
			const FFoot Other = BuildingFoot(Unit);
			if (FVector2D::Distance(Own.Center, Other.Center) < Reach + Other.Half.Size() && Overlaps(Own, Other))
			{
				return Unit;
			}
			continue;
		}
		const float Radius = Unit->GetCapsuleComponent() ? Unit->GetCapsuleComponent()->GetScaledCapsuleRadius() : 50.f;
		const FVector2D P(Loc.X, Loc.Y);
		if (FVector2D::Distance(Own.Center, P) < Reach + Radius && Overlaps(Own, P, Radius))
		{
			return Unit;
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
