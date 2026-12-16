# Mass Replication — RTS Unit Template C++ Reference

*C++ Reference · Chapter 23 of 39 Mass Replication*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/mass-replication

This document provides a deep-dive analysis of the custom Mass replication pipeline designed for the RTS Unit Template.

## FUnitRegistryItem

1. **Purpose**: A data structure representing a single entry in the authoritative unit registry, mapping network identifiers to stable game keys.
2. **Implementation (CPP Analysis)**: Inherits from `FFastArraySerializerItem`. It stores a stable `FName OwnerName`, an `int32 UnitIndex` (the preferred unique key), and the associated `FMassNetworkID NetID`.
3. **Blueprint Interface**: Exposes its members via `UPROPERTY()`.
4. **Component Architecture**: Plain data struct intended for use within `FUnitRegistryArray`.
5. **Network/Replication**: Managed by Unreal's Fast Array Serializer for efficient delta replication.

## FUnitRegistryArray

1. **Purpose**: A specialized Fast Array container for `FUnitRegistryItem` that handles delta serialization and provides search utilities.
2. **Implementation (CPP Analysis)**: Inherits from `FFastArraySerializer`. Implements `NetDeltaSerialize` using `FastArrayDeltaSerialize`. Provides utility functions `FindByOwner`, `FindByUnitIndex`, `RemoveByOwner`, and `RemoveByUnitIndex` using `TArray::FindByPredicate` and `TArray::RemoveAll`.
3. **Blueprint Interface**: Exposes the `Items` array.
4. **Component Architecture**: Holds a raw pointer to `AUnitRegistryReplicator` as its owner.
5. **Network/Replication**: Uses `TStructOpsTypeTraits` with `WithNetDeltaSerializer = true`.

## UUnitClientTagSyncProcessor

1. **Purpose**: Responsible for synchronizing Mass Tag-derived state from entities back to their corresponding `AAbilityUnit` actors on clients and the server.
2. **Implementation (CPP Analysis)**: Iterates over all `AAbilityUnit` actors using `TActorIterator`. It retrieves the entity handle from the unit's `UMassActorBindingComponent`. It uses `ComputeState` to check for various tags (e.g., `FMassStateDeadTag`, `FMassStateAttackTag`) and calculates a `UnitData::EState`. It then calls `ApplyStateToActor` to update the unit's state. It also handles deferred signaling for casting states using `UMassSignalSubsystem`.
3. **Blueprint Interface**: `bShowLogs` for debugging state transitions.
4. **Component Architecture**: `UMassProcessor` registered with `EMassProcessingPhase::PrePhysics`. Requires game thread execution.
5. **Network/Replication**: Executes on both client and server to keep actor states in sync with Mass state.

## AUnitClientBubbleInfo

1. **Purpose**: An actor that acts as the replication "bubble" container, hosting the collection of replicated Mass entity payloads for clients.
2. **Implementation (CPP Analysis)**: Inherits from `AMassClientBubbleInfoBase`. In its constructor, it sets the `Agents.OwnerBubble` pointer and configures the net update frequency based on the `net.RTS.Bubble.NetUpdateHz` CVAR. It implements `OnRep_Agents` to handle logic when the agent list is updated on clients.
3. **Blueprint Interface**: Exposes the `Agents` array.
4. **Component Architecture**: Standard Unreal Actor.
5. **Network/Replication**: `bReplicates = true` and `bAlwaysRelevant = true`. Uses `FUnitReplicationArray` for delta replication of unit state.

## URTSWorldCacheSubsystem

1. **Purpose**: Provides centralized caching for frequently accessed replication-related objects (registry, bubble, actor bindings) to avoid expensive lookups.
2. **Implementation (CPP Analysis)**: Maintains `TWeakObjectPtr` caches for the `AUnitRegistryReplicator` and `AUnitClientBubbleInfo`. It also maintains `TMap` caches for `UMassActorBindingComponent` lookups by `OwnerName`, `UnitIndex`, and `NetID`. It includes `RebuildBindingCacheIfNeeded` which throttles actor iteration based on a configurable interval.
3. **Blueprint Interface**: Methods like `GetRegistry`, `GetBubble`, `FindBindingByUnitIndex`, and `FindBindingByMassNetID`.
4. **Component Architecture**: `UWorldSubsystem`.
5. **Network/Replication**: Non-replicated, purely local performance optimization.

## UMassUnitReplicatorBase

1. **Purpose**: The server-side logic that serializes Mass entity fragments and tags into the `FUnitReplicationItem` payloads within the bubble.
2. **Implementation (CPP Analysis)**:
   * `AddEntity`: Pre-populates the replication item with stable data (classes, offsets) when an entity is first registered.
   * `ProcessClientReplication`: Iterates over entities, builds the `TagBits` bitfield, and populates fields from fragments like `FTransformFragment`, `FMassAITargetFragment`, `FMassCombatStatsFragment`, etc. It uses thresholds (controlled by CVARs) to determine if an item is dirty and needs replication.
3. **Blueprint Interface**: Inherits from `UMassReplicatorBase`.
4. **Component Architecture**: Managed as a replicator within the Mass Replication framework.
5. **Network/Replication**: Server-only logic that drives the population of the replicated `Agents` array.

## UServerReplicationKickProcessor

