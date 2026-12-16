# Mass Module — RTS Unit Template C++ Reference

*C++ Reference · Chapter 28 of 39 Mass Module*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-module

This document provides a deep-dive technical analysis of the classes within the Mass module of the RTS Unit Template.

## UUnitVisibilityProcessor

1. **Purpose**: Manages entity visibility states, viewport detection, and UI element (healthbar) visibility logic.
2. **Implementation (CPP Analysis)**: Throttled execution via `TimeSinceLastRun` and `ExecutionInterval` (default 0.05s). Uses `UGameplayStatics::ProjectWorldToScreen` for viewport checks. Logic evaluates `ConsistentTeamOverlapsPerTeam` and `ConsistentAttackerTeamOverlapsPerTeam` from `FMassSightFragment` to determine visibility against the local player's team. Dispatches signals via `SignalSubsystem->SignalEntities`.
3. **Blueprint Interface**: `DefaultHealthbarVisibleTime` (float), `PositiveChangeThreshold` (float), and `HandleVisibilitySignals` (UFUNCTION).
4. **Component Architecture**: Inherits from `UMassProcessor`. Configures `EntityQuery` with requirements for `FTransformFragment`, `FMassCombatStatsFragment`, `FMassVisibilityFragment`, `FMassActorFragment`, `FMassAgentCharacteristicsFragment`, and `FMassSightFragment`.
5. **Network/Replication**: Runs on Client, Standalone, and Server. Server-side logic ensures visibility flags are defaulted to true for processing consistency.

## UUnitRotateToTargetProcessor

1. **Purpose**: Handles smooth rotation of units toward their AI targets or specific focus points.
2. **Implementation (CPP Analysis)**: Calculates target rotation using `FQuat::Slerp` based on delta time and `FMassUnitYawFollowFragment::Duration`. Resolves target location from `FMassAITargetFragment`. Updates `FMassAgentCharacteristicsFragment::PositionedTransform` and sets `bTransformDirty`.
3. **Blueprint Interface**: Uses `FMassUnitYawFollowFragment` and `FMassUnitYawFollowTag`.
4. **Component Architecture**: Inherits from `UMassProcessor`. Executes in `PostPhysics` phase. Explicitly ordered to run before `ActorTransformSyncProcessor`.
5. **Network/Replication**: Executes on Client, Server, and Standalone.

## UMassActorBindingComponent

1. **Purpose**: Authoritative bridge for binding traditional Actors to Mass Entities, managing fragment initialization and replication registration.
2. **Implementation (CPP Analysis)**: Manages lifecycle via `CreateAndLinkOwnerToMassEntity` and `CleanupMassEntity`. Synchronously initializes fragments: `InitTransform`, `InitMovementFragments`, `InitAIFragments`, `InitRepresentation`, and `InitStats`. Server-side logic assigns `FMassNetworkID` via `AUnitRegistryReplicator`.
3. **Blueprint Interface**: `BindingType` (EMassBindingType), `SetupMassOnActor` (UFUNCTION), `RequestClientMassLink` (UFUNCTION), and various tuning parameters (SightRadius, MaxAcceleration, etc.).
4. **Component Architecture**: `USceneComponent` specialization. Implements `FMassArchetypeSharedFragmentValues` for batching movement and avoidance parameters.
5. **Network/Replication**: Server drives entity creation and registry assignment. Client uses `IsReadyForClientMassLink` to wait for authoritative data (NetID and Bubble sync) before local binding.

## ULookAtProcessor

1. **Purpose**: Calculates "LookAt" rotations for units in Attack or Pause states, updating their visual facing.
2. **Implementation (CPP Analysis)**: (Analysis based on available header and logic structure) Calculates orientation toward targets in XY plane. Uses LineTrace for ground height determination. Dispatches updates via `FActorTransformUpdatePayload` to the Game Thread.
3. **Blueprint Interface**: `AccumulatedTimeA` (float).
4. **Component Architecture**: Inherits from `UMassProcessor`. `PrePhysics` phase.
5. **Network/Replication**: Local visual processing based on replicated target and transform data.

## UUnitApplyMassMovementProcessor

1. **Purpose**: Integrates forces and steering into final velocity and location updates, handling specialized movement modes.
2. **Implementation (CPP Analysis)**: Distinct `ExecuteServer` and `ExecuteClient` paths. Clamps velocity based on `FMassMovementParameters`. Implements "Soft Avoidance" by projecting to navmesh and checking for `UNavArea_Obstacle` (Energy Walls). Handles horizontal movement freezing via `FMassStateStopXYMovementTag`.
3. **Blueprint Interface**: `bShowLogs` (bool), `SoftAvoidanceZExtent` (float).
4. **Component Architecture**: Inherits from `UMassProcessor`. `PrePhysics` phase, ordered after `Avoidance` group.
5. **Network/Replication**: Synchronized via authoritative fragment updates; client performs local integration for smoothness.

## UUnitSightProcessor

1. **Purpose**: Authoritative vision system, detection of invisible entities, and local fog-of-war mask management.
2. **Implementation (CPP Analysis)**: Throttled update (0.2s). Iterates over all entities to populate `TeamOverlapsPerTeam` and `DetectorOverlapsPerTeam` based on squared distance checks. Dispatches `UnitSignals::UpdateFogMask` signals. Uses `AsyncTask(ENamedThreads::GameThread)` to update local fog/minimap.
3. **Blueprint Interface**: `HandleSightSignals` and `HandleUpdateFogMask` (UFUNCTIONs).
4. **Component Architecture**: Inherits from `UMassProcessor`. `PostPhysics` phase. Configures `EntityQuery` and `EffectAreaQuery`.
5. **Network/Replication**: Server-side performs authoritative detection. Client-side handles local fog visualization.

