# NavFilters — RTS Unit Template C++ Reference

*C++ Reference · Chapter 32 of 39 NavFilters*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/navfilters

## UNavFilter\_Escape

1. **Purpose**: Provides a navigation query filter specifically designed to allow units currently positioned within a high-cost or "dirty" area (defined by `UNavArea_Obstacle`) to calculate a path out of it.
2. **Implementation (CPP Analysis)**: The implementation resides in the constructor. It utilizes the `FNavigationFilterArea` structure to target `UNavArea_Obstacle`. By setting `bIsExcluded = false`, it ensures the area is not an absolute barrier. It overrides `TravelCostOverride` and `EnteringCostOverride` to a relatively low value (`5.0f`). This logic tricks the A\* pathfinding algorithm: since entering/traveling through the obstacle is now "cheaper" than its default high cost, the pathfinder can successfully resolve a path from inside the obstacle to the nearest valid navigation polygon outside of it.
3. **Blueprint Interface**: Exposed to the Unreal Editor via `UCLASS()` macro. It inherits standard `UNavigationQueryFilter` properties. No custom `UPROPERTIES` or `UFUNCTIONS` are defined, as the behavior is hard-coded in the constructor for specialized "escape" logic.
4. **Component Architecture**: Derived from `UNavigationQueryFilter`. It populates the `Areas` array during the `ObjectInitializer` phase of the constructor.
5. **Network/Replication**: Navigation filters are utilized by the `NavigationSystem` during pathfinding queries on the server (or client-side for predicted movement). This class contains no replicated state or RPCs.

## UNavFilter\_Strict

1. **Purpose**: Enforces an absolute traversal restriction on areas marked as `UNavArea_Obstacle`, treating them as solid obstacles regardless of their default cost.
2. **Implementation (CPP Analysis)**: In the constructor, a `FNavigationFilterArea` is defined for `UNavArea_Obstacle`. The key logic is setting `bIsExcluded = true`. In Unreal Engine's navigation system, setting `bIsExcluded` on a filter area tells the pathfinder to treat that specific `NavArea` class as null/non-traversable space for any query using this filter.
3. **Blueprint Interface**: Exposed via `UCLASS()`. Inherits standard `UNavigationQueryFilter` functionality. No custom properties or functions are exposed.
4. **Component Architecture**: Derived from `UNavigationQueryFilter`. Configuration is strictly performed within the constructor by appending the exclusion rule to the `Areas` array.
5. **Network/Replication**: No network replication logic. Pathfinding using this filter is handled locally by the AI Controller's path request on the authoritative side.

---

## APlayerStartBase

1. **Purpose**: Extends the standard `APlayerStart` to serve as a configuration hub for RTS-specific player initialization. It stores team data, AI flags, and references to UI/Audio assets required at the start of a match.
2. **Implementation (CPP Analysis)**: The implementation is currently declarative, defining data structures for other systems (like `AGameMode` or `APlayerController`) to consume. It integrates with `AWaypoint` for initial unit direction and holds references to various `USoundBase` assets for standard RTS feedback (Run, Ability, Attack, etc.). It also links to widget classes (`UUnitWidgetSelector`, `UTaggedUnitSelector`, `UResourceWidget`) for UI setup during the initialization phase of the player pawn and controller.
3. **Blueprint Interface**:
   * `SelectableTeamId` (int): `UPROPERTY(EditAnywhere, BlueprintReadWrite)`. Team ID assigned to the player or AI spawning at this location.
   * `bIsAi` (bool): `UPROPERTY(EditAnywhere, BlueprintReadWrite)`. Flag to indicate if an AI controller should be initialized for this player start.
   * `DefaultWaypoint` (AWaypoint\*): `UPROPERTY(EditAnywhere, BlueprintReadWrite)`. Reference to an actor used for initial pathfinding or unit assembly.
   * `WaypointSound`, `RunSound`, `AbilitySound`, `AttackSound`, `DropWorkAreaFailedSound`, `DropWorkAreaSound` (USoundBase\*): Audio cues for various RTS actions to be utilized by the `PlayerController`.
   * `SelectorWidget` (UUnitWidgetSelector\*): Pointer to the unit selection widget logic.
   * `TaggedUnitSelector` (UTaggedUnitSelector\*): Pointer to the tagged unit UI management logic.
   * `ResourceWidget` (UResourceWidget\*): Pointer to the resource display UI logic.
4. **Component Architecture**: Inherits from `APlayerStart`. It does not introduce new sub-components in the header; it relies on the inherited `UCapsuleComponent` for collision and `UArrowComponent` for orientation in the editor.
5. **Network/Replication**: Follows standard `APlayerStart` networking behavior. The actor is primarily used on the server during the `ChoosePlayerStart` phase of the `AGameModeBase` lifecycle. The custom properties are intended for server-side initialization of player-related classes.

---
