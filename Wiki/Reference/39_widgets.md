# Widgets — RTS Unit Template C++ Reference

*C++ Reference · Chapter 39 of 39 Widgets*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/widgets

## UMapSwitchWidget

1. **Purpose**: Facilitates player confirmation for level transitions (map travel) via interactive actors.
2. **Implementation (CPP Analysis)**: Logic uses `UMapSwitchSubsystem` to persist cross-map state. `OnYesClicked` calls `MarkSwitchEnabledForMap` to unlock the destination tag before invoking `Server_TravelToMap` on the player controller. `InitializeWidget` dynamically adjusts visibility of Yes/No vs. OK buttons based on the `Enabled` state of the switch.
3. **Blueprint Interface**: `InitializeWidget(FString MapName, AMapSwitchActor* OwningActor, bool Enabled)`. Widget bindings: `DialogText`, `YesButton`, `NoButton`, `OkButton`.
4. **Component Architecture**: Subclass of `UUserWidget`. `NativeConstruct` performs dynamic binding of button delegates.
5. **Network/Replication**: Operates on the client; triggers `Server_TravelToMap` RPC on the server-owned Player Controller to initiate seamless or non-seamless travel.

## UStoryWidgetBase

1. **Purpose**: Provides a letter-by-letter "typewriter" text reveal system with support for background images or materials.
2. **Implementation (CPP Analysis)**: Uses a `FTimerHandle` (`RevealTimerHandle`) and `UpdateTextOnce` to increment `RevealedCount`. `NativeTick` handles an optional blinking cursor using `GetWorld()->GetTimeSeconds()` modulo math. Supports fallback UI generation in `NativeConstruct` using `WidgetTree->ConstructWidget` if bindings are missing.
3. **Blueprint Interface**: `StartStory`, `ResetStory`, `RevealAll`. Properties: `CharactersPerSecond`, `CursorType` (Enum), `DefaultText`, `DefaultImage`, `DefaultMaterial`.
4. **Component Architecture**: Uses `UBorder`, `UTextBlock`, and `UImage` bindings. Employs `UVerticalBox` for dynamic layout construction.
5. **Network/Replication**: Local UI purely.

## USquadHealthBar

1. **Purpose**: Aggregates health, shield, and level data across all units belonging to a specific `SquadId` and `TeamId`.
2. **Implementation (CPP Analysis)**: Overrides `UpdateWidget` to perform an actor iteration (`TActorIterator<AUnitBase>`) across the world. `ComputeSquadHealth` sums attributes of all valid, living squad members. Uses `AsyncTask(ENamedThreads::GameThread)` to ensure UI updates occur on the main thread if triggered externally.
3. **Blueprint Interface**: Inherits from `UUnitBaseHealthBar`. `bAlwaysShowSquadHealthbar` property.
4. **Component Architecture**: Extension of `UUnitBaseHealthBar`.
5. **Network/Replication**: Aggregates data from replicated attributes of units present in the client's world.

## UTalentChooser

1. **Purpose**: UI for managing character leveling and stat-based talent point allocation.
2. **Implementation (CPP Analysis)**: Maps `OwnerUnitBase->Attributes` (Stamina, AttackPower, etc.) to a series of ProgressBars. `UpdateProgressBars` calculates percentage based on `LevelUpData.MaxTalentsPerStat`. Uses a timer (`UpdateTimerHandle`) for polling updates via `UpdateWidget`.
3. **Blueprint Interface**: `StartUpdateTimer`, `StopTimer`, `UpdateWidget`, `UpdateProgressBars`, `InitializeAttributes`, `UpdateExperience`, `UpdateLevelAndTalents`, `CreateClassUIElements`, `InitializeLevelAndTalentUI`, `HandleTalentButtonClicked`, `OnLevelUpClicked`, `OnResetTalentsClicked`. Bindings: `ExperienceProgressBar`, `CurrentLevel`, `AvailableTalents`.
4. **Component Architecture**: Stores attribute pointers in `TArray<FGameplayAttributeData*>`. Dynamically retrieves UI components by name string (e.g., "ProgressBar\_%d").
5. **Network/Replication**: Interaction triggers `LevelUp()` and `ResetTalents()` on the `ALevelUnit` (which handles server-side logic).

