# Mass Avoidance — RTS Unit Template C++ Reference

*C++ Reference · Chapter 21 of 39 Mass Avoidance*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-avoidance

## UUnitSeparationProcessor

1. **Purpose**: Applies lateral repulsion forces between nearby units to prevent clumping while maintaining group flow during movement and combat.
2. **Implementation (CPP Analysis)**:
   * **Throttling**: Uses `ExecutionInterval` to limit processing frequency.
   * **Logic**: Gathers unit information (`FClumpUnitInfo`) including team IDs, targets, and "bracing" status.
   * **Math**: Calculates lateral push vectors by finding the "Right" vector relative to a unit's forward direction. The force magnitude is derived from the overlap between units' capsule radii and configurable strength multipliers.
   * **Unreal-APIs**: Uses `UNavigationSystemV1::ProjectPointToNavigation` to validate locations on the NavMesh. It checks for `FMassSoftAvoidanceTag` to prevent units already pushed against walls from being further displaced by other units.
3. **Blueprint Interface**:
   * `Debug`: Visualizes repulsion circles and push vectors.
   * `RepulsionStrengthFriendly/Enemy/Worker`: Configurable force magnitudes.
   * `DistanceMultiplierFriendly/Enemy`: Scaling factors for separation distance.
   * `MaxCheckRadius`: Performance cap for proximity checks.
4. **Component Architecture**:
   * **Constructor**: Assigned to `UE::Mass::ProcessorGroupNames::Avoidance` group.
   * **Phase**: Runs in `EMassProcessingPhase::PrePhysics`.
   * **Requirements**: Accesses `FTransformFragment`, `FMassForceFragment` (ReadWrite), `FMassAITargetFragment`, `FMassCombatStatsFragment`, `FMassAgentCharacteristicsFragment`, and `FMassMoveTargetFragment`.
5. **Network/Replication**: Flags set for `Server | Client | Standalone` execution. Forces are calculated locally on each simulation instance.

## UUnitMovingAvoidanceProcessor

1. **Purpose**: Provides high-fidelity predictive avoidance for moving agents, extending the base Unreal Mass avoidance functionality to handle environment edges and complex agent interactions.
2. **Implementation (CPP Analysis)**:
   * **Delayed Start**: Uses `AvoidanceStartDelay` to prevent avoidance logic from firing immediately upon world start.
   * **Math**: Implements `ComputeClosestPointOfApproach` (CPA) using ray-capsule intersection logic to predict future collisions within a time horizon.
   * **Environment Logic**: Iterates through `FNavigationAvoidanceEdge` fragments. Calculates distance from edges using `LeftDir`. Applies both predictive (steering) and separation (pushing) forces based on proximity to obstacles.
3. **Blueprint Interface**:
   * `AvoidanceStartDelay`: Time in seconds before avoidance becomes active.
4. **Component Architecture**:
   * **Constructor**: Executes in the `Avoidance` group after `UnitMovementProcessor` and `LOD`.
   * **Phase**: `EMassProcessingPhase::PrePhysics`.
   * **Requirements**: Derived requirements from `UMassMovingAvoidanceProcessor` plus custom requirements for `UMassNavigationSubsystem`.
5. **Network/Replication**: `Standalone | Server | Client` execution flags.

## UDynamicObstacleRegProcessor

1. **Purpose**: Dynamically registers stationary units (idle, building, repairing, or paused) as obstacles in the Mass Navigation Grid, forcing moving units to path around them.
2. **Implementation (CPP Analysis)**:
   * **Grid Management**: Re-initializes the `UMassNavigationSubsystem` obstacle grid every interval with a cell size of 100.f.
   * **Subdivision**: For units with large radii, it generates a perimeter of smaller sub-obstacles to provide a more accurate collision silhouette for the grid search.
   * **Nav Volume Cleanup**: Tracks spawned navigation volumes in `SpawnedNavVolumes` and destroys them in the subsequent frame to avoid accumulation.
3. **Blueprint Interface**:
   * `Debug`: Draws red boxes for single obstacles and orange/yellow for subdivided ones.
   * `ExecutionInterval`: Frequency of grid updates.
   * `NullNavAreaClass`: The area class used to mark obstacles.
4. **Component Architecture**:
   * **Constructor**: Runs in `UE::Mass::ProcessorGroupNames::Tasks` group.
   * **Phase**: `EMassProcessingPhase::PrePhysics`.
   * **Special**: `bRequiresGameThreadExecution = true` for safe `UNavigationSystemV1` interaction.
5. **Network/Replication**: Standard local execution on server/clients.

## UUnitSoftAvoidanceProcessor

1. **Purpose**: A corrective processor that detects units pushed outside valid navigation areas or into "dirty" obstacle zones and applies forces to push them back to the NavMesh.
2. **Implementation (CPP Analysis)**:
   * **Detection**: Uses `ProjectPointToNavigation` with `ZExtent` (default 5000.f) to find valid ground. It queries `ARecastNavMesh` to check if a unit's current polygon is marked with `UNavArea_Obstacle`.
   * **Recovery Search**: If stuck in a dirty area, it performs a radial search at increasing distances (100f to 800f) to find the nearest "clean" NavMesh point.
   * **Force**: Applies `AvoidanceStrength` directed towards the target valid location.
3. **Blueprint Interface**:
   * `AvoidanceStrength`: Magnitude of the corrective force.
   * `ZExtent`: Vertical reach for NavMesh projection.
4. **Component Architecture**:
   * **Constructor**: Assigned to `Avoidance` group.
   * **Phase**: `EMassProcessingPhase::PrePhysics`.
   * **Tagging**: Deferentially adds/removes `FMassSoftAvoidanceTag` to indicate if a unit is currently undergoing recovery.
5. **Network/Replication**: `Server | Client | Standalone` execution flags to maintain simulation parity across the network.

---
