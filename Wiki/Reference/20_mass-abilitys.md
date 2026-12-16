# Mass Abilitys — RTS Unit Template C++ Reference

*C++ Reference · Chapter 20 of 39 Mass Abilitys*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-abilitys

This document provides a technical deep-dive into the Mass Abilitys module, detailing the purpose, implementation, and architectural setup for each class within the system.

## FMassDecalScalingTag

1. **Purpose**: A marker tag used to identify Mass entities that are currently undergoing a decal scaling animation managed by the `UMassDecalScalingProcessor`.
2. **Implementation (CPP Analysis)**: Inherits from `FMassTag`. It contains no data. Its presence in an entity's composition allows the scaling processor to filter and operate on relevant entities without additional logic checks.
3. **Blueprint Interface**: Defined as a `USTRUCT`, but typically not interacted with directly via Blueprints other than through Mass Entity Configs or Trait assignments.
4. **Component Architecture**: Standard Mass Tag structure. No specialized constructor logic.
5. **Network/Replication**: As a tag, its replication depends on the Mass Entity template's fragment replication settings. It is used locally by processors on both Server and Client to drive visual scaling.

## UMassEffectAreaVisualProcessor

1. **Purpose**: Manages the visual representation of effect areas, specifically updating Instanced Static Mesh (ISM) transforms and Niagara component states based on entity fragments.
2. **Implementation (CPP Analysis)**:
   * **VisualQuery**: Collects active effect areas with `FEffectAreaVisualFragment`, `FEffectAreaImpactFragment`, `FTransformFragment`, `FMassActorFragment`, and `FMassVisibilityFragment`.
   * **Logic**: In `Execute`, it calculates the scale factor for the ISM instance by comparing `Impact.CurrentRadius` with `Visual.BaseMeshRadius`. It updates the instance transform using `UpdateInstanceTransform`. It also handles Niagara component positioning and visibility.
   * **CleanupQuery**: Identifies entities where `FMassEffectAreaActiveTag` is missing but `FMassEffectAreaImpactTag` remains. It zeros out ISM scales, destroys associated actors, and destroys the Mass entity.
3. **Blueprint Interface**: None. Logic is entirely internal to the Mass processing pipeline.
4. **Component Architecture**: Sets `ProcessingPhase` to `PostPhysics`. `bRequiresGameThreadExecution` is true because it interacts with `AActor` components (ISM, Niagara).
5. **Network/Replication**: Runs on both Server and Client. It synchronizes with the `AEffectArea` actor to check for FOW visibility (`bIsVisibleByFog`) and replicated triggers like `bImpactVFXTriggered`.

## UChargeMonitorProcessor

1. **Purpose**: Monitors entities in a "Charging" state, tracking duration and reverting movement attributes once the charge duration completes.
2. **Implementation (CPP Analysis)**:
   * **Timer**: Uses a custom `TimeSinceLastRun` to throttle execution based on `ExecutionInterval`.
   * **Logic**: Increments `State.StateTimer`. When `StateTimer` >= `ChargeTimer.ChargeEndTime`, it reverts `MoveTarget.DesiredSpeed` and `StatsList[i].RunSpeed` to the original values stored in the `ChargeTimer` fragment. It then removes the charging fragment and tag.
3. **Blueprint Interface**: `ExecutionInterval` is `BlueprintReadWrite` and `EditAnywhere`.
4. **Component Architecture**: Executes in the `Behavior` group, specifically after `Tasks`.
5. **Network/Replication**: `ExecutionFlags` are set to `Server`. This ensures movement state changes and speed reversions are authoritative.

## UMassEffectAreaImpactProcessor

1. **Purpose**: High-level controller for effect area lifecycles, radius evolution (scaling/pulsating), and collision/impact logic against unit entities.
2. **Implementation (CPP Analysis)**:
   * **Radius Calculation**: Logic handles multiple modes: `bIsScalingAfterImpact` (Lerp), `bPulsate` (Sine wave), `bIsRadiusScaling` (Linear Lerp), or `BaseRadius`.
   * **Collision**: Performs a manual radial check using `FVector::DistSquared` against a list of unit locations gathered in `UnitQuery`.
   * **Impact**: Applies `UGameplayEffect` classes stored in `FEffectAreaImpactFragment` to units via `AUnitBase::ApplyInvestmentEffect`.
   * **Destruction/Spawning**: Manages `PostImpactTimer`. If server-side, it triggers `SpawnUnitsForEffectArea` which handles ground tracing and deferred actor spawning for units upon area destruction.