## UAttributeTreeWidget

1. **Purpose**: Radial attribute tree. A second, independent progression track next to `UTalentChooser` — it has its **own** point pool, so spending here never consumes talent points and vice versa.
2. **Implementation (CPP Analysis)**: Reads a DataTable of `FAttributeTreeNodeRow` (the row NAME is the node id; each row carries `UnitTag`, ring/angle position, cost, the `EAttributeTreeStat` it raises and a tooltip). Drawing is done by the Slate widget `SAttributeTreeWidget`. The tree is team-wide: for each unit tag it looks up one representative `ALevelUnit` and caches it in a `TMap<FGameplayTag, TWeakObjectPtr<ALevelUnit>>`, because without the cache every node would run a `TActorIterator` over the whole world on every frame.
3. **Blueprint Interface**: `RefreshNodes`, `HandleGetHeaderText`, `AttributeTreeDataTable`. Investing goes through `ALevelUnit::InvestInAttributeTreeNode`; `ALevelUnit::ResetAttributeTree` refunds the pool.
4. **Component Architecture**: The points live on `ALevelUnit` as replicated `AttributeTreePoints` / `UsedAttributeTreePoints`, granted by `GrantAttributeTreePoints`. A node applies the matching GameplayEffect (`GE_*InvestmentEffect*`), which is also what makes the raise show up in the Mass combat fragment.
5. **Network/Replication**: The point pool is replicated and every investment is executed on the server, so the tree behaves identically for a client.
6. **Diagnostics**: `RTS.AttributeTree.Test [namepart] [nodeId]` invests one point and prints which combat values actually moved. `rts.attributetree.autotest=<seconds>` runs that test on its own, for measurement runs without a UI. `RTS.Speed.Test` proves a Haste point really reaches a player-issued move order.

## UDamageIndicator

1. **Purpose**: World-space floating text showing damage values with visual scaling and fading.
2. **Implementation (CPP Analysis)**: Calculates opacity via linear decrement per tick. `CalculateTextSize` and `CalculateTextColor` use `FMath::Clamp` and `Alpha` interpolation (Lerp) to scale font size and color between `MinDamage` and `MaxDamage` thresholds.
3. **Blueprint Interface**: `SetDamage`, `SetColour`. Properties: `IndicatorFont`, `MaxUnitCount`, `UpdateInterval`.
4. **Component Architecture**: Polling-based update via `StartUpdateTimer`.
5. **Network/Replication**: Local cosmetic effect; spawned based on damage events received by the client.

## UResourceWidget

1. **Purpose**: Displays team-wide resource stockpiles and worker assignments.
2. **Implementation (CPP Analysis)**: Retrieves data from `AResourceGameState`. `PopulateResourceList` iterates through `TeamResources` and instantiates `UResourceEntryWidget` instances. `UpdateWidget` uses a `TMap<EResourceType, const FResourceArray*>` for $O(1)$ lookup performance when syncing UI to game state.
3. **Blueprint Interface**: `SetTeamId`, `StartUpdateTimer`, `StopTimer`. Configuration: `ResourceIcons`, `ResourceDisplayNames`, `ResourceWorkerUICollapseOverrides`.
4. **Component Architecture**: Parent container for `UResourceEntryWidget`. Uses `UPanelWidget` for child management.
5. **Network/Replication**: Syncs UI state with replicated `FResourceArray` data from the GameState.

## UUnitTimerWidget

