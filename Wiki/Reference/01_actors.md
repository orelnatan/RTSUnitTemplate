# Actors — RTS Unit Template C++ Reference

*C++ Reference · Chapter 1 of 39 Actors*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/actors

## AWaypoint

1. **Purpose**: Core responsibility is acting as a world marker for unit movement, patrol paths, and character-following logic.
2. **Implementation (CPP Analysis)**: Logic in `Tick` manages a `FollowTimerHandle` which, via `UpdatePositionToFollowCharacter`, snaps the waypoint to a `FollowCharacter`'s location. `OnPlayerEnter` performs unit state validation, transitioning valid units into `PatrolRandom` or setting their next `Waypoint` and initiating Dijkstra pathfinding by setting `DijkstraSetPath = true`.
3. **Blueprint Interface**: Includes `NextWaypoint` (AWaypoint\*), `FollowCharacter` (AUnitBase\*), and `PatrolCloseToWaypoint` (bool). Features UFUNCTIONs for `UpdatePositionToFollowCharacter` and `OnPlayerEnter`.
4. **Component Architecture**: Setup in constructor with `USceneComponent` as root, `UStaticMeshComponent` (Mesh), `UBoxComponent` (Trigger Box), and `UNiagaraComponent` (Niagara\_A).
5. **Network/Replication**: Replicates `Mesh`, `Niagara_A`, `TeamId`, `NextWaypoint`, and `FollowCharacter`. Overrides `IsNetRelevantFor` to restrict visibility to the unit's own team or neutral markers.

## AMissile

1. **Purpose**: A lightweight projectile actor designed for simple linear movement and direct attribute damage application.
2. **Implementation (CPP Analysis)**: Manual movement logic in `Tick` via `SetActorLocation` using `Velocity * DeltaTime`. `OnOverlapBegin` implements team filtering and checks for `UnitData::Dead` status; it applies damage by directly modifying unit attributes (`SetHealth_Implementation` / `SetShield_Implementation`) and signals the Mass system via `UMassSignalSubsystem`.
3. **Blueprint Interface**: Exposes `Mesh` (UStaticMeshComponent), `Velocity` (FVector), `Damage` (float), and `MaxLifeTime` (float).
4. **Component Architecture**: Rooted with a `UStaticMeshComponent` (Mesh) using the `Trigger` collision profile and overlap events enabled.
5. **Network/Replication**: Basic actor replication enabled via `bReplicates`.

## AStoryTriggerActor

1. **Purpose**: Manages localized story events triggered by team-specific volume overlaps.
2. **Implementation (CPP Analysis)**: `BeginPlay` fetches story data from a `UDataTable` (`FStoryWidgetTable`). `OnOverlapBegin` performs dual-gating: a team check for the triggering unit and a local player team check. If passed, it enqueues a `FStoryQueueItem` into the `UStoryTriggerQueueSubsystem` for sequential UI display.
3. **Blueprint Interface**: `StoryDataTable` (UDataTable), `StoryRowId` (FName), and delegates `OnStoryTriggered`, `OnStoryFinished`.
4. **Component Architecture**: `UBoxComponent` (TriggerBox) serves as the root and primary overlap volume.
5. **Network/Replication**: `bReplicates = true`. Team filtering in `OnOverlapBegin` ensures the UI logic executes only for relevant clients.

## AFogActor

1. **Purpose**: Provides a client-side visualization of Fog of War using dynamic texture masking and post-process materials.
2. **Implementation (CPP Analysis)**: Creates a transient `UTexture2D` in `InitFogMaskTexture`. `UpdateFogMaskWithCircles_Local` (and multicast) implements a custom CPU-based drawing loop that converts world coordinates to pixel indices, drawing intensity circles into a `TArray<FColor>` buffer which is then uploaded via `UpdateTextureRegions`.
3. **Blueprint Interface**: `FogSize`, `FogTexSize`, `CircleRadius` (int32), and `FogUpdateRate` (float).
4. **Component Architecture**: `UPostProcessComponent` configured as `bUnbound = true` to apply the mask globally via a dynamic material instance.
5. **Network/Replication**: Replicates `TeamId`, `FogMinBounds`, and `FogMaxBounds`. Circular reveal data is propagated via `Unreliable` multicasts.

