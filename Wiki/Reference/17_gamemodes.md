# GameModes — RTS Unit Template C++ Reference

*C++ Reference · Chapter 17 of 39 GameModes*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/gamemodes

This document provides a technical analysis of the GameMode hierarchy in the RTSUnitTemplate, detailing the orchestration of session lifecycle, resource management, and research systems.

## ARTSGameModeBase

1. **Purpose**: Acts as the primary orchestrator for the RTS session, managing global unit registries, team initialization via PlayerStarts, win/lose condition evaluation, and data-driven unit spawning.
2. **Implementation (CPP Analysis)**:
   * **Session Lifecycle**: `BeginPlay` initializes tag tracking maps (`TagsDestroyedCountMap`, etc.) and triggers `FillUnitArrays`. It schedules `SetTeamIdsAndWaypoints` via a timer to allow late-joining controllers to settle.
   * **Team Assignment**: `SetTeamIdsAndWaypoints_Implementation` maps `ACameraControllerBase` instances to `APlayerStartBase` actors. It checks the `UPlayerTeamSubsystem` for lobby-assigned teams and falls back to PlayerStart settings. For unoccupied AI starts, it spawns an AI PC, a Pawn, and an `ARTSBTController` orchestrator.
   * **Win/Lose Evaluation**: `CheckWinLoseCondition` performs a full world scan using `TActorIterator<ASpawnerUnit>` to update alive tag counts. It evaluates `AWinLoseConfigActor` step-based conditions, including building counts, tag counts, match time, and resource levels.
   * **Data-Driven Spawning**: `SpawnUnits_Implementation` interprets `FUnitSpawnParameter` from DataTables. It uses `UGameplayStatics::BeginDeferredActorSpawnFromClass` to allow mesh and material overrides before finishing spawning. It manages `SquadId` assignment and global unit indexing via `HighestUnitIndex`.
   * **Nav Warmup**: `NavInitialisation` executes a synchronous pathfinding query between two random reachable points to ensure the `UNavigationSystemV1` is fully initialized before AI starts.
3. **Blueprint Interface**:
   * **Properties**: `AIPlayerPawnClass`, `AIPlayerControllerClass`, `AIOrchestratorClass`, `AIBehaviorTree`, `UnitSpawnParameters`, `GatherControllerTimer`.
   * **Functions**: `SpawnUnitFromDataTable`, `CheckAndRemoveDeadUnits`, `IsPathfindingRdy`, `SetupTimerFromDataTable`.
4. **Component Architecture**: Inherits from `AGameModeBase`. It interacts heavily with `AResourceGameState` for global data synchronization and `ACameraControllerBase` for player-specific commands.
5. **Network/Replication**:
   * Replicates `TimerIndex`, `AllUnits`, and `CameraUnits` via `GetLifetimeReplicatedProps`.
   * Utilizes Client RPCs like `Client_ShowLoadingWidget` and `Client_TriggerWinLoseUI` to sync state transitions to non-authoritative clients.
   * Spawning logic is server-authoritative via `Server` reliable RPCs.

## AResourceGameMode

1. **Purpose**: Specializes the game mode to handle a resource-based economy, including resource modification logic and sophisticated worker assignment heuristics.
2. **Implementation (CPP Analysis)**:
   * **Resource Logic**: `ModifyResource_Implementation` handles the arithmetic of the `TeamResources` array. It specifically checks `SupplyLikeResources` to determine if an amount should be added or subtracted (representing usage vs. gathering).
   * **Worker Assignment**: `AssignWorkAreasToWorker` implements a proximity-based assignment using a `DistanceThreshold` derived from `ResourceDistanceMultiplier`. It respects `IsWorkerDistributionSet` to balance workers across resource types using `GetCurrentWorkersForResourceType` vs `GetMaxWorkersForResourceType`.
   * **Area Indexing**: `GatherWorkAreas` uses `TActorIterator<AWorkArea>` to sort resource nodes into the `FWorkAreaArrays` struct based on their `WorkAreaData` type (Primary, Secondary, etc.).
   * **Affordability**: `CanAffordConstruction` iterates through `TeamResources` and compares against `FBuildingCost`, with specific handling for supply-cap logic.
3. **Blueprint Interface**:
   * **Properties**: `ResourceDistanceMultiplier`, `MaxResourceAreasToSet`, `SupplyLikeResources`, `TeamResources`.
   * **Functions**: `ModifyResource`, `ModifyMaxResource`, `CanAffordConstruction`, `AssignWorkAreasToWorker`, `SetAllCurrentWorkers`.
4. **Component Architecture**: Inherits from `ARTSGameModeBase`. Integrates the `FWorkAreaArrays` storage for spatial queries.
5. **Network/Replication**:
   * Replicated members: `NumberOfTeams`, `TeamResources`.
   * Uses Server RPCs (`ModifyResource`, `ModifyMaxResource`) to ensure resource transactions are verified on the authority.

## AUpgradeGameMode

1. **Purpose**: Manages the persistent research state for all teams, initializing tech trees and handling upgrade progression.
2. **Implementation (CPP Analysis)**:
   * **Tech Tree Init**: `InitializeUpgradesForTeams` populates the `AUpgradeGameState` with standard upgrade sets (e.g., "Robotic Cleave", "Tank Health") for up to 8 teams during `BeginPlay`.
   * **Research Execution**: `ResearchUpgrade` locates the `FUpgradeStatus` in the `TeamUpgradesArray` by name and sets `Researched = true`. It uses `MarkItemDirty` to trigger efficient networking through the `FTeamUpgrades` fast array serializer.
3. **Blueprint Interface**:
   * **Functions**: `InitializeUpgradesForTeams`, `AddUpgrade`, `ResearchUpgrade`, `InitializeSingleUpgrade`.
4. **Component Architecture**: Inherits from `AResourceGameMode`, leveraging the existing team and resource structures.
5. **Network/Replication**: While the logic resides in the GameMode (Server-only), the state is maintained in `AUpgradeGameState` which replicates the `TeamUpgradesArray` to all clients.

---