1. **Purpose**: Visualizes progress for unit-specific actions (Casting, Building, Repairing, Transporting).
2. **Implementation (CPP Analysis)**: Switches logic based on `UnitBase->GetUnitState()`. For `UnitData::Casting`, it calculates percent via `UnitControlTimer / CastTime`. For `IsATransporter`, it displays `CurrentUnitsLoaded / MaxTransportUnits`.
3. **Blueprint Interface**: `SetOwnerActor`, `TimerTick`. Bindings: `TimerBar`, `TransportText`. Configuration: `CastingColor`, `BuildColor`, `TransportColor`, etc.
4. **Component Architecture**: Ticking widget with a `TWeakObjectPtr` to the owner unit to prevent memory leaks if the unit is destroyed.
5. **Network/Replication**: Progress is driven by replicated timer variables on the unit.

## USoundControlWidget

1. **Purpose**: Provides a bridge between UI sliders and the `UStoryTriggerQueueSubsystem` for volume management.
2. **Implementation (CPP Analysis)**: Wrappers around `UStoryTriggerQueueSubsystem` getters and setters for Master and Default Sound volumes. Accesses subsystem via `UGameInstance`.
3. **Blueprint Interface**: `SetDefaultSoundVolume`, `GetDefaultSoundVolume`, `SetMasterVolume`, `GetMasterVolume`.
4. **Component Architecture**: Stateless utility widget.
5. **Network/Replication**: Local client settings.

## USpeechBubble

1. **Purpose**: Advanced dialogue system supporting branching paths, audio playback, and animation timings.
2. **Implementation (CPP Analysis)**: Consumes `UDataTable` rows (`FSpeechData_Texts` and `FSpeechData_Buttons`). `SetTableDataId` populates text and sets up button targets. `OnClick` advances state machine `WidgetIndex`. Handles `UAudioComponent` for speech and background tracks.
3. **Blueprint Interface**: `SetTableDataId`, `PlayButtonSound`, `SwitchWidget`. Bindings: `Text`, `Button_1` through `Button_4`, `WidgetSwitcher`.
4. **Component Architecture**: Integrated with `USpeechButton`. Uses `UWidgetSwitcher` to toggle between dialogue states.
5. **Network/Replication**: Local UI interaction.

## ULoadingWidget

1. **Purpose**: Displays game initialization progress.
2. **Implementation (CPP Analysis)**: `NativeTick` calculates progress by comparing `GetServerWorldTimeSeconds()` against `ServerWorldTimeStart`. Auto-destructs via `RemoveFromParent()` when `Elapsed >= TotalDuration`.
3. **Blueprint Interface**: `SetupLoadingWidget(float Duration, float StartTime)`. Binding: `LoadingBar`.
4. **Component Architecture**: Minimalist ticking widget.
5. **Network/Replication**: Uses replicated server time to ensure progress synchronization across clients.

## UWinConditionWidget

1. **Purpose**: Detailed dashboard showing map objectives and current progress.
2. **Implementation (CPP Analysis)**: Connects to `AWinLoseConfigActor`. `UpdateConditionText` implements a large switch for `EWinLoseCondition` (TaggedUnitsDestroyed, ResourceCount, etc.). Uses `RichTextBlock` for icon injection. `SplitPascalCase` utility cleans up tag names for display.
3. **Blueprint Interface**: `StartUpdateTimer`, `StopTimer`. Bindings: `ConditionText`, `RichConditionText`, numerous resource icon/text pairs.
4. **Component Architecture**: Polling-based update synchronized via `UpdateTimerHandle`.
5. **Network/Replication**: Displays data from the replicated `AWinLoseConfigActor`.

## USpawnEnergyBar

1. **Purpose**: Visualizes energy levels for unit production platforms.
2. **Implementation (CPP Analysis)**: Polling tick updates `EnergyBar` percent using `GetEnergy() / GetMaxEnergy()`.
3. **Blueprint Interface**: `SetOwnerActor`, `GetOwnerActor`, `TimerTick`. Bindings: `EnergyBar`, `CurrentEnergyLabel`, `MaxEnergyLabel`.
4. **Component Architecture**: Tied to `AUnitSpawnPlatform`.
5. **Network/Replication**: Reflects replicated energy values from the platform actor.