## AAbilityIndicator

1. **Purpose**: Local-only visual placement guide for ability targeting and building construction.
2. **Implementation (CPP Analysis)**: Caches `OriginalMaterial` on start. Handles visual validation by swapping materials when `IsOverlappedWithNoBuildZone` is true. Supports `ResourcePlacementDistance` checks to prevent placement near resource nodes.
3. **Blueprint Interface**: `IndicatorMesh` (UStaticMeshComponent), `DetectOverlapWithWorkArea` (bool), and `ResourcePlacementDistance` (float).
4. **Component Architecture**: `USceneComponent` root with an attached `UStaticMeshComponent` (IndicatorMesh) with collisions disabled.
5. **Network/Replication**: `bReplicates = false`. Entirely client-side logic for the local player.

## AHealingActor

1. **Purpose**: Provides persistent, periodic area-of-effect healing to friendly units.
2. **Implementation (CPP Analysis)**: `Init` applies an immediate `MainHeal`. `Tick` manages a `ControlTimer` to apply `IntervalHeal` every `HealIntervalTime` seconds to all units in the `Actors` array, up to `MaxIntervals`.
3. **Blueprint Interface**: `HealIntervalTime`, `MaxIntervals`, `IntervalHeal`, and `MainHeal`.
4. **Component Architecture**: `UStaticMeshComponent` (Mesh) as root and a `UCapsuleComponent` (TriggerCapsule) for unit registration.
5. **Network/Replication**: Replicates `Mesh` and `Material`. Health modifications are authority-checked.

## AWorkArea

1. **Purpose**: Foundation for resource nodes and construction sites, managing building progression and worker limits.
2. **Implementation (CPP Analysis)**: `HandleBuildArea` calculates build progress, updates `CurrentBuildTime`, and handles building/construction unit lifecycle. `OnOverflowTimer` is a looping check that uses `SwitchEntityTagByState` to return extra workers to base if they exceed `MaxWorkerCount`.
3. **Blueprint Interface**: `Type` (WorkAreaType), `ConstructionUnitClass`, `BuildTime`, `ConstructionCost` (FBuildingCost), and `MaxWorkerCount` (int32).
4. **Component Architecture**: Rooted with `USceneComponent` (SceneRoot) and an attached `UStaticMeshComponent` (Mesh) with customized collision responses for resource interaction.
5. **Network/Replication**: Replicates `Mesh`, `TeamId`, `Workers`, `BuildTime`, `CurrentBuildTime`, and `AvailableResourceAmount`.

## AWorkResource

1. **Purpose**: Represents a resource asset attached to a unit's socket during gathering/return.
2. **Implementation (CPP Analysis)**: `SetResourceActive` toggles mesh/material and visibility. `OnRep_IsAttached` and `OnRep_ResourceType` ensure that clients correctly render the specific resource type once assigned on the server.
3. **Blueprint Interface**: `ResourceMeshes`/`ResourceMaterials` (TMaps), `Amount`, and `SocketOffset`.
4. **Component Architecture**: `UStaticMeshComponent` (Mesh) as root.
5. **Network/Replication**: Replicates `Mesh`, `IsAttached`, `ResourceType`, `Amount`, and `SocketOffset`.

## AProjectile

