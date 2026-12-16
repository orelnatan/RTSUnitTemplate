# Characters Unit — RTS Unit Template C++ Reference

*C++ Reference · Chapter 9 of 39 Characters Unit*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/characters-unit

## ASpawnerUnit

1. **Purpose**: Primary base class for units, responsible for spawning mechanics, DataTable integration, and basic unit identification (Team/Squad).
2. **Implementation (CPP Analysis)**:
   * `CreateSpawnDataFromDataTable()`: Uses `UDataTable::GetRowNames` and `FindRow<FSpawnData>` to populate a local array for procedural spawning.
   * `SpawnPickupWithProbability()`: Implements conditional spawning using `FMath::RandRange(0.f, 100.f)` against a probability threshold.
   * `UnitControlTimer`: A replicated float used as a shared clock for state machine synchronization in AI controllers.
3. **Blueprint Interface**:
   * **Properties**: `SpawnDataTable` (UDataTable), `UnitTags` (FGameplayTagContainer), `TeamId` (int), `SquadId` (int).
   * **Functions**: `CreateSpawnDataFromDataTable`, `SpawnPickup`, `SpawnPickupsArray`.
4. **Component Architecture**: Extends `ACharacter`. Standard character components without additional sub-objects in the constructor.
5. **Network/Replication**: Replicates `TeamId`, `SquadId`, `UnitTags`, and `UnitControlTimer`. Spawning logic is server-authoritative.

## AGASUnit

1. **Purpose**: Integration layer for the Unreal Gameplay Ability System (GAS), featuring a robust ability queuing mechanism.
2. **Implementation (CPP Analysis)**:
   * `AbilityQueue`: A `TQueue<FQueuedAbility>` that stores activation requests when the ASC is busy or on cooldown.
   * `ActivateAbilityByInputID()`: Logic handles either immediate activation or enqueuing. It captures `FHitResult` and `APlayerController` for late activation.
   * `GetAbilityDisplayObject()`: Manages a `AbilityProxyCache` (TMap) to provide UI-friendly proxy objects with synchronized `ConstructionCost` data on clients.
3. **Blueprint Interface**:
   * **Properties**: `AbilitySystemComponent`, `Attributes`. `AbilityQueueSize`, `MaxAbilityQueueSize`. `DefaultAbilities` through `FourthAbilities`.
   * **Functions**: `CancelCurrentAbility()`, `ActivateAbilityByInputID()`, `GetAbilityDisplayObject()`.
4. **Component Architecture**:
   * `UAbilitySystemComponentBase`: Replicated using `Minimal` mode for performance.
   * `UAttributeSetBase`: Holds replicated gameplay attributes.
5. **Network/Replication**: Replicates ASC, Attributes, `QueSnapshot`, and `ReplicatedAbilityCosts`. `UpdateReplicatedAbilityCost` allows the server to broadcast dynamic price changes to client UIs.

## ALevelUnit

1. **Purpose**: Manages unit progression, experience scaling, and attribute/talent investment.
2. **Implementation (CPP Analysis)**:
   * `Tick()`: Implements server-side attribute regeneration for Health and Shield using `Attributes->SetAttribute...` methods.
   * `LevelUp_Implementation()`: Authoritative logic to increment level, award points, and consume XP. Triggers `OnLevelUp` BP event.
   * `ApplyInvestmentEffect()`: Uses `AbilitySystemComponent->ApplyGameplayEffectToSelf` to permanently modify attributes via talent investment.
3. **Blueprint Interface**:
   * **Properties**: `LevelData`, `LevelUpData`. Investment GE classes (e.g., `StaminaInvestmentEffect`). `AutolevelConfig`.
   * **Functions**: `LevelUp()`, `AutoLevelUp()`, `InvestPointIntoStamina()`, `ResetTalents()`.
4. **Component Architecture**: Inherits from `AGASUnit`.
5. **Network/Replication**: Replicates `LevelData` (using `OnRep_LevelData` for UI updates), `LevelUpData`, and all investment GameplayEffect classes.

## AAbilityUnit

1. **Purpose**: Orchestrates high-level unit states and specialized movement utilities (teleportation, acceleration).
2. **Implementation (CPP Analysis)**:
   * `TeleportToValidLocation()`: Uses `LineTraceSingleByChannel` for ground detection and valid placement. Crucially updates `FMassAIStateFragment::StoredLocation` to ensure Mass AI continuity.
   * `SetUnitState()`: State machine transitioner that invokes BP implementable events (e.g., `StartedMoving`, `GotAttacked`).
   * `Accelerate()`: Timer-driven (0.1s) implementation using `FMath::VInterpTo` and `LaunchCharacter` for smooth physics-based movement.
3. **Blueprint Interface**:
   * **Properties**: `UnitState`, `UnitStatePlaceholder`. GAS Input IDs (`OffensiveAbilityID` etc.). `IsWorker`.
   * **Functions**: `TeleportToValidLocation()`, `SetUnitState()`, `SpendAbilityPoints()`.
4. **Component Architecture**: Inherits from `ALevelUnit`.
5. **Network/Replication**: Replicates `UnitState`, `UnitStatePlaceholder`, and `StoredUnitState`.