## USpeechButton

1. **Purpose**: Interactive button within a speech bubble to trigger dialogue transitions.
2. **Implementation (CPP Analysis)**: Overrides `OnClick` to broadcast `CallbackTableDelegate`. `SetTableDataId` invokes `PlayButtonSound` and updates the parent `USpeechBubble`.
3. **Blueprint Interface**: `New_Text_Id`, `SpeechBubble` reference.
4. **Component Architecture**: Custom `UButton` subclass.
5. **Network/Replication**: Client-side interaction.

## UTaggedUnitSelector

1. **Purpose**: Manage group selection UI for units assigned to specific hotkey tags.
2. **Implementation (CPP Analysis)**: `InitWidget` builds a `TMap` between `UTaggedUnitButton` instances and `ACustomControllerBase` tag properties (e.g., `KeyTagCtrl1`). Centralizes click handling via `HandleTaggedUnitButtonClicked`.
3. **Blueprint Interface**: `InitWidget`. Bindings for 16 specific tag buttons (Ctrl1-6, Alt1-6, Ctrl QWER).
4. **Component Architecture**: Orchestrator for `UTaggedUnitButton` components.
5. **Network/Replication**: Triggers `SelectUnitsWithTag` on the controller (local/server logic).

## UControlWidget

1. **Purpose**: Option menu for toggling camera and control preferences.
2. **Implementation (CPP Analysis)**: Directly modifies `ACameraBase->SwapScroll` and `ACustomControllerBase->SwapAttackMove`. Syncs `UCheckBox` state in `NativeConstruct`.
3. **Blueprint Interface**: Bindings: `SwapScrollCheckBox`, `SwapAttackMoveCheckBox`.
4. **Component Architecture**: Logic-heavy UI controller.
5. **Network/Replication**: Persists settings locally to the player's controller/pawn.

## UMapMarkerWidget

1. **Purpose**: Simple world-space label.
2. **Implementation (CPP Analysis)**: Wrapper for `UTextBlock::SetText`.
3. **Blueprint Interface**: `SetMarkerText`. Binding: `MarkerText`.
4. **Component Architecture**: Lightweight widget for `UWidgetComponent` usage.
5. **Network/Replication**: Client-side visual.

## UTaggedUnitButton

1. **Purpose**: Individual button representing a gameplay tag group.
2. **Implementation (CPP Analysis)**: Broadcasts `OnClicked` delegate with its associated `FGameplayTag`. `SetIcon` updates `IconImage` brush.
3. **Blueprint Interface**: `SetIcon`. Bindings: `MainButton`, `IconImage`.
4. **Component Architecture**: Atomic component for `UTaggedUnitSelector`.
5. **Network/Replication**: Local UI interaction.

## UAbilityButton

1. **Purpose**: HUD button for selecting unit abilities, handling selection logic and permissions.
2. **Implementation (CPP Analysis)**: Validates selection against CDO flags (`bDisabled`) and `UGameplayAbilityBase` team/owner keys (ForceEnabled vs Disabled). Implements precedence: OwnerForce > OwnerDisable > TeamForce.
3. **Blueprint Interface**: `OnClick`, `SetAbility`. Property: `Id`.
4. **Component Architecture**: Custom `UButton` that interacts with `AExtendedControllerBase`.
5. **Network/Replication**: Local validation before pushing ability classes into unit arrays.

## UMapMenuWidget

1. **Purpose**: Main menu interface for level selection and quitting.
2. **Implementation (CPP Analysis)**: Uses `TSoftObjectPtr<UWorld>` for map references. `OnMap1Clicked` resolves the long package name and calls `Server_TravelToMap`.
3. **Blueprint Interface**: `Map1Name`, `Map2Name`. Bindings: `Map1Button`, `Map2Button`, `ExitButton`.
4. **Component Architecture**: Uses `UKismetSystemLibrary::QuitGame` for exit functionality.
5. **Network/Replication**: Triggers server-side travel via Player Controller.

