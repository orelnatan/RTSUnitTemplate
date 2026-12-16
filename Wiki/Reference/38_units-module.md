# Units Module — RTS Unit Template C++ Reference

*C++ Reference · Chapter 38 of 39 Units Module*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/units-module

This document provides a detailed technical analysis of the unit classes within the RTS Unit Template, focusing on their implementation, interface for designers, and architectural composition.

---

## AUnitBase

1. **Purpose**: The foundational class for all units and buildings in the template. It serves as the primary interface for combat logic (projectile spawning, damage handling), squad management, and world-space navigation feedback (NavMesh obstacle registration).
2. **Implementation (CPP Analysis)**:
   * **Combat**: `HandleProjectileImpact_Implementation` calculates final damage by subtracting Armor/Magic Resistance from the projectile's base damage or attacker's attributes. It uses `ApplyInvestmentEffect` to trigger secondary status effects.
   * **Navigation**: `Multicast_RegisterBuildingAsObstacle_Implementation` dynamically blocks the NavMesh. It spawns a proxy actor containing a `UBoxComponent` and `UNavModifierComponent` set to `UNavArea_Obstacle`, then notifies the `UNavigationSystemV1` to dirty the area.
   * **Projectile Spawning**: `GetProjectileSpawnLocation` implements a fallback logic: it first searches for a component tagged `ProjectileSpawn`. If missing, it queries Mass visual instances for a `bHasMuzzle` flag, otherwise it calculates an offset based on the unit's forward vector and `ProjectileSpawnOffset`.
3. **Blueprint Interface**:
   * **Properties**: `FollowUnit` (Unit to track), `CanMove`, `UnitIcon`, `Name`, `Type`, `CanAttack`, `bHoldPosition`.
   * **Functions**: `SpawnProjectileFromClass` (Spawns a projectile targeting an actor), `SetWaypoint` (Assigns a patrol path), `IsSquadHealthbarOwner` (Determines if this unit renders the group health bar).
4. **Component Architecture**: Initialized in the constructor with `AbilitySystemComponent` (replicated, minimal mode), `Attributes` (AttributeSet), and two `UNiagaraComponent`s (`Niagara_A`, `Niagara_B`) for persistent effects. It forces `GetCharacterMovement()->SetIsReplicated(false)` to offload movement to the Mass system.
5. **Network/Replication**: Replicates combat status (`CanAttack`, `UnitToChase`), asset paths (`MeshAssetPath`, `MeshMaterialPath`), and navigation data. Uses Reliable RPCs for gameplay-critical events like `ServerStartAttackEvent`.

---

## AConstructionUnit

1. **Purpose**: A specialized unit representing a building in progress. It acts as a visual proxy for construction sites, providing animations like oscillation or scale pulsation to indicate work.
2. **Implementation (CPP Analysis)**:
   * **Visual Logic**: It utilizes `FMassVisualEffectFragment` to run animations efficiently on the client. `MulticastStartRotateVisual_Implementation` sets flags in this fragment to trigger rotation logic in Mass processors.
   * **Pulsation Math**: `MulticastPulsateScale_Implementation` captures the current base scale of the `ISMComponent` and calculates min/max bounds based on `MinMultiplier` and `MaxMultiplier`.
   * **Termination**: `KillConstructionUnit` provides a clean way to zero health and hide the site immediately via a Server RPC.
3. **Blueprint Interface**:
   * **Properties**: `Worker` (Assigned construction unit), `WorkArea` (Associated build site), `ScaleZ` (Flag to match work area height), `PulsateMinMultiplier/MaxMultiplier`.
   * **Functions**: `MulticastStartRotateVisual`, `MulticastStartOscillateVisual`, `MulticastPulsateScale`.
4. **Component Architecture**: Inherits from `AUnitBase`. It is optimized for stationarity (`CanMove = false`).
5. **Network/Replication**: Replicates its `Worker` and `WorkArea` references to ensure all clients know which unit is building which site.

---

## ATransportUnit

