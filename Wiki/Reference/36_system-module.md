# System Module — RTS Unit Template C++ Reference

*C++ Reference · Chapter 36 of 39 System Module*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/system-module

This document provides a technical deep-dive into the core subsystems of the RTS Unit Template system module.

## UGameSaveSubsystem

1. **Purpose**: Manages the persistence of game state, including actor data (Units, WorkAreas), player camera transforms, map switch states, and level-specific metadata.
2. **Implementation (CPP Analysis)**:
   * **Serialization**: Iterates through `TActorIterator<AUnitBase>` and `TActorIterator<AWorkArea>`. It captures transforms, GAS attributes (via `UAttributeSetBase`), and ability states (via `IAbilitySystemInterface`).
   * **Map Transitions**: If a loaded save specifies a different map, it binds to `FCoreUObjectDelegates::PostLoadMapWithWorld` and triggers `UGameplayStatics::OpenLevel`. Data application is deferred until the new world is ready.
   * **Actor Matching**: Uses a tiered approach in `ApplyLoadedData`. It first attempts to match existing actors via `UnitIndex` (for `ALevelUnit`) or `ActorName`. If no match is found, it spawns a new instance using `SavedUnit.UnitClassPath`.
   * **Mass Integration**: Synchronizes `FMassMoveTargetFragment` and `FMassAIStateFragment` to the loaded location and updates entity tags via `MassUnit->SwitchEntityTagByState`.
   * **Ability Logic**: Checks `bExecuteOnLoadIfDisabled` for abilities that are disabled in the save but should trigger on load.
3. **Blueprint Interface**:
   * `UFUNCTION SaveCurrentGame(SlotName)`: Primary entry point for saving.
   * `UFUNCTION LoadGameFromSlot(SlotName)`: Primary entry point for loading.
   * `UFUNCTION GetAllSaveSlots()`: Returns sorted list of `.sav` files.
   * `UFUNCTION LoadSaveSummary(...)`: Retrieves metadata without fully loading the world.
   * `UPROPERTY DefaultUnitClass`: Configuration for fallback spawning.
4. **Component Architecture**: Inherits from `UGameInstanceSubsystem`. Singleton lifetime tied to the Game Instance.
5. **Network/Replication**: Operates on the Server/Authority. It contains logic to mirror ability key toggles to specific clients using `ACustomControllerBase::Client_ApplyOwnerAbilityKeyToggle` to ensure UI/Local state consistency.

## UPlayerTeamSubsystem

1. **Purpose**: Maintains player-to-team associations across level travels and session reconnections.
2. **Implementation (CPP Analysis)**:
   * **Identity Redundancy**: Stores team IDs in three distinct maps: `PendingTeams` (by `PlayerId`), `PendingTeamsByName` (by `PlayerName`), and `PendingTeamsByNetworkAddress`. This provides robustness against PlayerId resets during transitions.
   * **Consumption Logic**: `GetTeamForPlayer` includes a `bConsume` flag to optionally remove entries once retrieved, preventing stale data.
3. **Blueprint Interface**:
   * `UFUNCTION SetTeamForPlayer(PC, TeamId)`: Registers a player's team.
   * `UFUNCTION GetTeamForPlayer(PC, OutTeamId, bConsume)`: Retrieves the registered team.
   * `UFUNCTION ClearAll()`: Wipes all mappings.
4. **Component Architecture**: Inherits from `UGameInstanceSubsystem`.
5. **Network/Replication**: Server-side only. Used by GameMode logic to assign teams to newly joined or traveled PlayerControllers.

## UStoryTriggerQueueSubsystem

1. **Purpose**: Handles the sequential display of narrative widgets and synchronized audio playback.
2. **Implementation (CPP Analysis)**:
   * **Queue Management**: Uses a `TArray<FStoryQueueItem>` for FIFO processing. `TryPlayNext` is called whenever the queue is updated or a previous item finishes.
   * **Resource Resolution**: Resolves `TSoftObjectPtr` for textures and materials synchronously at the moment of display.
   * **Timers**: Uses `FTimerHandle` for `ActiveTimerHandle` (widget lifetime) and `NextStoryTimerHandle` (3-second delay between items).
   * **Volume Management**: Modifies `MasterSoundClass` volume and calculates a `GlobalSoundMultiplier` based on the triggering source (Actor or Component).
3. **Blueprint Interface**:
   * `UFUNCTION EnqueueStory(Item)`: Adds a new narrative item to the queue.
   * `UFUNCTION ClearActive()`: Forcibly terminates the current story item.
   * `UPROPERTY MasterSoundClass`: Target for master volume control.
4. **Component Architecture**: Inherits from `UGameInstanceSubsystem`. Interacts with `UStoryWidgetBase` and `AExtendedCameraBase`.
5. **Network/Replication**: Local-only subsystem. Intended for local player UI and audio feedback.

## UMapSwitchSubsystem

1. **Purpose**: Tracks binary states ("Switch Tags") for specific maps, persisting them throughout a session.
2. **Implementation (CPP Analysis)**:
   * **Key Normalization**: `NormalizeMapKey` strips PIE prefixes (`UEDPIE_`) and derives the asset name from long package names.
   * **Storage**: Uses `TMap<FString, TSet<FName>>` for session-persistent tag storage.
   * **Integration**: Provides `ExportStateForSave` and `ImportStateFromSave` for the `UGameSaveSubsystem`.
3. **Blueprint Interface**:
   * `UFUNCTION MarkSwitchEnabledForMap(MapName, SwitchTag)`: Enables a specific gameplay switch.
   * `UFUNCTION IsSwitchEnabledForMap(MapName, SwitchTag)`: Checks if a switch is enabled.
4. **Component Architecture**: Inherits from `UGameInstanceSubsystem`.
5. **Network/Replication**: Typically runs on the Server to maintain authority over world state.

---
