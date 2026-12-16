# Mass Building States — RTS Unit Template C++ Reference

*C++ Reference · Chapter 25 of 39 Mass Building States*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-building-states

## UBuildingIdleStateProcessor

1. **Purpose**:
   The core responsibility of this processor is to manage the logic for building-type entities when they are in an "Idle" state. It acts as a behavior controller within the Mass Framework to evaluate idle conditions and potentially trigger state transitions or signals.
2. **Implementation (CPP Analysis)**:

   * **Query Configuration**: `ConfigureQueries` initializes an `FMassEntityQuery` that filters for entities with the `FMassStateRunTag`. It requires ReadOnly access to `FTransformFragment` and ReadWrite access to `FMassMoveTargetFragment`. It explicitly excludes entities with `FMassStateDeadTag` or `FMassIsEffectAreaTag`.
   * **Initialization**: `InitializeInternal` caches the `UMassSignalSubsystem` from the world to facilitate signal-based communication between entities and systems.
   * **Execution Logic**:
     + `ExecutionOrder.ExecuteInGroup`: Set to `UE::Mass::ProcessorGroupNames::Behavior`.
     + `ProcessingPhase`: Set to `EMassProcessingPhase::PostPhysics`.
     + `Execute`: Currently an empty implementation stub intended for per-tick logic.
   * **Timers**: Uses a `TimeSinceLastRun` float and a configurable `ExecutionInterval` to throttle processing frequency if logic were implemented in `Execute`.
3. **Blueprint Interface**:

   * `ExecutionInterval`: `UPROPERTY(BlueprintReadWrite, EditAnywhere)` - Allows designers to tune the tick rate of the processor (default 0.1s).
4. **Component Architecture**:

   * **Constructor**: Initializes `EntityQuery` and sets up the execution group (`Behavior`) and processing phase (`PostPhysics`).
   * **Subsystems**: Directly interacts with `UMassSignalSubsystem` for signal processing.
5. **Network/Replication**:

   * This processor runs on the server (or authoritative client in peer-to-peer). Replication of state is handled by the Mass Framework's fragment replication settings; this class itself does not implement custom RPCs or replication logic.

---

## UBuildingChaseStateProcessor

1. **Purpose**:
   Manages the "Chase" state logic for building-type entities. This typically involves logic where a building-associated entity needs to track or "chase" a target, or process proximity-based logic while in a pursuit mode.
2. **Implementation (CPP Analysis)**:

   * **Query Configuration**: Identical to the Idle processor, it filters for `FMassStateRunTag` and excludes `FMassStateDeadTag` and `FMassIsEffectAreaTag`. It requests `FTransformFragment` (ReadOnly) for position data and `FMassMoveTargetFragment` (ReadWrite) to potentially modify movement objectives.
   * **Initialization**: Caches `UMassSignalSubsystem` in `InitializeInternal`.
   * **Execution Logic**:
     + `ExecutionOrder.ExecuteInGroup`: `UE::Mass::ProcessorGroupNames::Behavior`.
     + `ProcessingPhase`: `EMassProcessingPhase::PostPhysics`.
     + `Execute`: Currently an empty implementation stub.
   * **Scheduling**: Inherits `UMassProcessor` behavior, intended to run according to the `ProcessingPhase` settings.
3. **Blueprint Interface**:

   * `ExecutionInterval`: `UPROPERTY(BlueprintReadWrite, EditAnywhere)` - Configurable float (default 0.1s) for controlling execution frequency.
4. **Component Architecture**:

   * **Constructor**: Sets `ProcessingPhase` to `PostPhysics` and `bAutoRegisterWithProcessingPhases` to true, ensuring the processor is integrated into the Mass processing pipeline automatically.
   * **Query Mechanism**: Uses `FMassEntityQuery` to perform efficient bulk operations on matching entities.
5. **Network/Replication**:

   * Standard Mass Framework behavior. The processor operates on the local entity collection. If movement targets or state tags are replicated, the results of this processor's execution will be synchronized via the fragment replication system.

---
