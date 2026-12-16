# Core — RTS Unit Template C++ Reference

*C++ Reference · Chapter 14 of 39 Core*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/core

## UTalentSaveGame

1. **Purpose**: Manages the persistence of character progression, attributes, and ability configurations within the SaveGame system.
2. **Implementation (CPP Analysis)**:
   * Inherits from `USaveGame`.
   * `PopulateAttributeSaveData(UAttributeSetBase* AttributeSet)`: Implements a manual mapping of GAS (Gameplay Ability System) attributes to the `FAttributeSaveData` struct. It utilizes the standard GAS getter pattern (e.g., `GetHealth()`) to extract values from the provided `AttributeSet` and store them in POD (Plain Old Data) format for serialization.
3. **Blueprint Interface**:
   * `PopulateAttributeSaveData`: Exposed as `BlueprintCallable` for use in save-flow logic.
   * `LevelData`, `LevelUpData`, `AttributeSaveData`: `VisibleAnywhere` properties allowing observation of current saved state.
   * `OffensiveAbilityID`, `DefensiveAbilityID`, `AttackAbilityID`, `ThrowAbilityID`: Enum-based ability slots for character loadouts.
4. **Component Architecture**: standard Unreal Engine `USaveGame` object.
5. **Network/Replication**: Persistence is typically handled server-side or locally; the class itself is not replicated over the network but its data is often used to initialize replicated attributes on spawn.

## UResourceVisualConfig

1. **Purpose**: A Data Asset providing a centralized mapping of resource types to visual representations.
2. **Implementation (CPP Analysis)**:
   * Inherits from `UDataAsset`.
   * Uses a `TMap<EResourceType, UStaticMesh*>` for efficient mesh lookups based on resource enums.
3. **Blueprint Interface**:
   * `DefaultResourceMeshes`: `EditAnywhere` and `BlueprintReadWrite`, enabling designers to define resource visuals globally.
4. **Component Architecture**: Standalone Data Asset referenced by resource actors or worker units.
5. **Network/Replication**: Static configuration asset; loaded locally on all clients.

## FCollisionUtils

1. **Purpose**: Static utility class providing advanced collision calculations for RTS units, specifically for finding surface impact points on varying component shapes.
2. **Implementation (CPP Analysis)**:
   * `FindTaggedBoxComponent`: Iterates through an actor's components to locate a `UBoxComponent` tagged with `AUnitBase::BoxCollisionTag`.
   * `ComputeImpactSurfaceXY`:
     + Calculates the precise 2D impact point on a target's collision boundary.
     + For `UBoxComponent`: Uses `InverseTransformPosition` to move the attacker's location into local space, clamps to box extents, pushes internal points to the nearest edge, and transforms back to world space.
     + For Capsule/Fallback: Calculates a radial offset based on `GetScaledCapsuleRadius` (including `AdditionalCapsuleRadius` for Mass entities) or actor bounds.
     + Handles Z-axis positioning based on the `IsFlying` status of both attacker and target.
3. **Blueprint Interface**: Native C++ utility; functions are static and not explicitly exposed as UFUNCTIONS in this header.
4. **Component Architecture**: Stateless utility class.
5. **Network/Replication**: N/A (Utility logic).

## FAttributeSaveData

1. **Purpose**: A serializable structure for storing current GAS attribute values.
2. **Implementation (CPP Analysis)**: `USTRUCT` containing float representations of all unit attributes (Health, Shield, Damage, Range, Haste, Resistance, etc.).
3. **Blueprint Interface**: All properties are `VisibleAnywhere`.
4. **Component Architecture**: Nested within `UTalentSaveGame`.
5. **Network/Replication**: Serialized to disk via the SaveGame system.

## FGridData

1. **Purpose**: Defines the geometric and dimensional properties of a pathfinding grid.
2. **Implementation (CPP Analysis)**: `USTRUCT` inheriting from `FTableRowBase` for DataTable integration.
3. **Blueprint Interface**: `RowCount`, `ColCount`, `Delta` (step size), and `Offset`.
4. **Component Architecture**: Used as a row in pathfinding configuration tables.
5. **Network/Replication**: N/A.

## FPathMatrixRow

1. **Purpose**: Represents a directed edge or connection between two nodes in a Dijkstra pathfinding graph.
2. **Implementation (CPP Analysis)**: Stores node IDs, 3D coordinates (`FVector3d`), pre-calculated `Distance`, and a `Processed` flag for algorithm state tracking.
3. **Blueprint Interface**: Standard data properties; used primarily in native pathfinding.
4. **Component Architecture**: Element of `FPathMatrix`.
5. **Network/Replication**: N/A.

## FDijkstraRow

1. **Purpose**: Stores the results and traversal state for a specific node during Dijkstra execution.
2. **Implementation (CPP Analysis)**: Maps an `Id_End` to its `Id_Previous` node and cumulative `Costs` (uint64).
3. **Blueprint Interface**: Data storage for path reconstruction.
4. **Component Architecture**: Element of `FDijkstraMatrix`.
5. **Network/Replication**: N/A.

## FDijkstraMatrix