1. **Purpose**: Manages the loading, unloading, and containment of units within a transport actor.
2. **Implementation (CPP Analysis)**:
   * **Loading**: `LoadUnit` validates the `TransportId`, `TeamId`, and `UnitSpaceNeeded`. It calls `MulticastApplyLoadEffects` which adds the `FMassStateStopMovementTag` to the unit's entity and hides its visuals via the `UUnitVisualManager`.
   * **Unloading**: `UnloadNextUnit` runs on a timer (`UnloadInterval`). It calculates a random position within `UnloadVariationMin/Max` and uses `LineTraceSingleByChannel` to find the ground. It calls `UpdateEntityStateOnUnload` to set the unit's `StoredLocation` and `MoveTarget` in Mass.
3. **Blueprint Interface**:
   * **Properties**: `IsATransporter`, `MaxTransportUnits`, `InstantLoadRange`, `UnloadOffset`, `UnitSpaceNeeded` (for the transported unit).
   * **Functions**: `LoadUnit`, `UnloadAllUnits`, `SetRdyForTransport`.
4. **Component Architecture**: Inherits from `APathSeekerBase`. It uses its root capsule for detection if `BindTransportOverlap` is called.
5. **Network/Replication**: Replicates the `LoadedUnits` array and `CurrentUnitsLoaded` count. Uses Reliable Multicasts (`MulticastApplyLoadEffects`, `MulticastApplyUnloadEffects`) to sync unit visibility and collision states.

---

## AGASUnit

1. **Purpose**: Integrates the Gameplay Ability System (GAS) into the unit hierarchy, providing support for ability queuing and attribute replication.
2. **Implementation (CPP Analysis)**:
   * **Ability Queuing**: `ActivateAbilityByInputID` checks `ActivatedAbilityInstance`. If busy, it adds the request to a `TQueue<FQueuedAbility>`. `ActivateNextQueuedAbility` is triggered via `OnAbilityEnded` or a fallback timer.
   * **Attribute Initialization**: `InitializeAttributes` applies the `DefaultAttributeEffect` (GameplayEffect) to set base stats. It also calls `UGameplayAbilityBase::ApplyActiveUpgradesToUnit` to inject global upgrades.
   * **Interaction**: `FireMouseHitAbility` maps mouse clicks to target locations inside the unit's `FMassAITargetFragment`, allowing abilities to use world-space targets.
3. **Blueprint Interface**:
   * **Properties**: `AbilitySystemComponent`, `Attributes`, `DefaultAbilities`, `AbilityQueueSize`, `MaxAbilityQueueSize`.
   * **Functions**: `ActivateAbilityByInputID`, `CancelCurrentAbility`, `GetAbilityDisplayObject` (Returns a proxy with the correct current cost).
4. **Component Architecture**: Composed of `UAbilitySystemComponentBase` and `UAttributeSetBase`.
5. **Network/Replication**: Replicates the ASC and Attributes. `ReplicatedAbilityCosts` syncs dynamic cost overrides to clients for accurate UI representation.

---

## APerformanceUnit

1. **Purpose**: A technical layer dedicated to performance optimization and client-side feedback (Fog of War, VFX/SFX pooling, and UI management).
2. **Implementation (CPP Analysis)**:
   * **Visibility**: Implements `IMassVisibilityInterface`. `SetEnemyVisibility` uses `SelectableTeamId` from the local `ACustomControllerBase` to determine if an enemy should be rendered based on fog settings.
   * **Effect Management**: `FireEffects` manages a pool of `ActiveNiagara` and `ActiveAudio` components. It uses `FTimerDelegate::CreateLambda` with `TWeakObjectPtr<APerformanceUnit>` to safely handle delayed impact effects even if the actor is destroyed.
   * **UI Optimization**: `HandleSquadHealthBarVisibility` logic ensures only one unit per `SquadId` renders the `USquadHealthBar` widget, reducing Slate draw calls significantly in large groups.
3. **Blueprint Interface**:
   * **Properties**: `MeleeImpactVFX`, `DeadSound`, `IsOnViewport`, `EnableFog`, `HideHealthBarUnitCount`.
   * **Functions**: `FireEffects`, `StopAllEffects`, `CheckHealthBarVisibility`.
4. **Component Architecture**: Inherits from `AMassUnitBase`.
5. **Network/Replication**: Replicates feedback references (`MeleeImpactVFX`, `DeadSound`, etc.) and visibility-related flags like `StopVisibilityTick` and `AbilityIndicatorVisibility`.

---
