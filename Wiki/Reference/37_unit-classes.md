# Unit Classes — RTS Unit Template C++ Reference

*C++ Reference · Chapter 37 of 39 Unit Classes*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/unit-classes

This document provides a technical deep-dive into the unit hierarchy and class architecture of the RTS Unit Template.

## AGASUnit

1. **Purpose**: Integration point for Unreal's Gameplay Ability System (GAS), providing ability granting, activation, and queuing logic.
2. **Implementation (CPP Analysis)**:
   * Implements `IAbilitySystemInterface` to provide access to `AbilitySystemComponentBase`.
   * Manages an `AbilityQueue` (TQueue) to handle ability requests while the ASC is busy, preventing input loss.
   * `ActivateAbilityByInputID` maps `EGASAbilityInputID` to ability specs and handles queuing logic via `QueSnapshot`.
   * `InitializeAttributes` applies the `DefaultAttributeEffect` (Gameplay Effect) to set starting stats.
   * Uses `EGameplayEffectReplicationMode::Minimal` for optimized networking.
3. **Blueprint Interface**:
   * `DefaultAbilities`: Array of starting abilities.
   * `MaxAbilityQueueSize`: Limit for queued ability requests.
   * `CancelCurrentAbility()`: Forces termination of active ability and clears snapshots.
   * `GetAbilityDisplayObject()`: Helper to retrieve proxy objects for UI display with correct costs.
4. **Component Architecture**:
   * `AbilitySystemComponent`: Core GAS component.
   * `Attributes`: `UAttributeSetBase` for unit statistics.
5. **Network/Replication**:
   * Replicates ASC and AttributeSet.
   * `ReplicatedAbilityCosts`: Syncs dynamic ability cost changes to clients.
   * `QueSnapshot`: Mirrors the server-side queue for client-side UI prediction.

## ALevelUnit

1. **Purpose**: Manages experience progression, character leveling, and the allocation of talent points into attributes.
2. **Implementation (CPP Analysis)**:
   * `Tick` handles health and shield regeneration based on `Attributes` values.
   * `LevelUp_Implementation` processes experience consumption and increments `CharacterLevel`.
   * `InvestPointInto...` functions apply specialized `UGameplayEffect` classes to permanently modify attributes.
   * `AutoLevelUp` iterates through `AutolevelConfig` to automatically spend points.
   * Integrates with `UTalentSaveGame` for persistence.
3. **Blueprint Interface**:
   * `LevelData`: Struct containing XP, Level, and Talent/Ability points.
   * `LevelUpData`: Defines XP requirements and max levels.
   * `AutolevelConfig`: Array defining how points are distributed during auto-leveling.
   * `SaveLevelDataAndAttributes()`: Persists unit state to a save slot.
4. **Component Architecture**: Inherits from `AGASUnit`.
5. **Network/Replication**:
   * Replicates `LevelData` and `LevelUpData`.
   * `OnRep_LevelData` triggers `LevelVisibilityCheck` to update UI/visuals on level-up.
   * Investment effects are replicated via standard GAS mechanics.

## AAbilityUnit

1. **Purpose**: Intermediate class handling predefined ability sets and movement acceleration logic (e.g., for charges).
2. **Implementation (CPP Analysis)**:
   * `TeleportToValidLocation` uses `LineTraceSingleByChannel` for ground verification and synchronizes the Mass entity via `StoredLocation`.
   * `Accelerate` logic uses `FMath::VInterpTo` to drive `LaunchCharacter` for smooth speed ramping during abilities.
   * `ActivateStartAbilitiesOnSpawn` uses `FTimerManager` to defer activation, ensuring unit initialization is complete.
3. **Blueprint Interface**:
   * `StartAbilities`: Abilities activated automatically on spawn.
   * `OffensiveAbilities`, `DefensiveAbilities`, `AttackAbilities`, `ThrowAbilities`: Classified ability buckets.
   * `SetUnitState()`: Transitions unit through states like `Idle`, `Run`, `Attack`, etc., triggering BP events.
   * `IsWorker`: Flag to toggle worker-specific state logic.