1. **Purpose**: Complex projectile handling linear, arced, and spiral homing flight paths with Mass integration.
2. **Implementation (CPP Analysis)**: `FlyInArc` uses sinusoidal interpolation based on `ArcTravelTime` / `TotalTravelTime`. `FlyToUnitTarget` implements a spiral vector offset (`HomingOffset`) that varies over time. `Multicast_UpdateISMTransform` performs high-frequency synchronization of `UInstancedStaticMeshComponent` instances and Niagara transforms.
3. **Blueprint Interface**: `ArcHeight`, `HomingMissleCount`, `Damage`, `MovementSpeed`, and `ImpactVFX`.
4. **Component Architecture**: `USceneComponent` root, `UInstancedStaticMeshComponent` (ISMComponent) for optimized rendering, and dual `UNiagaraComponent`s for flight trails.
5. **Network/Replication**: Extensive replication of flight parameters, targets, and visual states.

## AAutoCamWaypoint

1. **Purpose**: Trigger actor for automated camera movements or state changes in UIs/Controllers.
2. **Implementation (CPP Analysis)**: Uses `UBoxComponent` overlap events to identify the local camera actor and trigger behavior defined in Blueprints.
3. **Blueprint Interface**: `Tag`, `NextWaypoint`, `OrbitTime`.
4. **Component Architecture**: `USceneComponent` (Root) and `UBoxComponent` (BoxComponent).
5. **Network/Replication**: Replicates via reliable server function `OnPlayerEnter`.

## AEffectArea

1. **Purpose**: Zones that apply persistent `UGameplayEffect`s or modify unit visibility, supporting Mass Processor integration.
2. **Implementation (CPP Analysis)**: `ComputeLocalVisibility` determines rendering based on local player team and FoW state. `OnOverlapBegin` applies `AreaEffectOne/Two/Three` to units via the Ability System Component. Integrates with Mass via `UMassActorBindingComponent`.
3. **Blueprint Interface**: `AreaEffectOne/Two/Three` (UGameplayEffect classes), `StartRadius`, `EndRadius`, `bIsInvisible`.
4. **Component Architecture**: `USceneComponent`, `UInstancedStaticMeshComponent` (ISMTemplate), `UNiagaraComponent`, and `UMassActorBindingComponent`.
5. **Network/Replication**: Replicates effect definitions and visual trigger flags.

## ANoPathFindingArea

1. **Purpose**: Defines regions where pathfinding is obstructed or incurs high cost.
2. **Implementation (CPP Analysis)**: Primarily acts as a spatial data container for navigation queries.
3. **Blueprint Interface**: `Radius` (float).
4. **Component Architecture**: Basic actor with no default components.
5. **Network/Replication**: Standard actor replication.

## APickup

1. **Purpose**: Collectible actors that grant immediate rewards, effects, or abilities to units.
2. **Implementation (CPP Analysis)**: `Tick` handles homing toward a unit once `FollowTarget` is active using `UKismetMathLibrary::GetDirectionUnitVector`. `ImpactEvent` triggers effect application via a switch on `PickUpData::SelectableType`.
3. **Blueprint Interface**: `Type` (PickUpData), `Amount`, `PickupEffect`, and `PickupAbility`.
4. **Component Architecture**: Root `UCapsuleComponent` (TriggerCapsule).
5. **Network/Replication**: Replicates `PickupEffect`, `TeamId`, `FollowTarget`, and `Target`.

## ASaveGameActor

1. **Purpose**: World-space trigger for initiating the game saving/loading UI.
2. **Implementation (CPP Analysis)**: `OnOverlapBegin` checks `SelectableTeamId` of the local controller and creates a `USaveGameWidget`. It uses `bIsCameraMovementHaltedByUI` to pause the camera. `OnOverlapEnd` sets a 5-second timer to cleanup the widget.
3. **Blueprint Interface**: `SaveGameWidgetClass`, `SaveSlotName`.
4. **Component Architecture**: `UCapsuleComponent` (OverlapCapsule) as root.
5. **Network/Replication**: `bReplicates = true`. UI interaction is client-side.

## ADijkstraCenter

