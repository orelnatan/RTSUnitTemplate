# RTS Player Controller — RTS Unit Template C++ Reference

*C++ Reference · Chapter 13 of 39 RTS Player Controller*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/rts-player-controller

## AControllerBase

1. **Purpose**: Core RTS player controller providing base unit selection state, input modifier tracking, and coordinate-based waypoint management for both Dijkstra and UE pathfinding.
2. **Implementation (CPP Analysis)**:
   * **Formation Logic**: `ComputeGridSize` and `CalculateGridOffset` generate relative offsets for unit placement. `RunUnitsAndSetWaypoints` iterates through selected units to assign these locations.
   * **Spatial Tracing**: `TraceRunLocation` utilizes `LineTraceSingleByObjectType` against `ECC_WorldStatic` to project orders onto the landscape, specifically checking for `ANavModifierVolume` to invalidate orders in non-navigable areas.
   * **State Management**: Uses `SetUnitState_Replication` (Server) and `SetUnitState_Multi` (Multicast) to synchronize unit behavior enums across the network.
   * **Pathfinding Integration**: Bridges the HUD-level Dijkstra results into unit movement arrays (`RunLocationArray`).
3. **Blueprint Interface**:
   * **UPROPERTIES**: `SelectedUnits` (TArray), `UseUnrealEnginePathFinding` (Bool), `GridSpacing` (Formation density), `SelectableTeamId` (Team ownership).
   * **UFUNCTIONS**: `ShiftPressed/Released`, `TPressed` (Attack Toggle), `JumpCamera`, `SelectUnit`.
4. **Component Architecture**:
   * Constructor configures basic RTS interaction: `bShowMouseCursor = true`, `DefaultMouseCursor = Crosshairs`.
   * `InitCameraHUDGameMode` performs critical linkage between `Pawn` (as `ACameraBase`), `HUD` (as `APathProviderHUD`), and `GameMode`.
5. **Network/Replication**:
   * Replicates input states (`IsShiftPressed`, `IsCtrlPressed`, `AttackToggled`) and `CameraBase` reference.
   * Utilizes Server RPCs for authoritative movement (`MoveToLocationUEPathFinding`) and Multicast for cosmetic sync (`Multi_SetBuildingWaypoint`).

## AWidgetController

1. **Purpose**: Handles UI-to-Logic transactions for unit progression, level data persistence, and team-based resource management.
2. **Implementation (CPP Analysis)**:
   * **Unit Mutation**: Loops through `SelectedUnits` or scans `RTSGameMode->AllUnits` by `UnitIndex` or `TalentTag` to apply state changes.
   * **Investment Logic**: `HandleInvestmentUnitByTagServer_Implementation` uses a lambda-based dispatch pattern to apply attribute increments (Stamina, Haste, Armor, etc.) across unit groups.
   * **Resource Bridging**: Interfaces with `AResourceGameMode` to poll or modify primary/secondary/tertiary resources via `UGameplayStatics::GetGameMode`.
3. **Blueprint Interface**:
   * **UFUNCTIONS**: `SaveLevel`, `LevelUp`, `ResetTalents`, `ModifyResource`, `AddWorkerToResource`. All primary mutations are `Server, Reliable` RPCs.
4. **Component Architecture**:
   * Inherits from `AControllerBase`. Relies on unit-level functions like `LoadAbilityAndLevelData` for serialization.
5. **Network/Replication**:
   * Strictly enforces Server-authoritative resource and attribute modifications to prevent client-side data tampering.

## AExtendedControllerBase

1. **Purpose**: Manages complex RTS building placement (WorkAreas), hierarchical snapping systems, Energy Wall connections, and Ability Indicators.
2. **Implementation (CPP Analysis)**:
   * **WorkArea Dragging**: `MoveWorkArea_Local` uses raycasting constrained to NavMesh (`ProjectPointToNavigation`). It employs `ComputeGroundedLocation` to ensure building foundations sit correctly on the landscape.
   * **Snapping Algorithm**: `SnapToActor` implements axis-aligned snapping. It calculates building footprints via capsule radii or mesh bounds and uses `UKismetSystemLibrary::BoxOverlapActors` for pre-placement collision validation.
   * **Wall Connectivity**: `TryConnectEnergyWall` and `WallTrace` manage the logic for connecting buildings. `WallTrace` specifically filters out the initiator, target, and attached actors to detect real geometry obstructions.
   * **Mass Integration**: `BatchSetRotateToMouseTagLocally` manipulates Mass Entity tags (`FMassRotateToMouseTag`) for high-performance unit rotation towards the cursor.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `SnapGap`, `SnapDistance`, `EnergyWallSnapZTolerance`, `ExtensionGroundZThreshold`.
   * **UFUNCTIONS**: `SetWorkArea`, `TryConnectEnergyWall`, `SelectUnitsWithTag`.
