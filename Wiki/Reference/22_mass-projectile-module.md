# Mass Projectile Module — RTS Unit Template C++ Reference

*C++ Reference · Chapter 22 of 39 Mass Projectile Module*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-projectile-module

## UMassProjectileImpactProcessor

1. **Purpose**: Handles collision detection logic between Mass-based projectiles and units or the landscape. It manages damage application, piercing logic, and impact triggers.
2. **Implementation (CPP Analysis)**:
   * **Queries**: Defines `ProjectileQuery` (for active projectiles) and `UnitQuery` (for potential unit targets).
   * **Optimization**: Caches unit data (locations, teams, characteristics) into local arrays before processing projectiles to avoid repeated chunk iteration.
   * **Landscape Collision**: Checks for pre-calculated landscape impacts (`bHasLandscapeImpact`). Uses a distance squared check with a `SpeedBuffer` (`Speed * DeltaTime`) to prevent projectiles from passing through geometry between frames.
   * **Unit Collision**: Performs distance checks between projectiles and units. Uses `UnitCharFrags[j].GetRadiusInDirection` to calculate dynamic collision bounds based on unit orientation.
   * **Piercing Logic**: Tracks `HitEntities` in the `FMassProjectileFragment` (up to 16) to ensure single-hit-per-unit. Increments `PiercedTargets` and destroys the entity when `MaxPiercedTargets` is reached.
   * **Damage Dispatch**: On the server (`NM_Client` check), it resolves the `AUnitBase` actor from `FMassActorFragment` and calls `HandleProjectileImpact` directly.
3. **Blueprint Interface**: Uses `UnitSignals::ProjectileImpact` to signal hits to the Mass Signal Subsystem.
4. **Component Architecture**: Inherits from `UMassProcessor`. Configured for `EMassProcessingPhase::PostPhysics` with `bRequiresGameThreadExecution = true` due to direct Actor and Signal Subsystem interaction.
5. **Network/Replication**: Authoritative on the server for damage and CDO-based `GroundHit` logic. Clients perform visual cleanup (scale/move ISM, destroy Niagara components).

## UMassRotateToMouseProcessor

1. **Purpose**: Synchronizes the rotation of entities with the player's mouse cursor location in the world.
2. **Implementation (CPP Analysis)**:
   * **Local Input**: Retrieves the local player controller (`AExtendedControllerBase`) and performs a visibility line trace under the cursor to find the `CurrentMouseHit`.
   * **Server Replication**: Local clients call `Server_UpdateMouseLocation` to sync their target point to the server.
   * **Orientation Logic**: Calculates the target quaternion using `Dir.ToOrientationQuat()` (ignoring Z-axis difference).
   * **Interpolation**: Uses `FQuat::Slerp` for smooth rotation based on `Characteristics[i].RotationSpeed`.
   * **Actor Sync**: If a bound Actor exists, it calls `Actor->SetActorRotation` to keep the visual representation in sync with the Mass fragment.
3. **Blueprint Interface**: Reacts to `UnitSignals::UpdateMouseLocation`.
4. **Component Architecture**: Inherits from `UMassProcessor`. Runs in `PostPhysics` phase. Requires game thread execution for accessing Player Controllers and Actors.
5. **Network/Replication**: Uses `AExtendedControllerBase::ReplicatedMouseLocation` to drive rotation on the server and non-owning clients.

## UProjectileVisualManager

1. **Purpose**: A World Subsystem that manages the lifecycle of Mass projectiles and provides optimized Instanced Static Mesh (ISM) pooling.
2. **Implementation (CPP Analysis)**:
   * **ISM Pooling**: Maintains an `ISMPool` (`TMap<FMeshMaterialKey, UInstancedStaticMeshComponent*>`) to share ISM components across different projectile types with identical mesh/material/shadow settings.
   * **Manager Actor**: Spawns and manages a transient `ProjectileVisualISMManagerActor` as a container for all pooled ISM components.
   * **Spawning Logic**: `SpawnMassProjectile` handles entity creation, fragment initialization, and CDO parameter caching. It includes a `FMassDeferredSetCommand` wrapper to allow safe spawning during Mass processing phases.
   * **Pre-calculation**: Performs initial line traces for `EnergyWall` and `Landscape` impacts at spawn time to optimize subsequent frame-by-frame processor checks.
   * **VFX Management**: Spawns and attaches Niagara systems (`Niagara_A`, `Niagara_B`) to the manager actor's root.
3. **Blueprint Interface**:
   * `SpawnMassProjectile`: Primary API for launching mass projectiles with extensive parameter overrides (Homing, Arc, Damage, etc.).
   * `GetProjectileTransform`: Utility to retrieve world transform from a Mass entity handle.
4. **Component Architecture**: Inherits from `UWorldSubsystem`.
5. **Network/Replication**: Implements client-side entity handle resolution. Since handles are not replicated, it uses `UMassActorBindingComponent` to find the correct `ShooterEntity` and `TargetEntity` handles locally on clients based on the provided AActor pointers.

## UMassProjectileMovementProcessor

1. **Purpose**: Simulates projectile trajectories, covering linear flight, parabolic arcs, and complex homing behaviors.
2. **Implementation (CPP Analysis)**:
   * **CDO Synchronization**: Periodically (every 120 frames) updates fragment variables (RotationSpeed, MaxLifeTime, etc.) from the `AProjectile` Class Default Object (CDO) to support live-tweaking.
   * **Trajectory Types**:
     + **Linear**: Standard direction-based movement.
     + **Arc**: Uses `FMath::Lerp` with a parabolic height offset: `4.0 * EffectiveArcHeight * Alpha * (1.0 - Alpha)`.
     + **Homing**: Implements spiral movement using sine/cosine offsets. The `HomingMaxSpiralRadius` is dynamically reduced as the projectile nears the target to prevent infinite circling.
   * **Collision Check (Wall)**: Monitors distance to pre-calculated `WallImpactLocation`. Triggers `HandleProjectileImpact` or VFX via `FireEffectsAtLocation` on the server when the wall is reached.
   * **Visual Updates**: Updates ISM instance transforms and Niagara component world transforms every frame based on the entity's current `FTransformFragment`.
3. **Blueprint Interface**: Internal processor; does not expose direct UFUNCTIONS.
4. **Component Architecture**: Inherits from `UMassProcessor`. Phase: `PostPhysics`. `bRequiresGameThreadExecution = true` for Niagara and ISM component updates.
5. **Network/Replication**: Ensures visual consistency on clients by forcing ISM visibility (`SetHiddenInGame(false)`) and deactivating Niagara components upon entity destruction.

---