## USaveGameWidget

1. **Purpose**: UI for managing game save/load operations and viewing existing slots.
2. **Implementation (CPP Analysis)**: Interfaces with `UGameSaveSubsystem`. `PopulateSavesList` uses `UGameSaveSubsystem` to find and display save slots. `LoadSaveSummary` is used to display metadata (Map name, Timestamp).
3. **Blueprint Interface**: `InitializeWidget`, `HandleSlotItemClicked`. Bindings: `SlotNameTextBox`, `SavedSlotsList` (ScrollBox), `YesButton`, `NoButton`, `LoadButton`.
4. **Component Architecture**: Uses `WidgetTree->ConstructWidget` for dynamic list population.
5. **Network/Replication**: Save operations are typically handled by the server or local host via the subsystem.

## USaveSlotListItemWidget

1. **Purpose**: Individual entry in the save game list.
2. **Implementation (CPP Analysis)**: Binds `OnSelectClicked` to notify the `USaveGameWidget` parent.
3. **Blueprint Interface**: `InitializeItem`. Bindings: `SelectButton`, `LabelText`.
4. **Component Architecture**: Child widget of `USaveGameWidget`.
5. **Network/Replication**: Client-side UI.

## UUnitWidgetSelector

1. **Purpose**: Primary HUD component for managing multiple selected units, their abilities, and cooldowns.
2. **Implementation (CPP Analysis)**: Orchestrates visibility of selection buttons based on `SquadId` (grouping). `SetButtonLabelCount` generates sequential indexing (e.g., "0 / 1 / 2"). `UpdateAbilityCooldowns` polls the server via `Server_RequestCooldown`. `UpdateCurrentAbility` visualizes active casting snapshots.
3. **Blueprint Interface**: `InitWidget`, `ReplaceRarityKeywords`, `UpdateSelectedUnits`, `SetWidgetCooldown`, `UpdateAbilityCooldowns`, `UpdateAbilityButtonsState`, `UpdateCurrentAbility`, `UpdateQueuedAbilityIcons`, `OnAbilityQueueButtonClicked`, `OnCurrentAbilityButtonClicked`, `ChangeAbilityButtonCount`, `GetButtonsFromBP`, `SetButtonColours`, `SetButtonIds`, `SetVisibleButtonCount`, `SetButtonLabelCount`, `SetUnitIcons`.
4. **Component Architecture**: Complex orchestrator managing multiple arrays of child widgets (`SingleSelectButtons`, `AbilityQueIcons`, etc.).
5. **Network/Replication**: Heavily reliant on replicated unit state and RPCs for cooldown synchronization.

## UUnitBaseHealthBar

1. **Purpose**: Base class for unit overhead health and resource bars.
2. **Implementation (CPP Analysis)**: Calculates health/shield percentages from `Attributes`. `UpdateExperience` calculates XP bar fill based on `LevelUpData.ExperiencePerLevel`. Includes `ResetCollapseTimer` logic to hide the widget after inactivity.
3. **Blueprint Interface**: `SetOwnerActor`, `UpdateExperience`, `ResetCollapseTimer`, `CollapseWidget`, `UpdateWidget`. Bindings: `HealthBar`, `ShieldBar`, `CurrentHealthLabel`, `CharacterLevel`, etc.
4. **Component Architecture**: Designed for `UWidgetComponent` usage.
5. **Network/Replication**: Polled on client; reads from replicated unit attributes.

## USaveSlotClickHandler

1. **Purpose**: Helper object to bridge dynamic button clicks to save slot logic.
2. **Implementation (CPP Analysis)**: Stores a `SlotName` and calls `HandleSlotItemClicked` on the `USaveGameWidget` when `HandleClick` is triggered.
3. **Blueprint Interface**: Internal `UFUNCTION` `HandleClick`.
4. **Component Architecture**: `UObject` based utility, not a widget.
5. **Network/Replication**: Local memory management.

## UGameTimerWidget