1. **Purpose**: A collection of Dijkstra results for a specific source node.
2. **Implementation (CPP Analysis)**: Contains an `Id` (source node), a `CenterPoint`, and a `TArray<FDijkstraRow>` representing the shortest paths to all other reachable nodes.
3. **Blueprint Interface**: Native data structure.
4. **Component Architecture**: Data container.
5. **Network/Replication**: N/A.

## FBuildingCost

1. **Purpose**: Defines the resource requirements for construction or recruitment.
2. **Implementation (CPP Analysis)**:
   * `ToFormattedString()`: A helper method that generates a multiline string describing non-zero costs (Primary through Legendary).
3. **Blueprint Interface**: `EditAnywhere` integer properties for all resource tiers.
4. **Component Architecture**: Used in `FUnitSpawnParameter` and `FAbilityCostData`.
5. **Network/Replication**: N/A.

## FAbilityCostData

1. **Purpose**: Maps a specific Gameplay Ability to its resource cost.
2. **Implementation (CPP Analysis)**: `USTRUCT` pairing a `TSubclassOf<UGameplayAbilityBase>` with a `FBuildingCost`.
3. **Blueprint Interface**: `AbilityClass` and `CurrentCost` properties.
4. **Component Architecture**: Used for UI and validation in ability systems.
5. **Network/Replication**: N/A.

## FSpeechData\_Texts

1. **Purpose**: Configures dialogue and speech parameters for units.
2. **Implementation (CPP Analysis)**: Inherits from `FTableRowBase`. Includes text, associated sound assets, blend points for facial animation, and display timing.
3. **Blueprint Interface**: `Text` (MultiLine), `SpeechSound`, `BlendPoint_1/2`, and `Time`.
4. **Component Architecture**: DataTable row.
5. **Network/Replication**: N/A.

## FSpeechData\_Buttons

1. **Purpose**: Defines interactive dialogue choices.
2. **Implementation (CPP Analysis)**: Inherits from `FTableRowBase`. Maps a choice to a specific text ID and defines the `New_Text_Id` for dialogue branching.
3. **Blueprint Interface**: `Text_Id`, `New_Text_Id`, `Text`, and `ButtonSound`.
4. **Component Architecture**: DataTable row.
5. **Network/Replication**: N/A.

## FLevelData

1. **Purpose**: Tracks a unit's current level, experience, and available skill points.
2. **Implementation (CPP Analysis)**: Stores current `Experience`, `CharacterLevel`, and tracking for both available and used Talent/Ability points.
3. **Blueprint Interface**: `BlueprintReadOnly` properties for UI integration.
4. **Component Architecture**: Member of `UTalentSaveGame`.
5. **Network/Replication**: N/A.

## FLevelUpData

1. **Purpose**: Configuration asset for tuning the character progression curve.
2. **Implementation (CPP Analysis)**: Defines static rules like `ExperiencePerLevel`, `MaxCharacterLevel`, and reward frequency (e.g., `AbilityPointsEveryXLevel`).
3. **Blueprint Interface**: `EditAnywhere` tuning parameters.
4. **Component Architecture**: Used by progression logic to calculate level-ups.
5. **Network/Replication**: N/A.

## FUnitSpawnParameter

1. **Purpose**: Comprehensive configuration for unit instantiation.
2. **Implementation (CPP Analysis)**: Inherits from `FTableRowBase`. Defines class, count, spatial ranges, initial `UnitData::EState`, visual overrides (Mesh/Material), and squad grouping logic.
3. **Blueprint Interface**: Extensive property list including `UnitBaseClass`, `SpawnAsSquad`, and `CanBeSelected`.
4. **Component Architecture**: Used as the primary definition for spawning systems and recruitment queues.
5. **Network/Replication**: N/A.

## FUnitSpawnData

1. **Purpose**: A runtime container for a spawned unit and its source parameters.
2. **Implementation (CPP Analysis)**: Pairs a live `AUnitBase*` reference with its original `FUnitSpawnParameter`.
3. **Blueprint Interface**: `UnitBase` and `SpawnParameter`.
4. **Component Architecture**: Used for tracking active units.
5. **Network/Replication**: N/A.

## FResourceArray

1. **Purpose**: Manages multiple resource pools and worker allocation for a specific resource type.
2. **Implementation (CPP Analysis)**:
   * Custom constructor initializes parallel arrays (`Resources`, `CurrentWorkers`, `MaxWorkers`, `MaxResources`) to a specific size.
3. **Blueprint Interface**: `VisibleAnywhere` arrays for monitoring resource nodes.
4. **Component Architecture**: Used in resource extraction logic.
5. **Network/Replication**: N/A.

## FWorkResourceVisuals

1. **Purpose**: Configuration for resource-related visual components.
2. **Implementation (CPP Analysis)**: Defines `UStaticMesh`, `UMaterialInterface`, `Scale`, and `SocketOffset` for resource nodes or worker attachments.
3. **Blueprint Interface**: `EditAnywhere` visual properties.
4. **Component Architecture**: Data structure used by worker units to dynamically update their appearance based on gathered resources.
5. **Network/Replication**: N/A.

---