1. **Purpose**: Spatial reference actor for Dijkstra pathfinding algorithms.
2. **Implementation (CPP Analysis)**: Minimalist marker used to define search origins in Dijkstra calculations.
3. **Blueprint Interface**: `Mesh` and `Material`.
4. **Component Architecture**: `UStaticMeshComponent` (Mesh).
5. **Network/Replication**: Standard actor.

## UAreaDecalComponent

1. **Purpose**: Decal that supports time-based radius scaling and efficient Runtime Virtual Texture (RVT) writing.
2. **Implementation (CPP Analysis)**: `AdvanceMassScaling` implements linear interpolation for the decal's radius. `UpdateDecalVisuals` manages a dynamic material for standard decals or configures a `RVTWriterComponent` (transient UStaticMeshComponent) to inject color and radius data into an RVT.
3. **Blueprint Interface**: `Server_ActivateDecal`, `Server_ScaleDecalToRadius`, and RVT settings (`TargetVirtualTexture`, `RVTWriterMaterial`).
4. **Component Architecture**: Subclass of `UDecalComponent`.
5. **Network/Replication**: Replicates `CurrentMaterial`, `CurrentDecalColor`, `CurrentDecalRadius`, and `bDecalIsVisible`.

## AMapSwitchActor

1. **Purpose**: Level transition actor with orbital movement logic and minimap presence.
2. **Implementation (CPP Analysis)**: `Tick` updates location using orbital math (`RotationRadius * Cos/Sin(CurrentAngle)`) around a `CenterPoint`. `OnOverlapBegin` enqueues the switch UI via `UMapSwitchWidget`.
3. **Blueprint Interface**: `TargetMap` (SoftObjectPtr), `SwitchTag`, `RotationSpeed`, `MarkerDisplayText`.
4. **Component Architecture**: `UCapsuleComponent` (OverlapCapsule) root and a `UWidgetComponent` (MarkerWidgetComponent).
5. **Network/Replication**: Replicates orbital state and `bIsEnabled`.

## ARSVirtualTextureActor

1. **Purpose**: World manager for Runtime Virtual Textures, used for persistent AoE visuals.
2. **Implementation (CPP Analysis)**: Setup is entirely edit-time and there is deliberately no `BeginPlay` override: on the `VirtualTextureComponent` set Virtual Texture, Bounds Align Actor and Expand Bounds, then press "Set Bounds". Changing the RVT or the transform at runtime would drop every resident page.
3. **Blueprint Interface**: `VirtualTextureComponent` and `GetVirtualTexture()` (reads the RVT asset from the component).
4. **Component Architecture**: `URuntimeVirtualTextureComponent` (VirtualTextureComponent) root.
5. **Network/Replication**: Standard actor.

## AMinimapActor

1. **Purpose**: Generates topography data via LineTraces and renders real-time unit position overlays.
2. **Implementation (CPP Analysis)**: `CaptureMapTopography` iterates through a grid of LineTraces, sampling material parameters or `SurfaceType` to generate a static topography `UTexture2D`. `Multicast_UpdateMinimap` performs a high-speed CPU drawing pass for units and fog, then uploads to GPU.
3. **Blueprint Interface**: `MinimapBrightness`, `TagConfigs` (TArray), `FogOpacity`.
4. **Component Architecture**: `UBoxComponent` (MapBoundsComponent) defining the capture volume.
5. **Network/Replication**: Replicates `TeamId` and bounds. Position data for units is updated via multicast.

## AMissileRain

1. **Purpose**: Spawns a designated number of `AMissile` actors over an area for area-denial effects.
2. **Implementation (CPP Analysis)**: `Tick` manages a timed spawner loop using `RainTime`. It calculates random locations within `MissileRange` and uses `BeginDeferredActorSpawnFromClass` to instantiate missiles.
3. **Blueprint Interface**: `MissileCount`, `MissileRange`, `MissileBaseClass`.
4. **Component Architecture**: `UStaticMeshComponent` (Mesh) root.
5. **Network/Replication**: Server-side spawning logic.

