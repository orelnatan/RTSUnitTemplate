# Subsystems — RTS Unit Template C++ Reference

*C++ Reference · Chapter 35 of 39 Subsystems*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/subsystems

## UResourceVisualManager

1. **Purpose**: Manages the visual lifecycle and performance optimization of resources carried by units using Instanced Static Mesh (ISM) pooling. It decouples the visual representation of carried items from the Mass entities to maintain high performance during large-scale resource transport.
2. **Implementation (CPP Analysis)**:

   * **Initialization**: `Initialize()` uses a `TObjectIterator` to find a `UResourceVisualConfig` data asset within the world context, establishing global fallbacks for resource meshes and materials.
   * **Resource Assignment**: `AssignResource()` implements a hierarchical lookup for visuals:
     1. **Worker Overrides**: Checks the `AWorkingUnitBase` for unit-specific visual overrides.
     2. **Resource Class Defaults**: Inspects the provided `AWorkResource` subclass (via CDO) for mesh/material mappings and socket offsets.
     3. **Global Config**: Falls back to the `VisualConfig` assigned during initialization.
     4. **Class Defaults**: Final fallback to the `AWorkResource` base class CDO.
   * **Instance Management**: Uses `GetOrCreateISM()` to manage a pool of `UInstancedStaticMeshComponent`. New instances are added with a zero-scale transform via `AddInstance()` to prevent visual artifacts before the first processor update.
   * **Hiding Logic**: `RemoveResource()` does not remove instances from the ISM component to avoid shifting indices for other entities. Instead, it updates the instance transform to a zero-scale transform at the origin, effectively "hiding" the instance for reuse.
   * **Pooling Logic**: `GetOrCreateISM()` utilizes `FMeshMaterialKey` (Mesh, Material, and Shadow settings) to unique-key ISM components. It spawns a transient `ResourceISMManagerActor` to host these components if one does not exist.
3. **Blueprint Interface**:

   * **UFUNCTIONS**:
     + `AssignResource`: Assigns a visual mesh to a Mass entity based on `EResourceType`.
     + `RemoveResource`: Hides the carried resource visual for an entity.
   * **UPROPERTIES**:
     + `VisualConfig`: Pointer to the `UResourceVisualConfig` data asset.
     + `ISMPool`: A map of `FMeshMaterialKey` to `UInstancedStaticMeshComponent` for component reuse.
4. **Component Architecture**:

   * Inherits from `UWorldSubsystem`.
   * Dynamically creates and manages `UInstancedStaticMeshComponent` attached to a transient manager actor.
   * Interfaces with Mass fragments: `FMassCarriedResourceFragment` and `FMassActorFragment`.
5. **Network/Replication**:

   * Local visual management only. Relies on Mass entity state replication (e.g., resource type fragments) to trigger visual changes on clients.

---

## UUnitVisualManager

1. **Purpose**: Handles the instantiation and management of unit visuals for Mass entities. It maps Mass entities to pooled ISM instances and provides a lookup mechanism to retrieve `AMassUnitBase` actors from specific ISM instances for interaction/selection.
2. **Implementation (CPP Analysis)**:

   * **Visual Assignment**: `AssignUnitVisual()` matches a template ISM from a unit actor to a pooled ISM via `GetOrCreateISM()`. It implements reuse logic by checking the `FMassUnitVisualFragment` for existing instances that match the template or a stale pooled mesh.
   * **Collision/Rendering Sync**: The pooled ISM inherits collision enabled status, response channels, object type (forced to `ECC_WorldDynamic` if static), decal reception, custom depth, and custom data float counts from the template ISM.
   * **Socket Mapping**: Scans children of the `TemplateISM` for a component tagged `ProjectileSpawn`. If found, it caches the `MuzzleOffset` relative transform in the `FMassUnitVisualInstance`.
   * **Bidirectional Mapping**: Maintains an `ISMToUnitMap` (`TMap<TWeakObjectPtr<UInstancedStaticMeshComponent>, TArray<TWeakObjectPtr<AMassUnitBase>>>`). This allows the system to resolve which `AMassUnitBase` is represented by a specific ISM instance index.
   * **Visibility Control**: `SetUnitVisualVisible()` updates the `FMassVisualEffectFragment` and hides the associated ISM instances by zeroing their transforms.
3. **Blueprint Interface**:

   * **Public Methods (Non-UFUNCTION)**:
     + `AssignUnitVisual`: Pairs a Mass entity with a template's visual representation.
     + `RemoveUnitVisual`: Hides all visual instances associated with an entity and clears mappings.
     + `SetUnitVisualVisible`: Toggles the visibility of unit instances.
     + `GetUnitFromInstance`: Returns the `AMassUnitBase` pointer associated with an ISM and instance index.
   * **UPROPERTIES**:
     + `ISMPool`: Maps `FMeshMaterialKey` to pooled `UInstancedStaticMeshComponent` instances.
4. **Component Architecture**:

   * Inherits from `UWorldSubsystem`.
   * Uses `FMeshMaterialKey` for deterministic component pooling.
   * Configures ISM components with `Movable` mobility and disables navigation affectors.
5. **Network/Replication**:

   * Local-side visual representation. It is intended to run on all clients to render entities based on replicated Mass fragments.

---
