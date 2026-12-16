# Mass Signals — RTS Unit Template C++ Reference

*C++ Reference · Chapter 24 of 39 Mass Signals*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-signals

## UUnitPresenceSignalingProcessor

1. **Purpose**: Throttled broadcasting of unit presence via `UMassSignalSubsystem` to allow detectors to find units without querying every entity every frame.
2. **Implementation (CPP Analysis)**:
   * Executes in `EMassProcessingPhase::PrePhysics`.
   * Throttling: `Execute` calculates `TimeSinceLastRun` against `ExecutionInterval`.
   * Query: `EntityQuery` requires `FTransformFragment`, `FMassCombatStatsFragment`, `FMassAgentCharacteristicsFragment`, `FMassAIStateFragment`, and `FMassSightFragment`.
   * Logic: Iterates through chunks, collects all valid `FMassEntityHandle`s into `AllUnits`, and calls `SignalSubsystem->SignalEntities` with `UnitSignals::UnitInDetectionRange`.
3. **Blueprint Interface**:
   * `ExecutionInterval` (float, BlueprintReadWrite, EditAnywhere): Controls frequency of signal broadcasts.
4. **Component Architecture**:
   * Inherits from `UMassProcessor`.
   * Constructor sets `ProcessingPhase` to `PrePhysics` and `bAutoRegisterWithProcessingPhases = true`.
5. **Network/Replication**:
   * Execution is local to the world simulation; typically used on the server to drive authoritative AI detection.

## UMassUnitSpawnerSubsystem

1. **Purpose**: Acts as a bridge between the Unreal Actor system and the Mass simulation by buffering `AUnitBase` actors that are pending entity creation.
2. **Implementation (CPP Analysis)**:
   * `RegisterUnitForMassCreation`: Adds an `AUnitBase` pointer to the `PendingUnits` array.
   * `GetAndClearPendingUnits`: Iterates `PendingUnits`, validates pointers via `UnitPtr.Get()`, populates the output array, and calls `Empty()` on the internal buffer.
3. **Blueprint Interface**:
   * Public API: `RegisterUnitForMassCreation`, `GetAndClearPendingUnits`, `ResetSystem`.
4. **Component Architecture**:
   * Inherits from `UWorldSubsystem`.
5. **Network/Replication**:
   * Non-replicated world subsystem; manages local actor pointers during the transition to Mass.

## UUnitSignalingProcessor

1. **Purpose**: Orchestrates the linking of spawned `AUnitBase` actors to their corresponding Mass entities and manages client-side binding reconciliation.
2. **Implementation (CPP Analysis)**:
   * Linking: `Execute` retrieves pending units from `UMassUnitSpawnerSubsystem` and adds them to `PendingRetryQueue`.
   * Deferred Execution: `CreatePendingEntities` is bound to the `OnProcessingPhaseFinished` delegate. It processes the retry queue using a CVAR-controlled budget (`net.RTS.UnitSignaling.MaxRegistrationsPerFrame`) to avoid hitches.
   * Client Reconciliation: In `Execute`, if `bIsClient` and replication mode is `Mass`, it uses `URTSWorldCacheSubsystem` to find bindings by `UnitIndex` or `OwnerName` and calls `RequestClientMassLink`.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Cadence for the processor's execute loop.
   * `bDebugLogs`: Enables verbose logging of the linking process.
   * `MaxRegistrationsPerFrame`: Budget for entity creation.
4. **Component Architecture**:
   * Inherits from `UMassProcessor`.
   * `bRequiresGameThreadExecution = true` and `ExecutionFlags = EProcessorExecutionFlags::All`.
5. **Network/Replication**:
   * Essential for high-performance replication. Supports "visual freeze" and delayed linking (`net.RTS.UnitSignaling.CreationStartDelay`) to ensure replication data is ready before binding.

## UUnitStateProcessor

1. **Purpose**: The primary bridge for synchronizing logic and state between Mass fragments and Unreal Actors, and handling signal-driven state transitions.
2. **Implementation (CPP Analysis)**:
   * Signal Handling: `InitializeInternal` binds `StateChangeSignals` (Idle, Chase, Attack, etc.) to `ChangeUnitState`.
   * Thread Safety: Uses `AsyncTask(ENamedThreads::GameThread, ...)` for all operations that modify or access `AUnitBase` actors or the Navigation System.
   * Attribute Sync: `SynchronizeStatsFromActorToFragment` updates fragments like `FMassCombatStatsFragment` from the actor's `UAttributeSetBase`.
   * State Transitions: `SwitchState` handles the addition and removal of Mass tags (e.g., `FMassStateIdleTag`, `FMassStateChaseTag`) and updates the `UnitBase` state.
   * Path Following: `UpdateUnitArrayMovement` processes `FMassUnitPathFragment` to drive `FMassMoveTargetFragment` towards queued waypoints.
3. **Blueprint Interface**:
   * `Debug`: Toggles technical logs.
   * `BuildingSpawnTrace`: Vector for ground alignment during spawning.
   * `SpawnSingleUnit`: Comprehensive actor spawning with Mass configuration.
   * `SpawnWorkResource`: Manages actor-to-actor attachment for resources.
4. **Component Architecture**:
   * Inherits from `UMassProcessor`.
   * Manages a vast array of `FDelegateHandle`s for signal unbinding during `BeginDestroy`.
5. **Network/Replication**:
   * Authoritative on server for attribute sync and state machine logic. Dispatches visual updates via Actor RPCs (e.g., `Multicast_RegisterBuildingAsObstacle`).

---