## UMassUnitVisualTweenProcessor

1. **Purpose**: Procedural animation system for ISM instances, providing tweens and periodic visual effects.
2. **Implementation (CPP Analysis)**: Updates tween states (Rotation, Location, Scale) using `FMath::QInterpConstantTo` or `FQuat::Slerp`. Implements periodic logic: Pulsate (Sine/Cosine scale), Continuous Rotation (Axis/Speed), and Oscillation (Offset A/B). Features "Yaw-to-Chase" for specific ISM parts. Sets `CharList[i].bTransformDirty`.
3. **Blueprint Interface**: `bLogDebug` (bool).
4. **Component Architecture**: Inherits from `UMassProcessor`. `PrePhysics` phase. Requires Game Thread execution for ISM component access.
5. **Network/Replication**: Local-only visual updates driven by replicated state/target fragments.

## UMassResourcePlacementProcessor

1. **Purpose**: Places carried resource ISMs relative to worker units, typically attached to a specific mesh socket.
2. **Implementation (CPP Analysis)**: Locates `ResourceSocket` on skeletal meshes. Applies `SocketOffset` and `ResourceScale`. Batches updates using `ISM->BatchUpdateInstancesTransforms` for performance. Handles visibility via a hidden transform.
3. **Blueprint Interface**: None.
4. **Component Architecture**: Inherits from `UMassProcessor`. `PostPhysics` phase, ordered after `ActorTransformSyncProcessor`.
5. **Network/Replication**: Client-side visual placement.

## UMassUnitPlacementProcessor

1. **Purpose**: Final synchronization of Mass entity transforms to the Instanced Static Mesh (ISM) rendering system.
2. **Implementation (CPP Analysis)**: Implements LOD-based culling (LOD::Off hides instances). Uses `CharList[i].bTransformDirty` to skip redundant `UpdateInstanceTransform` calls. Sorts batched updates by `InstanceIndex` for cache efficiency. Calls `ISM->MarkRenderDynamicDataDirty` for motion vector support.
3. **Blueprint Interface**: None.
4. **Component Architecture**: Inherits from `UMassProcessor`. `PostPhysics` phase, ordered after `ActorTransformSyncProcessor`.
5. **Network/Replication**: Visual sync on all platforms.

## UCustomMassModuleSettings

1. **Purpose**: Global configuration storage for the Mass module's customizable parameters.
2. **Implementation (CPP Analysis)**: Standard specialization of `UMassModuleSettings`.
3. **Blueprint Interface**: Exposed via the project's Mass settings menu.
4. **Component Architecture**: Data-driven settings class.
5. **Network/Replication**: Static configuration.

## UUnitMovementProcessor

1. **Purpose**: Core pathfinding logic and steering intent for Mass entities.
2. **Implementation (CPP Analysis)**: Integrates `UNavigationSystemV1`. `RequestPathfindingAsync` utilizes background tasks to perform `FindPathSync`. Implements "Strict Mode" filters for `UNavArea_EnergyWall`. Features "Escape Mode" to handle units stuck inside obstacles by allowing partial paths. Handles flight differently (direct 3D steering).
3. **Blueprint Interface**: `NavMeshProjectionExtent` (FVector), `ExecutionInterval` (float).
4. **Component Architecture**: Inherits from `UMassProcessor`. `PrePhysics` phase, `Tasks` group.
5. **Network/Replication**: Server-authoritative pathfinding; client uses `FMassClientPredictionFragment` for low-latency starts.

## UActorTransformSyncProcessor

1. **Purpose**: Bi-directional synchronization between Mass entity fragments and Game Thread Actors, including ground alignment.
2. **Implementation (CPP Analysis)**: Implements dynamic tick rates based on FPS thresholds (`MinTickInterval` to `MaxTickInterval`). `HandleGroundAndHeight` performs LineTraces to determine ground Z and applies pitch-only slope alignment. Dispatches actor updates via `Actor->SetActorTransform`.
3. **Blueprint Interface**: Tuning values for `VerticalInterpSpeed`, `VerticalDeadInterpSpeed`, and performance thresholds (`LowFPSThreshold`, `HighFPSThreshold`).
4. **Component Architecture**: Inherits from `UMassProcessor`. `PostPhysics` phase.
5. **Network/Replication**: Synchronizes local actor state with replicated Mass fragments.

## UDetectionProcessor

1. **Purpose**: Handles high-level target acquisition and enemy prioritization.
2. **Implementation (CPP Analysis)**: Processes `UnitSignals::UnitInDetectionRange` signals. Logic includes Squad target sharing (inheriting targets from squadmates). `InjectCurrentTargetIfMissing` ensures target persistence. Prioritizes enemies based on distance and `CanAttack` status.
3. **Blueprint Interface**: `ExecutionInterval` (float, default 0.2s).
4. **Component Architecture**: Inherits from `UMassProcessor`. `PostPhysics` phase.
5. **Network/Replication**: Authoritative target logic on the Server.

---
