# Characters/Camera/BehaviorTree — RTS Unit Template C++ Reference

*C++ Reference · Chapter 6 of 39 Characters/Camera/BehaviorTree*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/characters-camera-behaviortree

This document provides a technical deep-dive into the Behavior Tree module for the RTS Unit Template camera and agent systems.

## UBTService\_PushGameStateToBB

1. **Purpose**: Periodically aggregates global game state from the perspective of a specific team and pushes it into the Blackboard to drive high-level AI decision-making.
2. **Implementation (CPP Analysis)**:
   * **Team Resolution**: In `PushOnce`, it resolves the active TeamId by checking the Owner Controller (checking for `ARTSBTController` or `AExtendedControllerBase`), a `ForcedTeamId` property, a Blackboard value, or falling back to a world search for controllers.
   * **Data Retrieval**: Uses `UGameplayStatics::GetAllActorsOfClass` to find an `ARLAgent` and calls `RLAgent->GatherGameState(TeamId)` to populate an `FGameStateData` struct.
   * **BB Injection**: Uses lambda helpers `SafeSetBBFloat` and `SafeSetBBInt` to validate Blackboard key existence via `BB->GetKeyID` before calling `SetValueAsFloat/Int`.
   * **Tick Logic**: Configured with `bCallTickOnSearchStart = true` and `bRestartTimerOnEachActivation = false` to ensure data is available immediately upon branch entry.
3. **Blueprint Interface**:
   * `UPROPERTY` keys for unit counts, health, and 6 resource tiers (Primary through Legendary).
   * `UPROPERTY` keys for `AgentPosition`, `AverageFriendlyPosition`, and `AverageEnemyPosition`.
   * `bDebug` flag for logging resource and position snapshots.
4. **Component Architecture**: Inherits from `UBTService`. Sets `NodeName = TEXT("Push GameState To Blackboard")`. Constructor sets `Interval = 0.1f`.
5. **Network/Replication**: Executed locally on the server (or client-side AI owner). Relies on `ARLAgent` gathering data from local or replicated game state.

## UBTService\_UpdateAgentPosition

1. **Purpose**: A lightweight service to keep a Vector blackboard key synchronized with the controlled pawn's world location.
2. **Implementation (CPP Analysis)**:
   * **Location Logic**: Inside `TickNode`, it retrieves the `AAIController` owner, gets the possessed `APawn`, and calls `Pawn->GetActorLocation()`.
   * **BB Update**: Directly calls `BB->SetValueAsVector` using the `AgentPositionKey`.
3. **Blueprint Interface**:
   * `UPROPERTY` `AgentPositionKey` (default: "AgentPosition").
   * `Interval` (default: 0.2f).
4. **Component Architecture**: Inherits from `UBTService`. Disables `bNotifyBecomeRelevant` and `bNotifyCeaseRelevant` to minimize overhead.
5. **Network/Replication**: Runs on the AI authority.

## ARTSBTController

1. **Purpose**: The primary AI Controller that runs the Behavior Tree and acts as the interface between the AI logic (Blackboard) and the Pawn's execution (InferenceComponent).
2. **Implementation (CPP Analysis)**:
   * **Execution**: `RunBehaviorTree` is called in `BeginPlay` (for orchestrators) and `OnPossess`.
   * **Watchdog Mechanism**: Monitors the last time a BT Service pinged via `NotifyBBServiceTick`. If `LastBBServiceTickTime` exceeds `BBServiceWatchdogTimeout`, it engages `bControllerBBFallbackEngaged` and starts its own BB update loop.
   * **Action Consumption**: In `Tick`, it calls `ConsumeSelectedActionJSON`, which reads `SelectedActionJSONKey` from BB. If non-empty and unique, it clears the BB value and dispatches it to the `ARLAgent` via `Inf->ExecuteActionFromJSON`.
   * **BB Push**: `PushBlackboardFromGameState_ControllerOwned` provides a fallback mechanism to populate the BB if services are not active, using `RLAgent->GatherGameState`.
3. **Blueprint Interface**:
   * `StrategyBehaviorTree`: The `UBehaviorTree` asset to execute.
   * `OrchestratorTeamId`: Explicit team ID for scenarios without pawn possession.
   * `bEnableControllerBBUpdates`: Toggle for the internal BB update loop.
4. **Component Architecture**: Inherits from `AAIController`. Manages `BBUpdateTimerHandle` for timer-based updates and `BBUpdateAccumulator` for tick-based cadence.
5. **Network/Replication**: Standard AI Controller replication. Action dispatch happens on the server.

## UBTT\_ChooseActionByIndex