4. **Component Architecture**:
   * Inherits from `AWidgetController`.
   * Subscribes to `UMassSignalSubsystem` for resource extraction signals to drive `UpdateExtractionSounds`.
5. **Network/Replication**:
   * Replicates `ReplicatedMouseLocation` for non-owning client ability visualization.
   * Uses `Server_FinalizeWorkAreaPosition` to commit ghost placements to the authoritative simulation.

## ACustomControllerBase

1. **Purpose**: High-level RTS coordinator managing optimal group movement, formation assignments, and visual systems (Fog of War/Minimap).
2. **Implementation (CPP Analysis)**:
   * **Hungarian Algorithm**: `SolveHungarian` provides an $O(n^3)$ solution to the linear assignment problem, ensuring units are matched to formation slots that minimize total squared travel distance.
   * **Batch Movement**: `Batch_CorrectSetUnitMoveTargets` optimizes network traffic by grouping move orders. It handles local client-side prediction (`Client_Predict_Batch_CorrectSetUnitMoveTargets`) to hide latency.
   * **Vision Systems**: `UpdateFogMaskWithCircles` maps Mass Entity positions to `AFogActor` texture updates. `UpdateMinimap` performs similar mapping for the UI minimap.
   * **Formation Validation**: `ValidateAndAdjustGridLocation` iteratively searches for valid NavMesh space to fit a group formation, shifting or shrinking spacing as necessary.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `NavMeshProjectionExtent`, `MainHUDs` (TArray of widget classes).
   * **UFUNCTIONS**: `RightClickPressedMass`, `LeftClickPressedMass`, `SetHoldPositionOnSelectedUnits`.
4. **Component Architecture**:
   * Inherits from `AExtendedControllerBase`.
   * Caches a reference to the `AMinimapActor`.
5. **Network/Replication**:
   * Implements sophisticated "Movement Prediction" where clients add `FMassStateRunTag` and `FMassClientPredictionFragment` immediately, allowing processors to react before the server's MoveTarget replicates.

## ACameraControllerBase

1. **Purpose**: Dedicated camera controller for state-driven RTS navigation, unit focus logic, and network-synchronized loading sequences.
2. **Implementation (CPP Analysis)**:
   * **State Machine**: `CameraBaseMachine` handles transitions between `UseScreenEdges`, `MoveWASD`, `OrbitAndMove`, and `LockOnSpeaking` states.
   * **Sync Logic**: `Server_UpdateCameraUnitMovement` throttles network traffic by moving the "Camera Unit" (a physical entity representing the camera focus) using `CorrectSetUnitMoveTarget` at a configurable interval.
   * **Initialization Retry**: `Retry_ShowLoadingWidget` uses a timer loop to ensure widgets are only added once `ULocalPlayer` and `ViewportClient` are ready after map travel.
   * **Math Helpers**: `CalculateUnitsAverage` determines the geometric center of unit clusters for the automatic camera tracking mode.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `CameraUnitUpdateInterval`, `OrbitPositions` (TArray), `UnitZoomScaler`.
   * **UFUNCTIONS**: `SetCameraState`, `Server_TravelToMap`, `ToggleLockCamToCharacter`, `ZoomIn/Out`.
4. **Component Architecture**:
   * Inherits from `ACustomControllerBase`. Operates primarily on the `ACameraBase` pawn.
5. **Network/Replication**:
   * `Server_SyncCameraPosition` provides unreliable, high-frequency position updates to the server for non-owning client camera visualization.
   * Manages `bServerTravelInProgress` guard to prevent race conditions during map transitions.

---