## USelectionDecalComponent

1. **Purpose**: Component for rendering unit selection circles.
2. **Implementation (CPP Analysis)**: Directly configures its orientation and size in the constructor. `ShowSelection` creates/updates a `UMaterialInstanceDynamic` to set the `SelectionColor` parameter.
3. **Blueprint Interface**: `SelectionColor`, `ShowSelection`, `HideSelection`.
4. **Component Architecture**: Subclass of `UDecalComponent`.
5. **Network/Replication**: Local visual component.

## AUnitSpawnPlatform

1. **Purpose**: Production building that manages unit positioning, slot-based spawning, and energy accumulation.
2. **Implementation (CPP Analysis)**: `UpdateUnitPositions` ensures produced units stay aligned on the mesh using `FQuat::RotateVector`. `ReSpawnUnits` checks `SpawnedUnits` and replenishes empty slots using `SpawnUnit` (deferred spawning) if energy is available.
3. **Blueprint Interface**: `DefaultUnitBaseClass`, `Energy`, `MaxEnergy`, `UnitSpacing`.
4. **Component Architecture**: `UStaticMeshComponent` (PlatformMesh), `USceneComponent` (SpawnPoint), and `UWidgetComponent` (EnergyWidgetComp).
5. **Network/Replication**: Replicates `Energy`, `MaxEnergy`, and `TeamId`.

## ASelectionCircleActor (removed)

Removed in May 2026. Selection indicators are now drawn by `AHUDBase` (rotating ovals around selected units), configurable via `SelectionColor`, `SelectionThickness` and `SelectionSizeMultiplier`.

## AEnergyWall

1. **Purpose**: Connects buildings with a traverse-blocking energy shield and dynamic navigation obstacle.
2. **Implementation (CPP Analysis)**: `UpdateWallTransformAndDimensions` positions rod and shield ISMs between two `ABuildingBase` actors. `RegisterObstacle` calculates `NavObstacleBox` extents and uses `UNavigationSystemV1::AddDirtyArea` to mark NavMesh regions for re-baking.
3. **Blueprint Interface**: `DespawnDelay`, `FriendlyEffectClass`, `InitializationDuration`.
4. **Component Architecture**: `USceneComponent` (WallRoot), `UInstancedStaticMeshComponent` (Top/Bottom Rods, Shield), `UBoxComponent` (NavObstacleBox), `UNavModifierComponent`.
5. **Network/Replication**: Replicates connected building references and `bIsDeactivated` state.

## AWinLoseConfigActor

1. **Purpose**: Centralized actor for defining, tracking, and progressing through mission-specific objectives.
2. **Implementation (CPP Analysis)**: `AdvanceToNextWinCondition` manages the objective lifecycle. `OnRep_TagProgress` synchronizes the count of alive units/buildings matching specific gameplay tags with the UI.
3. **Blueprint Interface**: `WinConditions` (TArray), `LoseCondition` (EWinLoseCondition), and victory/defeat delegates.
4. **Component Architecture**: Logic-only actor with no visual components.
5. **Network/Replication**: Replicates current objective index, condition data, and progress metrics.

## AIndicatorActor

1. **Purpose**: Floating world-space indicator for displaying numbers (damage/healing).
2. **Implementation (CPP Analysis)**: `Tick` applies random drift and vertical movement over its `MaxLifeTime`. `Multicast_UpdateWidget` retrieves the `UDamageIndicator` widget from the component to set its numeric and color state.
3. **Blueprint Interface**: `DamageIndicatorComp`, `LastDamage`, `ZDrift`.
4. **Component Architecture**: `UWidgetComponent` (DamageIndicatorComp) as root.
5. **Network/Replication**: `Multicast_UpdateWidget` synchronizes the numeric value and colors across clients.

---
