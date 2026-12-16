# Mass States — RTS Unit Template C++ Reference

*C++ Reference · Chapter 26 of 39 Mass States*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-states

## UChaseStateProcessor

1. **Purpose**: Manages the "Chase" state, where an entity actively pursues a target within the Mass framework.
2. **Implementation (CPP Analysis)**:
   * `ExecuteServer`: Authoritative logic using `UpdateMoveTarget` to set `FMassMoveTargetFragment` toward the target's last known location. It incorporates complex distance checks factoring in both attacker and target capsule/box radii via `GetRadiusInDirection`.
   * `ExecuteClient`: Performs local tag manipulation for responsiveness. If `HoldPosition` is toggled or a target is lost, it locally swaps tags to `FMassStateIdleTag`.
   * `CalculateChaseOffset`: A deterministic utility using the Golden Angle ($137.5^{\circ}$) and SplitMix64-style scrambling to provide unique pursuit offsets per entity.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.1s).
4. **Component Architecture**: Inherits from `UMassProcessor`. Configured for `EMassProcessingPhase::PostPhysics` within the `Behavior` group.
5. **Network/Replication**: Server-side authoritative movement; client-side local tag prediction for state transitions.

## UPauseStateProcessor

1. **Purpose**: Represents an "inter-action" delay, typically used between a chase and an attack or as a cooldown between individual attacks.
2. **Implementation (CPP Analysis)**:
   * `ServerExecute`: Monitors `StateTimer` against `FMassCombatStatsFragment::PauseDuration`. Performs range checks similar to Chase. Triggers `Attack` or `RangedAttack` signals via `SignalEntityDeferred` when conditions are met.
   * `ClientExecute`: Implements client-side prediction for projectiles. It calculates target range and spawns visual-only projectiles via `UProjectileVisualManager` using `PredictionTimer` to mask latency.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.1s).
4. **Component Architecture**: `UMassProcessor` child. Operates in `PostPhysics` phase, `Behavior` group.
5. **Network/Replication**: Uses `EProcessorExecutionFlags::All`. Server manages state; client manages predictive visual effects.

## UDeathStateProcessor

1. **Purpose**: Handles the cleanup and lifecycle termination of dead Mass entities.
2. **Implementation (CPP Analysis)**:
   * Registers for `RemoveDeadUnit` and `HideUnit` signals.
   * `HandleRemoveDeadUnit`: Dispatched to `AsyncTask(ENamedThreads::GameThread)` to safely interact with `AUnitBase` actors, deselecting them and updating the HUD's `SelectedUnits` array.
   * `ExecuteServer`: Forces velocity to zero, increments death timers, and signals `EndDead` for final entity destruction after `DespawnTime`.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.1s).
4. **Component Architecture**: `UMassProcessor`. Requires `FMassActorFragment` for GameThread actor access.
5. **Network/Replication**: Server drives the destruction lifecycle; Client handles local actor hiding via `UUnitVisualManager`.

## UAttackStateProcessor

1. **Purpose**: Executes the "Melee" or "Ranged Impact" phase of combat.
2. **Implementation (CPP Analysis)**:
   * `Execute`: Checks if the target is still alive/valid. Increments `StateTimer`.
   * For melee units, if `StateTimer` <= `AttackDuration`, it triggers the `MeleeAttack` signal exactly once per cycle using `StateFrag.HasAttacked` latch.
   * Transitions entities to the `Pause` state upon completion of the attack duration.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.1s).
4. **Component Architecture**: `UMassProcessor`. Operates in `PostPhysics` / `Behavior`.
5. **Network/Replication**: Marked `Server | Standalone`. Combat impact logic is server-authoritative.

## UPatrolRandomStateProcessor

1. **Purpose**: Governs movement toward random waypoints within a designated patrol area.
2. **Implementation (CPP Analysis)**:
   * `Execute`: Monitors distance to the current `MoveTarget.Center`.
   * Upon reaching the destination (defined by `AcceptanceRadius * 4`), it clears movement via `StopMovement` and transitions the entity to `PatrolIdle`.
   * Constantly checks for valid targets to pivot into the `Chase` state.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.1s).
4. **Component Architecture**: `UMassProcessor`. Uses `FMassPatrolFragment`.
5. **Network/Replication**: Server-side authoritative logic.

## UIdleStateProcessor

1. **Purpose**: The default rest state for entities, managing target scanning and administrative behaviors.
2. **Implementation (CPP Analysis)**:
   * Implements "Friendly Follow" logic: If a friendly target is assigned, it calculates a ring position at `FollowRadius` using deterministic angular distribution.
   * Handles `HoldPosition`: Allows entities to transition to `Pause` (to attack) only if enemies enter range, but prevents chasing.
   * Manages automatic patrol reversion via `SetUnitsBackToPatrolTime`.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Update frequency.
   * `bSetUnitsBackToPatrol`, `SetUnitsBackToPatrolTime`: Configuration for automatic state reversion.
