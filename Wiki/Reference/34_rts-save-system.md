# RTS Save System — RTS Unit Template C++ Reference

*C++ Reference · Chapter 34 of 39 RTS Save System*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/rts-save-system

This document provides a deep-dive analysis of the save system architecture within the RTSUnitTemplate module.

## FCameraSaveData

1. **Purpose**: Persistence of the player's camera position and orientation within a level.
2. **Implementation (CPP Analysis)**: A simple data structure using `FVector` and `FRotator`. It stores the absolute world transform of the camera actor at the time of saving.
3. **Blueprint Interface**:
   * `Location`: `FVector` (Default: ZeroVector)
   * `Rotation`: `FRotator` (Default: ZeroRotator)
4. **Component Architecture**: N/A (USTRUCT).
5. **Network/Replication**: Local persistence only.

## FAbilitySaveData

1. **Purpose**: Tracks the state and availability of specific unit abilities.
2. **Implementation (CPP Analysis)**: Uses `FSoftClassPath` to avoid hard references to ability classes, allowing for deferred loading. Includes an `AbilityKey` for integration with gating systems and booleans for manual overrides.
3. **Blueprint Interface**:
   * `AbilityClass`: `FSoftClassPath` (Class identifier)
   * `AbilityKey`: `FString` (Gating system key)
   * `bOwnerDisabled`: `bool` (Manual disable flag)
   * `bOwnerForceEnabled`: `bool` (Manual enable override)
4. **Component Architecture**: N/A (USTRUCT).
5. **Network/Replication**: N/A.

## FUnitSaveData

1. **Purpose**: Primary container for capturing the complete state of an RTS unit actor for serialization.
2. **Implementation (CPP Analysis)**: Employs `FSoftClassPath` for dynamic unit spawning. Captures gameplay logic state via `UnitData::EState` enums. It nests several sub-structs (`FLevelData`, `FLevelUpData`, `FAttributeSaveData`) and a `TArray<FAbilitySaveData>` to reconstruct complex unit actors.
3. **Blueprint Interface**:
   * `UnitIndex`: `int32` (Identification index)
   * `ActorName`: `FString` (Fallback identifier)
   * `UnitClassPath`: `FSoftClassPath` (Spawnable class)
   * `TeamId`: `uint8`
   * `UnitState`/`UnitStatePlaceholder`: Enums from `UnitData` namespace.
   * `Location`/`Rotation`: `FVector`/`FRotator`.
   * `Abilities`: `TArray<FAbilitySaveData>`.
4. **Component Architecture**: N/A (USTRUCT).
5. **Network/Replication**: N/A.

## FMapSwitchTagsForMap

1. **Purpose**: Manages persistent state of world triggers and event tags on a per-map basis.
2. **Implementation (CPP Analysis)**: Uses a normalized `MapKey` (asset name) to index a `TArray<FName>` representing active environment or logic tags.
3. **Blueprint Interface**:
   * `MapKey`: `FString` (Normalized asset name)
   * `Tags`: `TArray<FName>`
4. **Component Architecture**: N/A (USTRUCT).
5. **Network/Replication**: N/A.

## FWorkAreaSaveData

1. **Purpose**: Captures the state of interactive world actors such as construction sites, resource nodes, and capture points.
2. **Implementation (CPP Analysis)**: Extensive data structure covering the lifecycle of a `WorkArea`. It tracks construction progress via `BuildTime` vs `CurrentBuildTime`, resource depletion via `AvailableResourceAmount`, and dynamic class associations (`WorkResourceClass`, `BuildingClass`, etc.) using `FSoftClassPath`. Includes logic flags for build states (`PlannedBuilding`, `StartedBuilding`).
3. **Blueprint Interface**:
   * `Tag`: `FString` (Actor identification)
   * `WorkAreaClass`: `FSoftClassPath`
   * `TeamId`: `int32`
   * `Type`: `WorkAreaData::WorkAreaType` enum.
   * `ConstructionCost`: `FBuildingCost` struct.
   * `ControlTimer`: `float`.
4. **Component Architecture**: N/A (USTRUCT).
5. **Network/Replication**: N/A.

## URTSSaveGame

1. **Purpose**: The root SaveGame object used by Unreal's `UGameplayStatics` system to serialize the entire game session state.
2. **Implementation (CPP Analysis)**: Inherits from `USaveGame`. It acts as the aggregate root, holding arrays of units, work areas, and map-specific metadata. It records the `SavedMapLongPackageName` to facilitate level-streaming or map loading upon save restoration. Includes a Unix timestamp for save ordering.
3. **Blueprint Interface**:
   * `SavedMapLongPackageName`: `FString`.
   * `SavedUnixTimeSeconds`: `int64`.
   * `CameraData`: `FCameraSaveData`.
   * `Units`: `TArray<FUnitSaveData>`.
   * `WorkAreas`: `TArray<FWorkAreaSaveData>`.
   * `MapEnabledSwitchTags`: `TArray<FMapSwitchTagsForMap>`.
4. **Component Architecture**: UObject lifecycle, instantiated via `UGameplayStatics::CreateSaveGameObject`.
5. **Network/Replication**: Not replicated. Save files are strictly local to the client/server instance performing the save operation.

---
