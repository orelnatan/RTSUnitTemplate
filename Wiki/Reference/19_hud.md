# HUD — RTS Unit Template C++ Reference

*C++ Reference · Chapter 19 of 39 HUD*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/hud

## AHUDBase

1. **Purpose**: Acts as the central visualization and selection hub for the RTS environment. It handles screen-space selection logic (both skeletal and Instanced Static Mesh units), 3D-to-2D projection for UI elements (like movement lines and waypoints), and proximity-based unit interactions.
2. **Implementation (CPP Analysis)**:

   * **Selection Logic**: `DrawHUD` implements a marquee selection. It calculates a scaled selection rectangle (`RectangleScaleSelectionFactor`) and uses `GetActorsInSelectionRectangle` for standard actors. For performance, it projects world locations to screen space to verify containment.
   * **ISM Selection**: `SelectISMUnitsInRectangle` iterates through `AMassUnitBase` actors and their `FMassUnitVisualFragment`. It retrieves instance transforms from `UInstancedStaticMeshComponent` to perform screen-space AABB tests on individual instances.
   * **Visualizations**: `DrawDashedLine3D` projects 3D world segments into 2D screen space using `ProjectWorldLocationToScreen`. It segments lines based on `DashLen` and `GapLen`.
   * **Waypoint Rendering**: `DrawSelectedBuildingWaypointLinks` performs line traces (`LineTraceSingleByChannel`) against `ECC_WorldStatic` to detect terrain clipping, adjusting waypoint links vertically to ensure visibility.
   * **Logic Loops**: `MoveUnitsThroughWayPoints` and `IsSpeakingUnitClose` iterate through unit arrays, calculating Euclidean distances (`sqrt` of squared differences) to trigger state changes or UI updates (Speech Bubbles).
3. **Blueprint Interface**:

   * **UFUNCTIONS**: `SelectISMUnitsInRectangle`, `DrawDashedLine3D`, `SetExtensionPreviewLine`, `DeselectAllUnits`, `SetUnitSelected`, `IsSpeakingUnitClose`.
   * **UPROPERTIES**: Extensive configuration for visuals: `WPLineColor`, `UnitWPLineColorMove`, `ClickIndicatorRadius`, `RectangleScaleSelectionFactor`, `bSelectFullSquad`.
4. **Component Architecture**: Inherits from `AHUD`. It does not define custom sub-components but heavily interacts with `UMassEntitySubsystem`, `UInstancedStaticMeshComponent`, and `UWidgetSwitcher`.
5. **Network/Replication**: Overrides `GetLifetimeReplicatedProps`. Selection logic is primarily local, but `SelectUnitsFromSameSquad` forwards requests to `ACameraControllerBase::Server_SelectUnitsFromSameSquad` to ensure squad-wide state synchronization across the server.

## APathProviderHUD

1. **Purpose**: Extends `AHUDBase` to provide a Dijkstra-based pathfinding system. It generates navigation grids from data tables, pre-calculates Dijkstra matrices for specific center points, and provides real-time path refinement.
2. **Implementation (CPP Analysis)**:

   * **Grid Generation**: `CreatePathMatrix` generates a 2D grid of points based on `ColCount`, `RowCount`, and `Delta`. It uses `LineTraceSingleByChannel` to verify connectivity between nodes, ignoring units via `QueryParams`.
   * **Dijkstra Algorithm**: `Dijkstra` implements the shortest-path algorithm. It uses a queue-based approach (`DijkstraInit`, `CheckDijkstraLoop`) to populate `FDijkstraRow` structures with cost and parent-pointer data.
   * **Path Reconstruction**: `GetDijkstraPath` traverses the parent pointers from an `EndId` back to the start node (Id 1) within `MaxPathIteration` limits.
   * **Real-Time Refinement**: `GetPathReUseDijkstra` combines pre-calculated paths with a local, real-time Dijkstra pass. It performs line-of-sight checks between nodes in the combined path to simplify and optimize the final route.
   * **Execution Timing**: Uses `StartTimer` in `Tick` to delay grid creation (`CreateGridAndDijkstra`) until the environment is loaded. `ControlTimer` regulates the frequency of `SetNextDijkstra` calls to distribute CPU load.
3. **Blueprint Interface**:

   * **UFUNCTIONS**: `CreateGridAndDijkstra` (Manual trigger), `SetNextDijkstraTo` (Assigns a unit to a navigation matrix based on location), `SetDijkstraWithClosestZDistance`.
   * **UPROPERTIES**: `GridDataTable` (Source for grid specs), `MaxCosts`, `MaxDistance`, `Debug` (Triggers `DrawDebugLine` and `DrawDebugCircle` for grid visualization).
4. **Component Architecture**: Inherits from `AHUDBase`. Utilizes `FGridData` rows from a `UDataTable` to define multiple navigation areas.
5. **Network/Replication**: Pathfinding calculations are performed on the HUD instance. Results are typically applied to units which then synchronize their movement state via standard movement replication.

---