4. **Component Architecture**: Inherits from `ALevelUnit`.
5. **Network/Replication**:
   * Replicates `UnitState`, `UnitStatePlaceholder`, and `StoredUnitState` to keep animation and AI logic in sync.

## ASpawnerUnit

1. **Purpose**: Base class for actors that spawn `APickup` objects based on probability and data table definitions.
2. **Implementation (CPP Analysis)**:
   * `CreateSpawnDataFromDataTable` parses rows into `FSpawnData` structs.
   * `SpawnPickupWithProbability` uses `FMath::RandRange` (0-100) against `ProbabilityArray`.
   * `SpawnPickup` utilizes `SpawnActorDeferred` to set `TeamId` and `MaxLifeTime` before finishing spawning.
3. **Blueprint Interface**:
   * `SpawnDataTable`: Reference to the definitions of items to spawn.
   * `SpawnPickupsArray()`: Iterates and spawns all defined pickups.
   * `TeamId`: Assigned to all spawned pickups.
4. **Component Architecture**: Inherits from `ACharacter`.
5. **Network/Replication**:
   * Replicates `TeamId`, `SquadId`, and tags (`UnitTags`, `AbilitySelectionTag`, `TalentTag`).

## APathSeekerBase

1. **Purpose**: Basic support for Dijkstra-based navigation data storage.
2. **Implementation (CPP Analysis)**:
   * Stores start/end points and a `FDijkstraMatrix` for custom pathfinding logic.
3. **Blueprint Interface**:
   * `DijkstraStartPoint`, `DijkstraEndPoint`: Path targets.
   * `FollowPath`: Boolean toggle for custom movement logic.
4. **Component Architecture**: Inherits from `APerformanceUnit`.
5. **Network/Replication**: Inherits replication from parent classes.

## AMassUnitBase

1. **Purpose**: Primary bridge between standard Actors and the Mass Entity ECS, managing entity life cycles and high-performance visuals.
2. **Implementation (CPP Analysis)**:
   * `GetMassEntityData`: Robust helper to retrieve `FMassEntityManager` and `FMassEntityHandle`.
   * `SwitchEntityTagByState`: Synchronizes Actor states to Mass tags (e.g., `FMassStateIdleTag`, `FMassStateAttackTag`).
   * Implements extensive smooth-interpolation (tweens) for ISM instances (Rotation, Location, Scale).
   * `SyncTranslation`/`SyncRotation`: Manually pushes Actor transforms to the Mass `FTransformFragment`.
3. **Blueprint Interface**:
   * `MassActorBindingComponent`: Handles the link between Actor and Entity.
   * `ISMComponent`: Visual representation for Mass-driven units.
   * `InitializeAdditionalISM()`: Allows registering extra ISM components for complex visual units.
   * `StartCharge()`: High-level interface to trigger Mass-based charging movement.
4. **Component Architecture**:
   * `UMassActorBindingComponent`: Manages entity binding.
   * `UInstancedStaticMeshComponent`: Main visual.
   * `USelectionDecalComponent`: Selection indicator.
   * `UWidgetComponent`: Two components for Health and Timer bars.
5. **Network/Replication**:
   * Replicates visual effect parameters (`Rep_VE_...`) for pulsate, rotate, oscillate, and dish-rotation effects.
   * Uses `NetMulticast` to trigger linear visual transitions on all clients.

## APerformanceUnit

1. **Purpose**: Optimized handling of visual/audio effects, visibility logic (Fog of War), and shared squad UI.
2. **Implementation (CPP Analysis)**:
   * `ComputeLocalVisibility`: Core logic for Fog of War, checking initialization, invisibility tags, and viewport status.
   * `FireEffects`: Spawns Niagara/Audio with delays, tracking them in `ActiveNiagara` and `ActiveAudio` arrays for cleanup.
   * `HandleSquadHealthBarVisibility`: Logic to determine if this unit is the "Squad Leader" responsible for rendering the shared healthbar.
   * `IMassVisibilityInterface`: Overrides for Mass-driven visibility updates.