1. **Purpose**: HUD timer showing elapsed match time.
2. **Implementation (CPP Analysis)**: `NativeTick` calculates difference between `GetServerWorldTimeSeconds()` and `AResourceGameState::MatchStartTime`. Formats result as `MM:SS`.
3. **Blueprint Interface**: Binding: `GameTime`.
4. **Component Architecture**: Simple ticking widget.
5. **Network/Replication**: Uses replicated GameState time variables.

## UMinimapWidget

1. **Purpose**: Interactive minimap with coordinate projection and camera control.
2. **Implementation (CPP Analysis)**: `NativeTick` counter-rotates the map based on `CameraBase->SpringArmRotator.Yaw`. `MoveCameraToMinimapLocation` uses 2D rotation math to transform local widget clicks into world XY, then performs a ground trace (`LineTraceSingleByChannel`) for Z-level adjustment. Supports Right-Click move commands via `ACustomControllerBase`.
3. **Blueprint Interface**: `InitializeForTeam`. Binding: `MinimapImage`.
4. **Component Architecture**: Uses dynamic material parameters (`TopographyTexture`, `MinimapTexture`) for rendering.
5. **Network/Replication**: Interaction triggers camera updates and move RPCs.

## UResourceEntryWidget

1. **Purpose**: Individual resource row in the HUD.
2. **Implementation (CPP Analysis)**: `SetResourceData` handles formatting for "Supply" (e.g., "10 / 100") vs. standard resources. `UpdateWorkerCount` performs local string-to-int math to update display.
3. **Blueprint Interface**: `UpdateWorkerCount`, `SetResourceData`. Bindings: `ResourceNameText`, `ResourceAmountText`, `WorkerCountText`, `AddWorkerButton`, `RemoveWorkerButton`.
4. **Component Architecture**: Atomic component used by `UResourceWidget`.
5. **Network/Replication**: Local representation of replicated resource counts.

## UWinLoseWidget

1. **Purpose**: Post-game screen for Victory/Defeat.
2. **Implementation (CPP Analysis)**: Sets input mode to `FInputModeUIOnly`. `OnOkClicked` persists cross-map unlocks via `UMapSwitchSubsystem` and triggers `Server_TravelToMap`.
3. **Blueprint Interface**: `SetupWidget`, `OnOkClicked`. Bindings: `ResultText`, `OkButton`.
4. **Component Architecture**: Modal UI.
5. **Network/Replication**: Triggers server-side travel via Player Controller.

## UAbilityChooser

1. **Purpose**: Menu for customizing unit ability loadouts and spending ability points.
2. **Implementation (CPP Analysis)**: Dynamically fetches buttons and icons by prefix (Offensive, Defensive, etc.). `ClearAbilityArray` empties specific sub-arrays (`SecondAbilities`, `ThirdAbilities`, etc.) on the `AAbilityUnit`. `UpdateAbilityDisplay` syncs point totals.
3. **Blueprint Interface**: `StartUpdateTimer`, `StopTimer`, `InitWidget`, `SetOwnerActor`, `UpdateAbilityDisplay`, `SetAbilityIcons`, `SetVisibleAbilityButtonCount`, `ClearAbilityArray`.
4. **Component Architecture**: Polling-based update.
5. **Network/Replication**: Local configuration that modifies replicated unit ability arrays.

## USelectorButton

1. **Purpose**: Interactive button used within selection grids to target specific units or toggle UI states.
2. **Implementation (CPP Analysis)**: If `SelectUnit` is true, calls `ControllerBase->SelectUnit(newID)`. Otherwise, toggles unit-specific widgets via `ControllerBase->SetWidgets(newID)`. Updates parent `UUnitWidgetSelector` names and colors.
3. **Blueprint Interface**: `OnClick`, `SetUnitSelectorId`. Properties: `Id`, `Selector` reference, `SelectUnit` (bool).
4. **Component Architecture**: Functional component for HUD.
5. **Network/Replication**: Triggers local selection logic.