3. **Blueprint Interface**: None. Logic is internal.
4. **Component Architecture**: `PostPhysics` phase. Requires Game Thread for actor interaction.
5. **Network/Replication**: Server-only for impact application, unit spawning, and entity removal. Clients synchronize visual-related flags like `bIsScalingAfterImpact` from the `AEffectArea` actor.

## UEffectAreaVisualManager

1. **Purpose**: A world subsystem that provides centralized management for ISM pooling and the registration of visual instances for Mass-driven effect areas.
2. **Implementation (CPP Analysis)**:
   * **Pooling**: Uses `TMap<FMeshMaterialKey, UInstancedStaticMeshComponent*> ISMPool`. `GetOrCreatePooledISM` creates or retrieves components attached to a `ManagerActor`.
   * **Registration**: `AddVisualInstance` populates `FEffectAreaVisualFragment` with ISM component pointers and instance indices. It also captures Niagara component references from the `AEffectArea` actor before cleaning up the actor's template components.
3. **Blueprint Interface**: None.
4. **Component Architecture**: `UWorldSubsystem`. Creates a hidden `AActor` (labelled "EffectAreaVisualManagerActor" in editor) to own the ISM components.
5. **Network/Replication**: Standard subsystem behavior. Local instance registration.

## UTransportProcessor

1. **Purpose**: Coordinates "loading" interactions between transport-capable units and their followers.
2. **Implementation (CPP Analysis)**:
   * **Proximity Logic**: Iterates through followers looking for a `FriendlyTargetEntity`. If the target has a `FMassTransportFragment`, it checks the 2D distance against `InstantLoadRange`.
   * **Signaling**: Uses `UMassSignalSubsystem::SignalEntityDeferred` with `UnitSignals::LoadUnit` to trigger the actual load logic on the follower entity.
   * **Inactivity**: Includes a 30s `DeactivationTimer`. If a transporter has no followers targeting it, the `FMassTransportProcessorActiveTag` is eventually removed to optimize performance by removing the active tag.
3. **Blueprint Interface**: None.
4. **Component Architecture**: `Behavior` group. `Server | Standalone` execution flags.
5. **Network/Replication**: Server-only logic to ensure loading events are authoritative.

## UGamePlayEffectProcessor

1. **Purpose**: Implements aura-style mechanics where casters apply persistent Gameplay Effects to nearby units.
2. **Implementation (CPP Analysis)**:
   * **Caster/Target Split**: Separates entities into `CasterQuery` (auras) and `TargetQuery` (receivers).
   * **Application Logic**: Checks `FVector::DistSquared` against `EffectRadius`. Differentiates between friendly and enemy targets to apply specific `UGameplayEffect` classes via `UnitBase->ApplyInvestmentEffect`.
   * **Cooldowns**: Uses `FriendlyEffectCoolDown` and `EnemyEffectCoolDown` within the target fragment to prevent frame-by-frame effect re-application.
3. **Blueprint Interface**: `ExecutionInterval` is `BlueprintReadWrite`.
4. **Component Architecture**: `Behavior` group, executed after `Tasks`. Requires Game Thread.
5. **Network/Replication**: `Server | Standalone` execution. authoritatively manages effect application on units.

## UMassDecalScalingProcessor

1. **Purpose**: Synchronizes the visual radius of `UAreaDecalComponent` with Mass fragments, enabling smooth programmatic scaling of area indicators.
2. **Implementation (CPP Analysis)**:
   * **Component Interop**: Finds `UAreaDecalComponent` on the actor. Calls `AdvanceMassScaling`, which performs internal interpolation and returns a `NewRadius`.
   * **Fragment Sync**: Updates `FMassGameplayEffectFragment::EffectRadius` with the calculated radius.
   * **Building Integration**: If the actor is an `ABuildingBase`, it calls `SetBeaconRange` to synchronize building logic with the visual decal.
3. **Blueprint Interface**: `ExecutionInterval` is `EditAnywhere`.
4. **Component Architecture**: `PostPhysics` phase. Requires Game Thread for actor/component interaction.
5. **Network/Replication**: `EProcessorExecutionFlags::All`. Ensures both Server and Clients see consistent decal scaling.

---
