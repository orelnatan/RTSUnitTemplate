# Camera Advanced Systems — RTS Unit Template C++ Reference

*C++ Reference · Chapter 3 of 39 Camera Advanced Systems*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/camera-advanced-systems

This document covers the technical implementation of the Reinforcement Learning (RL), Memory, and Behavior Tree (BT) sub-modules used for automated camera and agent control.

---

## URTSRuleBasedDeciderComponent

1. **Purpose**: Provides a logic-driven decision engine that evaluates the current game state against designer-defined rules in DataTables to output camera/ability actions.
2. **Logic & Algorithms (CPP Analysis)**:
   * **Weighted Random Selection**: In `EvaluateRulesFromDataTable`, multiple matching rules are aggregated. A weighted random selection is performed based on the `Frequency` property of each `FRTSRuleRow`.
   * **Attack-Return Sequence**: `ExecuteAttackRuleRow` captures the agent's current location, moves it to a target (ground-adjusted via `LineTraceSingleByChannel` and `ProjectPointToNavigation`), executes actions, and schedules a return via `AttackReturnDelaySeconds` using a `FTimerHandle` and a weak pointer lambda.
   * **Ground Alignment**: Uses a vertical trace from `+10000.f` to `-10000.f` relative to the agent's current Z to find ground height, then adds capsule half-height clearance to prevent sinking.
3. **Blueprint & AI Interface**:
   * **DataTables**: `RulesDataTable` (general strategy) and `AttackRulesDataTable` (combat strategy).
   * **Wander Settings**: `bEnableWander`, `bBiasTowardEnemy`, `WanderMinSameDirectionRepeats`.
   * **Function**: `ChooseJsonActionRuleBased` is the primary entry point for AI tasks.
4. **Integration**: Attached as a component to `ARLAgent`. It provides raw JSON strings that are fed into `UInferenceComponent::ExecuteActionFromJSON`.
5. **Network/Replication**: The component logic is primarily executed on the authority (AI Controller side), while the resulting actions are dispatched via the agent's replicated action system.

---

## ARTSBTController

1. **Purpose**: A specialized AI Controller designed to orchestrate camera AI using Behavior Trees, supporting both direct possession and "orchestrator" modes.
2. **Logic & Algorithms (CPP Analysis)**:
   * **Service Watchdog**: Implements a safety mechanism where `NotifyBBServiceTick` updates `LastBBServiceTickTime`. If `Tick` detects a timeout (`BBServiceWatchdogTimeout`), it automatically enables `bEnableControllerBBUpdates` to prevent the BT from stalling if a Service stops ticking.
   * **Action Consumption**: `ConsumeSelectedActionJSON` implements a "read-and-clear" pattern on the Blackboard. It fetches the string from `SelectedActionJSONKey` and sets it to empty, ensuring the BT must produce a new decision for the next frame.
   * **Team Resolution**: Iterates through all `ARLAgent` actors in the world to find one matching its `OrchestratorTeamId` to gather `FGameStateData`.
3. **Blueprint & AI Interface**:
   * **AI Assets**: `StrategyBehaviorTree`, `SelectedActionJSONKey`.
   * **Update Logic**: `bUseTickForBBUpdates`, `BlackboardUpdateInterval`.
4. **Integration**: Manages the lifecycle of the `UBehaviorTreeComponent`. It acts as the bridge between the Blackboard's output (`SelectedActionJSON`) and the `ARLAgent`'s execution engine.
5. **Network/Replication**: Follows standard Unreal AI Controller replication. It typically runs on the Server.

---

## UInferenceComponent

1. **Purpose**: The central "Brain" component that toggles between ONNX-based Reinforcement Learning inference and Behavior Tree logic.
2. **Logic & Algorithms (CPP Analysis)**:
   * **NNE Integration**: Uses `UE::NNE::INNERuntimeCPU` to create a `RuntimeModel` from ONNX data. It performs synchronous inference via `ModelInstance->RunSync`.
   * **Tensor Binding**: Maps a flat `TArray<float>` (21 features) to the input tensor. The output is an "Argmax" over the `ActionSpace` (36 possible actions).
   * **Action Serialization**: `GetActionAsJSON` maps internal indices to structured JSON objects containing `type`, `input_value`, `alt`, `ctrl`, `action`, and `camera_state`.
   * **Multi-Action Support**: `ExecuteActionFromJSON` detects if the input string is a JSON Array (`[`) or Object (`{`) and iterates through entries to execute sequences of actions in a single frame.
3. **Blueprint & AI Interface**:
   * **Configuration**: `BrainMode` (RL vs BT), `QNetworkModelData` (ONNX asset).
   * **Events**: `PerformParsedAction` must be implemented in Blueprint to translate the parsed JSON into actual movement/input calls.
4. **Integration**: Attached to `ARLAgent`. It is the "Consumer" of decisions made by `ARTSBTController` or the RL model.
5. **Network/Replication**: Inference is local (usually Server-side for AI). The resulting `PerformParsedAction` calls are then replicated to clients if they involve visual state changes.

---

## UBTService\_PushGameStateToBB

1. **Purpose**: A Behavior Tree Service that synchronizes the complex world game state into Blackboard keys for decision-making tasks.
2. **Logic & Algorithms (CPP Analysis)**:
   * **Robust Team Resolution**: It attempts to resolve the `TeamId` by checking the Owner Controller, then a CVar (`r.RTSBT.ForcedTeamId`), then the Blackboard, and finally a world-wide fallback.
   * **Data Aggregation**: Calls `ARLAgent::GatherGameState` which iterates through all units and structures to calculate health sums, resource levels, and average group positions.
   * **Efficiency**: Uses `BlackboardComp->GetKeyID` to validate keys once, though the implementation currently uses `SafeSetBB` helpers to avoid crashes if keys are missing from the BB asset.
3. **Blueprint & AI Interface**:
   * **Key Mapping**: Large list of `FName` properties (`PrimaryResourceKey`, `MyUnitCountKey`, etc.) that must match the Blackboard asset.
   * **Interval**: Inherits standard BT Service `Interval` for polling frequency.
4. **Integration**: Sits at the root of a Behavior Tree. It effectively "pumps" data from the `ResourceGameState` and `ARLAgent` into the BT's memory.
5. **Network/Replication**: Runs on the authority owning the Behavior Tree.

---

## UBTT\_ChooseAction\_RuleBased

1. **Purpose**: A Behavior Tree Task that bridges the BT to the `URTSRuleBasedDeciderComponent` for high-level tactical decisions.
2. **Logic & Algorithms (CPP Analysis)**:
   * **State Reconstruction**: Reads dozens of keys from the Blackboard (Float, Int, Vector) to reconstruct an `FGameStateData` struct.
   * **Hybrid Execution**: Supports `bExecuteActionImmediately`. If true, it bypasses the Controller's dispatch logic and calls `Inference->ExecuteActionFromJSON` directly from the task.
   * **Pawn Resolution**: Attempts to find the `APawn` through the `AAIController`, the `BTComponent` owner, or an `AgentPawnKey` in the Blackboard.
3. **Blueprint & AI Interface**:
   * **Execution Controls**: `bExecuteActionImmediately`, `bAlsoWriteToBB`.
   * **Debug**: `bDebug` enables verbose logging of the `FGameStateData` snapshot used for the decision.
4. **Integration**: Leaf node in a Behavior Tree. Depends on `URTSRuleBasedDeciderComponent` being present on the agent pawn.
5. **Network/Replication**: Logic is Server-side; execution results in Server-side input changes that replicate via the standard Pawn/Actor systems.

---
