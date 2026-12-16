# GameStates — RTS Unit Template C++ Reference

*C++ Reference · Chapter 18 of 39 GameStates*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/gamestates

## AResourceGameState

1. **Purpose**: Acts as the central authority for global match resources and session state management. It tracks resource pools across teams and handles the synchronization of match start sequences and UI loading states.
2. **Implementation (CPP Analysis)**:

   * **Replication Setup**: `GetLifetimeReplicatedProps` registers `TeamResources`, `IsSupplyLike`, `LoadingWidgetConfig`, `MatchStartTime`, and `bStartupFreezeReleased`.
   * **UI Synchronization**: `OnRep_LoadingWidgetConfig` is triggered on clients. It iterates through the world's `PlayerControllerIterator`, specifically targeting the local player controller (via `IsLocalPlayerController()`) and calling `CheckForLoadingWidget()` on the `ACameraControllerBase` to update the HUD/Loading screen.
   * **Resource Management**: `SetTeamResources` allows the server to push raw resource data into the replicated `TeamResources` array.
3. **Blueprint Interface**:

   * **UPROPERTIES**:
     + `TeamResources` (`TArray<FResourceArray>`): Replicated resources per team.
     + `IsSupplyLike` (`TArray<bool>`): Replicated metadata defining resource behavior.
     + `LoadingWidgetConfig` (`FLoadingWidgetConfig`): Replicated config for UI state.
     + `MatchStartTime` (`float`): Global timestamp for session start.
     + `bStartupFreezeReleased` (`bool`): Global control flag for unit movement/input availability.
   * **UFUNCTIONS**:
     + `OnRep_TeamResources()`: Notify function for resource updates.
     + `SetTeamResources()`: Server-side data setter.
     + `OnRep_LoadingWidgetConfig()`: Internal notify for client-side UI logic.
4. **Component Architecture**: Derived from `AGameStateBase`. It does not define additional sub-components in the constructor.
5. **Network/Replication**:

   * Server-authoritative resource distribution.
   * Uses `OnRep` notifications to ensure late-joining clients or state-changing clients can correctly synchronize transient UI elements (Loading Widgets).

---

## AUpgradeGameState

1. **Purpose**: Specializes `AResourceGameState` to manage technology progression and research status for all participating teams using an efficient replication model.
2. **Implementation (CPP Analysis)**:

   * **Optimization**: Utilizes `FFastArraySerializer` patterns. Functions like `SetUpgradeResearched` use `MarkItemDirty()` to replicate only specific item changes within the struct array, rather than the entire collection.
   * **Team Mapping**: Uses a 1-based `TeamId` convention for external calls, which is mapped to a 0-indexed `TeamUpgradesArray` internally.
   * **Search Logic**: `GetUpgradeInvestmentEffect` and `GetUpgradeResearchedStatus` implement string-based lookups (`ESearchCase::IgnoreCase`) to bridge data-driven design (strings) with internal state.
   * **Authority Guarding**: Most modification functions (e.g., `AddUpgradeToTeam`, `ResearchUpgradeByName`) check `HasAuthority()` to ensure state integrity is maintained on the server.
3. **Blueprint Interface**:

   * **UPROPERTIES**:
     + `TeamUpgradesArray` (`TArray<FTeamUpgrades>`): Replicated collection of research states per team.
   * **UFUNCTIONS**:
     + `SetTeamUpgrades()`: Bulk initialization of team tech state.
     + `SetUpgradeResearched()`: Index-based research status toggle.
     + `GetUpgradeInvestmentEffect()`: Returns associated `UGameplayEffect` for specific upgrades.
     + `AddUpgradeToTeam()`: Appends new upgrade definitions to a team's pool.
     + `GetUpgradeResearchedStatus()`: Queries the status of a specific upgrade by name.
     + `ResearchUpgradeByName()`: Toggles research status using string identifiers.
4. **Component Architecture**: Extends `AResourceGameState`. Inherits base behavior and focuses on the technology/research domain.
5. **Network/Replication**:

   * Employs `FFastArraySerializer` via `FTeamUpgrades` and `FUpgradeStatus` structs.
   * Uses `MarkArrayDirty()` when adding or resizing the team list.
   * Uses `MarkItemDirty()` for high-frequency updates like researching a single node.
   * `OnRep_TeamUpgrades()` provides a hook for UI elements to react to broad research changes.

---