## AMassUnitBase

1. **Purpose**: Critical bridge between standard Actors and the high-performance Mass Entity Subsystem, providing visual synchronization for Mass entities.
2. **Implementation (CPP Analysis)**:
   * `SyncTranslation()`/`SyncRotation()`: Manual synchronization methods that push Actor state into Mass `FTransformFragment`.
   * `MulticastRotateActorLinear()`/`MulticastMoveISMLinear()`: Smooth interpolation system that uses `FTimerHandle` (linear/easing) to move visuals on clients without full Actor ticks.
   * `StartCharge()`: Injects `FMassChargeTimerFragment` and `FMassStateChargingTag` into the Mass entity to drive high-speed movement processors.
3. **Blueprint Interface**:
   * **Properties**: `MassActorBindingComponent`, `ISMComponent`. `IsFlying`, `FlyHeight`.
   * **Functions**: `StopMassMovement()`, `SetInvisibility()`, `SyncTranslation()`, `MulticastRotateISMLinear()`.
4. **Component Architecture**:
   * `UMassActorBindingComponent`: Primary Mass integration component.
   * `UInstancedStaticMeshComponent`: Visual representation for Mass-driven units.
   * `USelectionDecalComponent`: Selection visual.
5. **Network/Replication**: Replicates visual state (`bUseSkeletalMovement`, `IsFlying`), ISM component reference, and a wide array of visual effect parameters (`Rep_VE_*`) for synchronized client-side animations.

## APerformanceUnit

1. **Purpose**: Manages visibility, Fog of War integration, and shared visual UI elements for performance optimization.
2. **Implementation (CPP Analysis)**:
   * `ComputeLocalVisibility()`: Implements `IMassVisibilityInterface` to cull units based on viewport, Fog of War, and team relationship.
   * `HandleSquadHealthBarVisibility()`: Elects a squad leader to display a shared `USquadHealthBar` while collapsing others to reduce UI draw calls.
   * `FireEffects()`: Manages pooled VFX/SFX lifecycles using `ActiveNiagara` and `ActiveAudio` maps.
3. **Blueprint Interface**:
   * **Properties**: `MeleeImpactVFX`, `DeadVFX`. `EnableFog`, `IsVisibleEnemy`, `bIsInvisible`.
   * **Functions**: `CheckHealthBarVisibility()`, `StopAllEffects()`, `SpawnDamageIndicator()`.
4. **Component Architecture**: Inherits from `AMassUnitBase`.
5. **Network/Replication**: Replicates visibility flags (`StopVisibilityTick`, `bIsInvisible`) and impact effect assets/parameters.

## APathSeekerBase

1. **Purpose**: Foundation for custom pathfinding solutions, specifically tailored for Dijkstra matrix navigation.
2. **Implementation (CPP Analysis)**: Minimal logic base containing `FDijkstraMatrix` data structures.
3. **Blueprint Interface**:
   * **Properties**: `DijkstraStartPoint`, `DijkstraEndPoint`, `FollowPath`, `EnteredNoPathFindingArea`.
4. **Component Architecture**: Inherits from `APerformanceUnit`.
5. **Network/Replication**: Replicates pathfinding state through inherited properties.

## ATransportUnit

1. **Purpose**: Logic for container-based unit transportation (loading/unloading units).
2. **Implementation (CPP Analysis)**:
   * `LoadUnit()`: Validates `TransportId` and space requirements before adding units to the replicated `LoadedUnits` array.
   * `UnloadNextUnit()`: Timer-driven recursive unloading (interval based). Uses line traces for ground alignment and `NetMulticast` to restore unit visibility/collision on all clients.
   * `MulticastApplyLoadEffects()`: Disables collision and detection, and notifies `UUnitVisualManager` to hide unit visuals across the network.
3. **Blueprint Interface**:
   * **Properties**: `IsATransporter`, `MaxTransportUnits`, `TransportId`, `UnitSpaceNeeded`.
   * **Functions**: `LoadUnit()`, `UnloadAllUnits()`.
4. **Component Architecture**: Extends `APathSeekerBase`. Proximity-based loading triggered via `OnCapsuleOverlapBegin`.
5. **Network/Replication**: Replicates `LoadedUnits`, `MaxTransportUnits`, `CurrentUnitsLoaded`, and `IsATransporter`.

## AWorkingUnitBase

1. **Purpose**: Specialized unit logic for workers, focusing on resource extraction and construction.
2. **Implementation (CPP Analysis)**:
   * `SpawnWorkAreaReplicated()`: Authoritative spawning of `AWorkArea`. Contains complex snapping math for extensions (None, 1-way, 2-way, 4-way, 8-way) using `FMath::Atan2` and `RoundToFloat`.
   * `OnRep_CarryingResourceType()`: Synchronizes carried resource visuals via `UResourceVisualManager`.
3. **Blueprint Interface**:
   * **Properties**: `ResourcePlace`, `Base`, `BuildArea`. `CarryingResourceType`. `RepairDistance`, `RepairHealth`.
   * **Functions**: `SpawnWorkAreaReplicated()`, `StartBuild()`.