3. **Blueprint Interface**:
   * `DeadVFX`, `MeleeImpactVFX`: Visual effect references.
   * `FireEffectsAtLocation()`: Utility to spawn visual/audio at specific points with kill delays.
   * `StopAllEffects()`: Instant cleanup of all tracked transient effects.
4. **Component Architecture**: Inherits from `AMassUnitBase`. Manages transient arrays for `ActiveNiagara` and `ActiveAudio`.
5. **Network/Replication**:
   * Replicates effect parameters (Scale, Sound, Delays) and `IsInitialized`.
   * `SetEnemyVisibility` (override): Logic for team-based detection synchronization.

## AUnitBase

1. **Purpose**: The foundational class for all units, combining GAS, Mass, AI, and combat logic.
2. **Implementation (CPP Analysis)**:
   * `SetHealth`: Authoritative health management with 25%/50% threshold events for BP feedback.
   * `SpawnProjectileFromClass`: Complex multi-projectile logic supporting Homing (spirals/interp), Twin-shots (side-by-side), and Spread. Supports both standard Actors and Mass Projectiles.
   * `GetProjectileSpawnLocation`: Searches for components tagged "ProjectileSpawn" before falling back to calculated offsets.
   * `SpawnUnitsFromParameters`: Advanced factory method for dynamic unit spawning (summons, squads).
   * `Multicast_RegisterBuildingAsObstacle`: Dynamic NavMesh modification using a spawned proxy actor.
3. **Blueprint Interface**:
   * `UnitToChase`, `FollowUnit`, `NextWaypoint`: Navigation and targeting targets.
   * `ProjectileBaseClass`: Class to spawn for attacks.
   * `ApplyFollowTarget()`: Command for friendly follow behavior.
   * `SetNextUnitToChase()`: Picks the next target for sensory input (detection).
4. **Component Architecture**:
   * Inherits from `AWorkingUnitBase`.
   * Contains core GAS components, two Niagara components for build/generic effects, and cached references to `BoxCollisionComponent`.
5. **Network/Replication**:
   * Replicates combat state flags: `CanAttack`, `bHoldPosition`, `bIsInvisible`.
   * `IncrementMassProjectileFireCounter`: Minimal overhead replication for high-frequency shooting via Mass.

## AWorkingUnitBase

1. **Purpose**: Implements resource gathering, construction site management, and worker-specific visual management.
2. **Implementation (CPP Analysis)**:
   * `SpawnWorkAreaReplicated`: Handles snapping logic for Extension areas using `EExtensionSnapMethod` (Snap 1, 2, 4, 8 way).
   * `OnRep_CarryingResourceType`: Uses `UResourceVisualManager` to update the unit's visual entity based on what it is carrying.
   * Manages the lifecycle of `AWorkArea` and `AWorkResource`.
3. **Blueprint Interface**:
   * `ResourcePlace`: Target resource area.
   * `BuildArea`: Target construction area.
   * `ResourceExtractionTime`: Speed of gathering.
   * `Niagara_Build`: Visual effect for building state.
4. **Component Architecture**: Inherits from `ATransportUnit`.
5. **Network/Replication**:
   * Replicated props: `CurrentDraggedWorkArea`, `ResourcePlace`, `Base`, `BuildArea`, `CarryingResourceType`.

## ATransportUnit

1. **Purpose**: Logic for vehicles or structures that can load and transport other units.
2. **Implementation (CPP Analysis)**:
   * `LoadUnit`: Validates `TeamId`, `TransportId`, and `UnitSpaceNeeded` before adding to `LoadedUnits`.
   * `UnloadNextUnit`: Uses `FTimerManager` for gradual unloading. Performs a `LineTraceSingleByChannel` to find safe ground for the unit.
   * `MulticastApplyLoadEffects`/`MulticastApplyUnloadEffects`: Synchronizes visual and collision state for units entering/exiting transport (toggling visibility in Mass and Actors).
