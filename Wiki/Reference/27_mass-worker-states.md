# Mass Worker States — RTS Unit Template C++ Reference

*C++ Reference · Chapter 27 of 39 Mass Worker States*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-worker-states

Technical deep-dive into the Mass Processor implementations for worker state transitions and logic.

## UGoToResourceExtractionStateProcessor

1. **Purpose**: Manages the movement of units towards a resource node for extraction.
2. **Implementation (CPP Analysis)**:
   * Queries for `FMassStateGoToResourceExtractionTag`.
   * Calculates distance to `WorkerStatsFrag.ResourcePosition`.
   * If `DistanceToTargetCenter <= WorkerStatsFrag.ResourceArrivalDistance + 50.f`, it sets `AIState.SwitchingState = true`, calls `StopMovement`, and signals `UnitSignals::ResourceExtraction`.
   * Handles redirection to `UnitSignals::GoToBuild` if a building area becomes available.
3. **Blueprint Interface**: `ExecutionInterval` (float) - frequency of execution.
4. **Component Architecture**: Configured for `Server | Standalone`, `Behavior` group, `PostPhysics` phase.
5. **Network/Replication**: Server-side execution only.

## UResourceExtractionStateProcessor

1. **Purpose**: Manages the resource extraction process once the unit has arrived at the resource.
2. **Implementation (CPP Analysis)**:
   * **Server**: Increments `StateTimer`. If `StateTimer >= WorkerStatsFrag.ResourceExtractionTime`, it signals `UnitSignals::GetResource` and `UnitSignals::UpdateResourceScale`.
   * **Client**: If `Vis.bIsOnViewport`, signals `UnitSignals::ResourceExtraction`. Uses `HandleUpdateResourceScale` (AsyncTask on GameThread) to visually shrink the resource actor.
3. **Blueprint Interface**: `ExecutionInterval` (float).
4. **Component Architecture**: Configured for `Server | Standalone | Client`, `Behavior` group, `PostPhysics` phase.
5. **Network/Replication**: Synchronized execution on server and client for visual scaling.

## UGoToRepairStateProcessor

1. **Purpose**: Navigates units to a friendly target that requires repairs.
2. **Implementation (CPP Analysis)**:
   * Calculates `EffectiveReach` using `AttackerRadius + TargetRadius + FollowRadius`.
   * Uses `CharFrag.GetRadiusInDirection` for dynamic radius calculation based on movement direction.
   * If `Dist2D <= (EffectiveReach - 20.f)`, it stops movement and signals `UnitSignals::Repair`.
   * Otherwise, it updates move target to a `DesiredPos` on the `FollowRadius` ring.
3. **Blueprint Interface**: `ExecutionInterval` (float).
4. **Component Architecture**: Configured for `Server | Standalone`, `Behavior` group, `PostPhysics` phase.
5. **Network/Replication**: Server-side execution only.

## UGoToBaseStateProcessor

1. **Purpose**: Guides units back to their base or drop-off point.
2. **Implementation (CPP Analysis)**:
   * **Server**: Checks distance to `WorkerStats.BasePosition`. If within `BaseArrivalDistance`, signals `UnitSignals::ReachedBase`.
   * **Client**: If the base is reached or unavailable, it performs immediate local state cleanup by removing multiple tags and adding `FMassStateIdleTag`.
3. **Blueprint Interface**: `ExecutionInterval` (float).
4. **Component Architecture**: Configured for `Server | Standalone | Client`, `Behavior` group, `PostPhysics` phase.
5. **Network/Replication**: Server authoritative with client-side prediction/cleanup.

## UBuildStateProcessor

1. **Purpose**: Manages the active building construction state.
2. **Implementation (CPP Analysis)**:
   * **Server**: Increments `StateTimer`. If `StateTimer >= WorkerStats.BuildTime`, it signals `UnitSignals::SpawnBuildingRequest`.
   * Updates unit rotation to face `WorkerStats.BuildAreaPosition`.
   * Signals `UnitSignals::SyncCastTime` every execution tick.
3. **Blueprint Interface**: `ExecutionInterval` (float).
4. **Component Architecture**: Configured for `All` execution flags, `Behavior` group, `PostPhysics` phase.
5. **Network/Replication**: Server authoritative construction logic.

## UGoToBuildStateProcessor

1. **Purpose**: Moves units to a designated building area to begin construction.
2. **Implementation (CPP Analysis)**:
   * Checks distance to `WorkerStats.BuildAreaPosition`.
   * If `DistanceToTargetCenter <= WorkerStats.BuildAreaArrivalDistance`, it stops movement and signals `UnitSignals::Build`.
   * Validates site availability and redirects to base if the build area is no longer valid.
3. **Blueprint Interface**: `ExecutionInterval` (float).
4. **Component Architecture**: Configured for `Server | Standalone`, `Behavior` group, `PostPhysics` phase.
5. **Network/Replication**: Server-side execution only.

## URepairStateProcessor

1. **Purpose**: Manages the active repairing of a friendly target.
2. **Implementation (CPP Analysis)**:
   * **Server**: Validates target health and distance (uses a 40-unit `ExitBuffer`).
   * If out of range, signals `UnitSignals::GoToRepair`.
   * Updates unit rotation to face the target.
   * When `StateTimer >= StatsFrag.CastTime`, signals `UnitSignals::GoToBase`.
   * Signals `UnitSignals::SyncRepairTime` for progress bars.
3. **Blueprint Interface**: `ExecutionInterval` (float).
4. **Component Architecture**: Configured for `All` execution flags, `Behavior` group, `PostPhysics` phase.
5. **Network/Replication**: Server authoritative repair completion.

---