4. **Component Architecture**: Inherits from `ATransportUnit`.
5. **Network/Replication**: Replicates `ResourcePlace`, `Base`, `BuildArea`, `CarryingResourceType`, and `CurrentDraggedWorkArea`.

## AUnitBase

1. **Purpose**: The core RTS unit class, aggregating combat, navigation, and high-level gameplay systems.
2. **Implementation (CPP Analysis)**:
   * `SpawnProjectileFromClass()`: Unified spawning logic for Actor and Mass projectiles. Supports "TwinProjectile" offsets and multi-shot spread patterns.
   * `Multicast_RegisterBuildingAsObstacle()`: Procedurally generates `NavObstacleProxy` actors with `UNavModifierComponent` to block navigation.
   * `OnAttributeChanged()`: Real-time GAS attribute change listener that drives healthbar UI visibility and popups.
3. **Blueprint Interface**:
   * **Properties**: `UnitIcon`, `Name`. `CanAttack`, `bHoldPosition`. `SummonedUnitsDataSet`.
   * **Functions**: `SpawnUnitsFromParameters()`, `ApplyFollowTarget()`, `HandleProjectileImpact()`.
4. **Component Architecture**:
   * `BoxCollisionComponent`: Tagged collision for building alignment.
   * `Niagara_A/B`: Standard unit effect components.
5. **Network/Replication**: Extensive replication of combat state (`UnitToChase`, `FollowUnit`), navigation (`NextWaypoint`, `RunLocation`), and visual assets (`MeshAssetPath`, `MeshMaterialPath`).

## ASpeakingUnit

1. **Purpose**: Narrative-focused unit class for dialogue and localized speech audio.
2. **Implementation (CPP Analysis)**:
   * `PlaySoundOnce()`: Integrates with `UStoryTriggerQueueSubsystem` for global volume scaling and `UGameplayStatics::SpawnSoundAtLocation`.
   * `Tick()`: Manages `USpeechBubble` timer synchronization and audio playback states.
3. **Blueprint Interface**:
   * **Properties**: `SpeechBubbleWidgetComp`, `SpeechVolume`, `Text_Id`.
   * **Functions**: `SetSpeechWidgetText()`.
4. **Component Architecture**: Extends `AUnitBase`. Constructor initializes `SpeechBubbleWidgetComp` (UWidgetComponent).
5. **Network/Replication**: Inherited.

## AHealingUnit

1. **Purpose**: Support unit implementation for restorative mechanics.
2. **Implementation (CPP Analysis)**:
   * `SetNextUnitToChaseHeal()`: Iterative search of `UnitsToChase`, prioritizing targets with `Attributes->GetHealth() < GetMaxHealth()` and the lowest absolute value.
   * `SpawnHealActor()`: Spawns a `AHealingActor` proxy to apply restorative GameplayEffects at a target's location.
3. **Blueprint Interface**:
   * **Properties**: `HealActorSpawnOffset`, `HealingActorBaseClass`.
   * **Functions**: `SpawnHealActor()`, `SetNextUnitToChaseHeal()`.
4. **Component Architecture**: Inherits from `AUnitBase`.
5. **Network/Replication**: Broadcasts healing events via `MultiCastStartHealingEvent`.

## ABuildingBase

1. **Purpose**: Stationary structure class with grid-aware worker distribution and procedural connection logic.
2. **Implementation (CPP Analysis)**:
   * `SwitchResourceArea()`: Advanced worker balancing algorithm. Uses `ResourceDistanceMultiplier` to filter `CloseWorkPlaces` and `AResourceGameMode` for team-based distribution.
   * `SpawnEnergyWall()`: Procedural spawning and multicast initialization of `AEnergyWall` connections between structures.
3. **Blueprint Interface**:
   * **Properties**: `IsBase`, `BeaconRange`. `ExtensionSnapMethod`. `EnergyWallClass`.
   * **Functions**: `SetEnergyWallsActive()`, `IsInBeaconRange()`.
4. **Component Architecture**: Extends `AUnitBase`. Sets `bIsBuilding = true` and `CanMove = false` in the constructor.
5. **Network/Replication**: Replicates `EnergyWallArray` for connected structural networks.

## AConstructionUnit

1. **Purpose**: Represents a structure in progress, utilizing Mass visual effects for build-phase animations.
2. **Implementation (CPP Analysis)**:
   * Visual Build Pipeline: Drives rotation, oscillation, and pulsation effects via Mass `FMassVisualEffectFragment`, bypassing standard Actor ticks.
   * `ResolveVisualComponent()`: Scans actor components for valid primitives to animate during construction.
3. **Blueprint Interface**:
   * **Properties**: `Worker`, `WorkArea`. `bPulsateScaleDuringBuild`.
   * **Functions**: `MulticastStartRotateVisual()`, `KillConstructionUnit()`.
4. **Component Architecture**: Stationary structure (`CanMove = false`). Inherits from `AUnitBase`.
5. **Network/Replication**: Replicates `Worker` and `WorkArea` references to synchronize build progress.

---