3. **Blueprint Interface**:
   * `IsATransporter`: Flag to enable logic.
   * `MaxTransportUnits`, `MaxSpacePerUnitAllowed`: Capacity constraints.
   * `UnloadInterval`: Delay between units exiting.
4. **Component Architecture**: Inherits from `APathSeekerBase`. Binds logic to `CapsuleComponent` overlaps.
5. **Network/Replication**:
   * Replicates `LoadedUnits`, `CurrentUnitsLoaded`, and transport configuration.

## ABuildingBase

1. **Purpose**: Stationary units used for resource drop-off, base building, and territorial control.
2. **Implementation (CPP Analysis)**:
   * `SwitchResourceArea`: Intelligent worker redistribution logic that filters available `AWorkArea` by distance using a multiplier.
   * `SpawnEnergyWall`: Creates connections between buildings (Origins and Extensions).
   * `IsLocationInBeaconRange`: Utility to check if a location is covered by territorial beacons.
3. **Blueprint Interface**:
   * `IsBase`: Flag to act as a resource drop-off point.
   * `BeaconRange`: Radius for territorial coverage.
   * `ExtensionSnapMethod`: Snapping behavior for building extensions.
   * `SetEnergyWallsActive()`: Toggles connections.
4. **Component Architecture**: Inherits from `AUnitBase`. Manages internal array of `AEnergyWall` actors.
5. **Network/Replication**:
   * Replicates `EnergyWallArray`.
   * Uses `MulticastRotateNiagaraToOrigin` for orienting construction effects.

## AConstructionUnit

1. **Purpose**: Represents a visual and logical placeholder for a building currently under construction.
2. **Implementation (CPP Analysis)**:
   * Drives complex visual animations (Spin, Oscillation, Pulsation) directly into Mass `FMassVisualEffectFragment`.
   * `ResolveVisualComponent`: Finds appropriate mesh component for animations.
   * `KillConstructionUnit`: Authoritative cleanup upon completion or destruction.
3. **Blueprint Interface**:
   * `Worker`: The unit assigned to build.
   * `WorkArea`: The area being built.
   * `ScaleZ`: If true, matches visual Z scale to the `WorkArea` bounds.
4. **Component Architecture**: Inherits from `AUnitBase`.
5. **Network/Replication**:
   * Replicates `Worker` and `WorkArea`.
   * Uses `NetMulticast` to trigger and synchronize visual animation states across clients.

## AHealingUnit

1. **Purpose**: Specialized support unit logic for target selection and healing actor management.
2. **Implementation (CPP Analysis)**:
   * `SetNextUnitToChaseHeal`: Filters `UnitsToChase` for units with `Health < MaxHealth`, prioritizing the lowest health value within the `SightRadius`.
   * `SpawnHealActor`: Spawns a dedicated actor at the target's location with configurable scale and offset.
3. **Blueprint Interface**:
   * `HealingActorBaseClass`: Class of the healing effect actor.
   * `HealActorScale`, `HealActorSpawnOffset`: Visual configuration.
   * `SetNextUnitToChaseHeal()`: Logic trigger for AI support behavior.
4. **Component Architecture**: Inherits from `AUnitBase`.
5. **Network/Replication**: Uses `MultiCastStartHealingEvent` to synchronize visual healing triggers.

## ASpeakingUnit

1. **Purpose**: Units that interact with story triggers via speech bubbles and localized audio.
2. **Implementation (CPP Analysis)**:
   * `PlaySoundOnce`: Utility with cooldown to prevent audio overlap. Integrates with `UStoryTriggerQueueSubsystem` for global volume control.
   * Manages `SpeechBubble` widget state and visibility based on distance.
3. **Blueprint Interface**:
   * `Text_Id`: ID for data table lookup of speech strings.
   * `SpeechVolume`, `BackgroundVolume`: Audio levels.
   * `SpeechBubbleWidgetCompLocation`: Placement for the bubble.
4. **Component Architecture**: Inherits from `AUnitBase`. Contains a `UWidgetComponent` for `USpeechBubble`.
5. **Network/Replication**: Inherits replication from `AUnitBase`.

---
