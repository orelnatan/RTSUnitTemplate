# Mass Traits — RTS Unit Template C++ Reference

*C++ Reference · Chapter 30 of 39 Mass Traits*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-traits

## UUnitAITrait

1. **Purpose**: Aggregates all fragments required for an AI-controlled unit entity, including movement, avoidance, visualization, and custom game logic.
2. **Implementation (CPP Analysis)**: In `BuildTemplate`, it populates the entity template with a broad set of fragments. It includes standard Mass fragments for physics (`FTransformFragment`, `FMassVelocityFragment`), navigation (`FMassMoveTargetFragment`, `FUnitNavigationPathFragment`), and representation (`FMassRepresentationFragment`). It also adds several custom fragments for gameplay systems like patrolling, combat stats, and worker stats. The use of `AddFragment` is idempotent, allowing it to safely add `FUnitReplicatedTransformFragment` even if other traits also attempt to add it.
3. **Blueprint Interface**: `UCLASS`. Inherits from `UMassEntityTraitBase`.
4. **Component Architecture**: Inherits from `UMassEntityTraitBase`. Acts as a composite trait for unit initialization.
5. **Network/Replication**: Explicitly adds `FUnitReplicatedTransformFragment` to ensure the entity can hold replicated transform data on clients.

## FUnitReplicatedTransformFragment

1. **Purpose**: Acts as a client-side buffer for transform data replicated from the server.
2. **Implementation (CPP Analysis)**: A simple `FMassFragment` that holds an `FTransform`. This data is updated by replication processors and used by visualization systems to position entities on clients.
3. **Blueprint Interface**: `USTRUCT()`. Contains `UPROPERTY(Transient) FTransform Transform`.
4. **Component Architecture**: `FMassFragment`.
5. **Network/Replication**: Core part of the custom replication pipeline; stores authoritative transform state on remote clients for interpolation or direct snapping.

## UUnitNavigationPathTrait

1. **Purpose**: Ensures entities have the necessary fragment to store and follow navigation paths calculated by the Mass movement system.
2. **Implementation (CPP Analysis)**: Overrides `BuildTemplate` to add `FUnitNavigationPathFragment` to the context. This allow pathfinding processors to write navigation data to the entity and for movement processors to read from it.
3. **Blueprint Interface**: `UCLASS`. Inherits from `UMassEntityTraitBase`.
4. **Component Architecture**: Standard Mass Trait.
5. **Network/Replication**: Typically navigation logic is server-authoritative; this fragment holds the path result for local simulation.

## UUnitMassTagTrait

1. **Purpose**: Applies a semantic tag to entities to identify them as "Units" within Mass queries.
2. **Implementation (CPP Analysis)**: Adds `FUnitMassTag` to the entity template in `BuildTemplate`. This tag consumes no memory per entity and is used for efficient filtering in `FMassEntityQuery` to restrict processor execution to unit entities.
3. **Blueprint Interface**: `UCLASS`. Inherits from `UMassEntityTraitBase`.
4. **Component Architecture**: Tag-only trait.
5. **Network/Replication**: Tags are template-level identifiers and are generally not replicated as per-entity data.

## UUnitReplicationTrait

1. **Purpose**: Configures entities for participation in the Mass Replication framework, including LOD-based relevancy and network ID management.
2. **Implementation (CPP Analysis)**: `BuildTemplate` handles the setup of network-specific fragments. It checks if the world is in `NM_Standalone` and returns early if so. It adds mandatory replication fragments: `FReplicationTemplateIDFragment` (set to the template's ID), `FMassNetworkIDFragment`, and `FMassReplicatedAgentFragment`. It also adds spatial awareness fragments like `FMassReplicationViewerInfoFragment` and `FMassReplicationGridCellLocationFragment`, and ensures the entity is tagged with `FMassInReplicationGridTag` for the Mass replication grid.
3. **Blueprint Interface**: `UCLASS(MinimalAPI)`. Inherits from `UMassEntityTraitBase`.
4. **Component Architecture**: Specialized trait for networking integration.
5. **Network/Replication**: Primary driver for Mass-to-Client synchronization; prepares entities for the `MassReplicationProcessor`.

## UMassActorLinkTrait

1. **Purpose**: Provides a mechanism to link Mass entities to their corresponding Actor representations for mixed simulation/actor setups.
2. **Implementation (CPP Analysis)**: Overrides `BuildTemplate` to prepare the entity for linking with an Actor. Though the provided implementation is minimal, it defines the hook for associating `AActor` references with entities.
3. **Blueprint Interface**: `UCLASS`. Inherits from `UMassEntityTraitBase`.
4. **Component Architecture**: Base trait for entity-actor synchronization.
5. **Network/Replication**: Essential for entities that require the presence of an Actor on clients for complex visual components or legacy systems.

---