1. **Purpose**: A server-only processor that ensures the replication pipeline is "kicked" (executed) for entities, even if Mass doesn't consider them dirty, and manages the match startup freeze.
2. **Implementation (CPP Analysis)**:
   * Handles the release of the `FMassStateFrozenTag` when `MatchStartTime` is reached.
   * Implements a custom slice-based budget for replication processing using CVARs like `net.RTS.ServerKick.MaxPerTick`.
   * It computes a lightweight signature (`FSig`) for entities (Location, Rotation, Tags, Health, etc.) and compares it against `GLastSigByID`. If the signature changes, it invokes the replicator for that slice.
3. **Blueprint Interface**: Governed by multiple console variables for tuning performance and logging.
4. **Component Architecture**: `UMassProcessor` running in `PrePhysics`. Uses `FWorldDelegates::OnWorldCleanup` to manage its static signature cache.
5. **Network/Replication**: Server-only "driver" for the custom replication pipeline.

## AUnitRegistryReplicator

1. **Purpose**: The authoritative source of truth on the server for mapping Mass entities to Units via NetIDs.
2. **Implementation (CPP Analysis)**:
   * Manages a monotonic `NextNetID` counter.
   * `QuarantineNetID`: Implements a quarantine period for destroyed IDs to prevent rapid reuse.
   * `ServerDiagnosticsTick`: Periodically reconciles the registry with live actors in the world to find unregistered units or prune stale entries.
3. **Blueprint Interface**: `AreAllUnitsRegistered`, `GetRegistrationProgress`, `GetRegistrationCounts`.
4. **Component Architecture**: A replicated Actor.
5. **Network/Replication**: `bReplicates = true` and `bAlwaysRelevant = true`. Replicates the `FUnitRegistryArray` to all clients.

## FUnitReplicationItem

1. **Purpose**: The core data structure for replicated unit state, containing transforms, combat stats, AI state, and packed tags.
2. **Implementation (CPP Analysis)**:
   * Uses `FVector_NetQuantize` for locations.
   * Packs data into a few `uint32` fields: `PackedBits` (quantized yaw + packed enums), `TagBits`, `ReplicationBits`, `MoveData`, `AuxData`; targets/actions share `TargetID`/`TargetLoc` and `ActionID`/`ActionLoc`.
   * `PostReplicatedAdd` / `PostReplicatedChange`: On clients, these callbacks update the `UnitReplicationCache` and handle projectile spawning by comparing the replicated `ProjectileFireCounter` (bits 16-23 of `AuxData`).
3. **Blueprint Interface**: Large set of `UPROPERTY()` fields covering fragments like `FMassCombatStatsFragment`, `FMassAgentCharacteristicsFragment`, `FMassAIStateFragment`, and `FMassMoveTargetFragment`.
4. **Component Architecture**: `FFastArraySerializerItem`.
5. **Network/Replication**: Optimized for bandwidth while providing a full state snapshot for client-side representation.

## FUnitReplicationArray

1. **Purpose**: Fast array container for `FUnitReplicationItem`.
2. **Implementation (CPP Analysis)**: Standard `FFastArraySerializer` implementation. Provides `FindItemByNetID` and `RemoveItemByNetID`.
3. **Blueprint Interface**: Exposes the `Items` array.
4. **Component Architecture**: Container struct referencing `AUnitClientBubbleInfo`.
5. **Network/Replication**: Implements `NetDeltaSerialize`.

## FPendingLinkItem

1. **Purpose**: Tracking structure for entities awaiting linking between an actor and a Mass entity.
2. **Implementation (CPP Analysis)**: Stores `OwnerName` and `NetID`.
3. **Blueprint Interface**: `UPROPERTY()` members.
4. **Component Architecture**: `FFastArraySerializerItem`.
5. **Network/Replication**: Part of `FPendingLinkArray`.

## FPendingLinkArray

1. **Purpose**: Container for pending link items.
2. **Implementation (CPP Analysis)**: `FFastArraySerializer` with a `Contains` utility.
3. **Blueprint Interface**: `Items` array.
4. **Component Architecture**: Container struct.
5. **Network/Replication**: Implements `NetDeltaSerialize`.

## UClientReplicationProcessor

1. **Purpose**: The client-side consumer of replicated data, responsible for linking actors to entities and applying replicated state (transforms, stats, etc.).
2. **Implementation (CPP Analysis)**:
   * **Reconciliation**: Compares local entities with the authoritative registry and bubble. It triggers `RequestClientMassLink` for missing entities and `RequestClientMassUnlink` for stale ones, subject to a per-tick budget.
   * **Transform Application**: Can perform direct snapping (`bUseFullReplication`) or gentle reconciliation.
   * **Reconciliation Logic**: Calculates the position error and applies corrective forces to `FMassForceFragment` using a proportional gain `Kp`. Handles rotation reconciliation using `KpRot`.
   * **State Application**: Syncs replicated tags, AI targets, and various fragment data directly from the bubble payload.
3. **Blueprint Interface**: Parameters for tuning reconciliation like `Kp`, `MaxCorrectionAccel`, `KpRot`, and `FullReplicationDistance`.
4. **Component Architecture**: `UMassProcessor` restricted to the client phase.
5. **Network/Replication**: The primary client-side entry point for the custom replication system.

---