4. **Component Architecture**: `UMassProcessor`. Uses `FMassUnitPathFragment` to determine if it should ignore enemies while pathing.
5. **Network/Replication**: Server-side authoritative.

## URunStateProcessor

1. **Purpose**: The primary movement processor for non-combat travel.
2. **Implementation (CPP Analysis)**:
   * `ExecuteServer`: Handles complex "Follow" movement, including `UNavigationSystemV1::ProjectPointToNavigation` and obstacle avoidance. If following a building, it uses `LastGroundLocation` to stabilize Z-height.
   * `ExecuteClient`: Detects arrival at the `MoveTarget` locally and performs a bulk tag removal/addition to switch to `Idle` instantly for the local player.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Update frequency.
   * `bShowLogs`: Debug logging toggle.
4. **Component Architecture**: `UMassProcessor`. Integrates with `FMassVelocityFragment`.
5. **Network/Replication**: Explicit split between `ExecuteClient` and `ExecuteServer`. Movement is replicated via Mass bubbles, but state transitions are predicted on clients.

## UIsAttackedStateProcessor

1. **Purpose**: Handles a brief "stagger" or "reaction" state when an entity is damaged.
2. **Implementation (CPP Analysis)**:
   * `Execute`: Increments `StateTimer` against `IsAttackedDuration`.
   * Once the duration expires, it prioritizes transitioning to `Chase` if a target is available, otherwise it signals `SetUnitStatePlaceholder` to resume previous activity.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.1s).
4. **Component Architecture**: `UMassProcessor`. Requires `FMassCombatStatsFragment`.
5. **Network/Replication**: Server-side authoritative.

## UPostBindingInitProcessor

1. **Purpose**: A hook for logic that must execute once an actor is bound to a Mass entity.
2. **Implementation (CPP Analysis)**: Currently serves as a container for future initialization logic. Requires `FMassActorFragment`.
3. **Blueprint Interface**: `ExecutionInterval`.
4. **Component Architecture**: `UMassProcessor`. Configured for `EMassProcessingPhase::PostPhysics` in the `Tasks` group.
5. **Network/Replication**: Standard processor flags.

## UPatrolIdleStateProcessor

1. **Purpose**: Manages the stationary period at a patrol waypoint.
2. **Implementation (CPP Analysis)**:
   * `Execute`: Forces `Velocity.Value` to zero.
   * Generates a random `IdleDuration` per entity. After the timer expires, it performs a probability roll against `PatrolFrag.IdleChance` to decide whether to trigger `PISwitcher` (moving to the next waypoint).
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.5s).
4. **Component Architecture**: `UMassProcessor`. Uses `FMassPatrolFragment`.
5. **Network/Replication**: Server-side authoritative.

## UCastingStateProcessor

1. **Purpose**: Manages the state and timing for ability execution.
2. **Implementation (CPP Analysis)**:
   * `ExecuteServer`: Increments cast timers and signals `SyncCastTime`. Triggers `EndCast` upon completion. Sets `bRotateTowardsAbility` on the target fragment.
   * `ExecuteClient`: Mirrors timer logic and rotation flags.
   * `HandleClientSetToPlaceholder`: An `AsyncTask` on the GameThread that performs a full state transition on the client, updating both Mass tags and the `AUnitBase` actor state to ensure visual synchronization.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Throttles logic updates (Default 0.1s).
4. **Component Architecture**: `UMassProcessor`. Requires `FMassAIStateFragment` and `FMassCombatStatsFragment`.
5. **Network/Replication**: Uses `SignalEntityDeferred` for server-to-client sync of cast progress. Client handles local actor state via signal delegates.

## URunAnimationProcessor

1. **Purpose**: A utility processor for managing temporary tags used for animations or timed effects.
2. **Implementation (CPP Analysis)**:
   * `Execute`: Scans for `FRunAnimationTag`. Updates `StateTimer` against `FRunAnimationFragment::Duration`.
   * Uses `Context.Defer()` to remove both the tag and the fragment once the duration is reached.
3. **Blueprint Interface**: None.
4. **Component Architecture**: `UMassProcessor`. Lightweight, logic-only processor.
5. **Network/Replication**: Executes on all instances to keep tags synced.

## UMainStateProcessor

1. **Purpose**: The "God" processor for unit lifecycle, health monitoring, and global synchronization.
2. **Implementation (CPP Analysis)**:
   * `ExecuteServer`: Authoritatively handles health dropping below zero, signaling the `Dead` state. Manages the reversion of `LoseSightRadius` if it was temporarily extended. Triggers `SyncUnitBase` and `UnitSpawned` signals.
   * `ExecuteClient`: Monitors `FMassCombatStatsFragment` health. If <= 0, it bulk-removes all state tags and adds `FMassStateDeadTag` locally.
3. **Blueprint Interface**:
   * `ExecutionInterval`: Frequency of health/state checks.
4. **Component Architecture**: `UMassProcessor`. Central hub for state-wide signals.
5. **Network/Replication**: Distinguishes between server-authoritative death and client-side visual state cleanup.

---