1. **Purpose**: A Behavior Tree task that writes a specific, pre-defined action index to the Blackboard as a JSON string.
2. **Implementation (CPP Analysis)**:
   * **JSON Translation**: Resolves the Pawn's `UInferenceComponent` and calls `GetActionAsJSON` with the `Action` enum value cast to `int32`.
   * **BB Write**: Uses `SetValueAsString` on the key specified by `GetSelectedBlackboardKey()`.
3. **Blueprint Interface**:
   * `Action`: Enum of type `ERTSAIAction` to select the specific action.
   * `bDebug`: Toggle for error logging if the InferenceComponent is missing.
4. **Component Architecture**: Inherits from `UBTT_BlackboardBase`. Constructor adds a string filter to the `BlackboardKey`.
5. **Network/Replication**: Executes on the server within the BT execution flow.

## UBTT\_ChooseAction\_RuleBased

1. **Purpose**: Bridges the Blackboard state with the `URTSRuleBasedDeciderComponent` to select actions based on complex heuristics and DataTables.
2. **Implementation (CPP Analysis)**:
   * **State Reconstruction**: Reads a wide array of BB keys (UnitCounts, Resources, Positions) into an `FGameStateData` struct.
   * **Pawn Resolution**: Robustly finds the `APawn` by checking the AI Owner, the `AgentPawnKey` in BB, or the BT Component owner.
   * **Immediate Execution**: If `bExecuteActionImmediately` is true, it calls `Inference->ExecuteActionFromJSON` directly within the task, bypassing the Controller's tick consumption.
3. **Blueprint Interface**:
   * Comprehensive set of `FName` keys for all `FGameStateData` fields.
   * `bExecuteActionImmediately`: Whether to execute on the pawn immediately.
   * `bAlsoWriteToBB`: Whether to still write the JSON to Blackboard when executing immediately.
4. **Component Architecture**: Inherits from `UBTT_BlackboardBase`. Uses `GET_MEMBER_NAME_CHECKED` for string filtering.
5. **Network/Replication**: Runs on AI authority.

## UBTT\_ExampleDecideAction

1. **Purpose**: A reference implementation for simple branching logic within a C++ task node.
2. **Implementation (CPP Analysis)**:
   * **Logic**: Compares `MyUnitCountKey` and `EnemyUnitCountKey` from BB.
   * **Branching**: Calculates `Diff = MyCount - EnemyCount` and checks against `AdvantageThreshold` to pick between `ActionIfAdvantage` or `ActionIfDisadvantage`.
   * **Translation**: Uses `InferenceComp->GetActionAsJSON` to convert the chosen enum to a JSON string.
3. **Blueprint Interface**:
   * `AdvantageThreshold`: Int threshold for comparison.
   * `ActionIfAdvantage` / `ActionIfDisadvantage`: Enums of type `ERTSAIAction`.
4. **Component Architecture**: Inherits from `UBTT_BlackboardBase`.
5. **Network/Replication**: Runs on AI authority.

## URTSRuleBasedDeciderComponent

1. **Purpose**: The core logic engine for rule-based AI. It evaluates game state against DataTables and handles spatial fallbacks like camera wandering and attack sequences.
2. **Implementation (CPP Analysis)**:
   * **Rule Evaluation**: `EvaluateRuleRow` checks `GameTimeCap`, resource costs (handling Supply-type resources differently via `AResourceGameState`), and `UnitCaps` (supporting AND/OR logic).
   * **Attack Sequences**: `ExecuteAttackRuleRow` teleports the `ARLAgent` to a target position. It calculates ground adjustment using `LineTraceSingleByChannel` and validates the point using `UNavigationSystemV1::ProjectPointToNavigation`.
   * **Attack Block & Return**: Uses `bAttackReturnBlockActive` to prevent new decisions during an attack. `FinalizeAttackReturn` handles the teleport back and executes a `left_click 1` post-action.
   * **Wander Logic**: `PickWanderActionIndex` selects camera movement directions. It enforces `WanderMinSameDirectionRepeats` to prevent erratic camera jitter.
   * **Spatial Search**: `PopulateAttackPositions` uses `TActorIterator` to find enemy units/buildings of specific classes and caches their locations.
3. **Blueprint Interface**:
   * `bUseDataTableRules` / `RulesDataTable`: Normal logic (e.g. build orders).
   * `bUseAttackDataTableRules` / `AttackRulesDataTable`: High-priority spatial logic.
   * `AttackRuleCheckIntervalSeconds`: Cooldown between attack evaluations.
   * `bWanderTwoStep`: Toggle for `Selection -> Move` wander behavior (`WanderSelectionAction`, `WanderAbilityAction`).
4. **Component Architecture**: `UActorComponent`. Uses `FTimerHandle` for position refreshing and attack returns.
5. **Network/Replication**: Intended to run on the server. NavMesh projection relies on server-side navigation data.

---
