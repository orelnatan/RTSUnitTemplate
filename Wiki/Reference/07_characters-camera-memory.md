# Characters/Camera/Memory — RTS Unit Template C++ Reference

*C++ Reference · Chapter 7 of 39 Characters/Camera/Memory*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/characters-camera-memory

## SharedData

1. **Purpose**: Defines the fixed-size binary layout for the shared memory region used for Inter-Process Communication (IPC).
2. **Implementation (CPP Analysis)**:
   * A Plain Old Data (POD) structure designed for memory mapping.
   * Uses `TCHAR` arrays of size 1024 for `GameState` and `Action` to support Unreal's string format (UTF-16 on Windows).
   * Contains `bool` flags (`bNewGameStateAvailable`, `bNewActionAvailable`) used as primitive synchronization primitives between processes.
3. **Blueprint Interface**: N/A. This is a raw C++ struct.
4. **Component Architecture**: Data structure mapped directly to a file-backed memory region.
5. **Network/Replication**: None. Local system IPC only.

## FSharedMemoryManager

1. **Purpose**: Manages the lifecycle of Windows named shared memory and provides an API for writing game state and reading actions.
2. **Implementation (CPP Analysis)**:
   * **Constructor**: Prepends `Global\` to the mapping name for session-wide visibility. Invokes `CreateFileMapping` with `INVALID_HANDLE_VALUE` (paging file) and `MapViewOfFile` to get a pointer to the `SharedData` struct.
   * **Destructor**: Performs resource cleanup using `UnmapViewOfFile` and `CloseHandle` to release OS handles.
   * **WriteGameState**:
     + Takes an `FString` JSON representation.
     + Calculates copy size using `FMath::Min(StringLength, BufferSizeInChars - 1) * sizeof(TCHAR)`.
     + Uses `FMemory::Memcpy` to move data into the mapped region.
     + Manually null-terminates the buffer at `SharedDataPtr->GameState[BytesToCopy / sizeof(TCHAR)]`.
     + Sets `bNewGameStateAvailable = true`.
   * **ReadAction**:
     + Polls `bNewActionAvailable`.
     + If true, converts the `TCHAR` buffer `SharedDataPtr->Action` into an `FString`.
     + Resets the `bNewActionAvailable` flag to false.
3. **Blueprint Interface**: None. This is a pure C++ manager class.
4. **Component Architecture**: Standalone C++ class. It encapsulates raw Windows API handles (`HANDLE`) and a pointer to the shared memory region (`SharedDataPtr`).
5. **Network/Replication**: None. This mechanism operates outside of the Unreal Engine networking stack, specifically for communication with external local processes.

---

## FRLAction

1. **Purpose**: Encapsulates a discrete control command within the Reinforcement Learning action space, optimized for JSON serialization and transfer to the agent's control logic.
2. **Implementation (CPP Analysis)**:
   * Provides a specialized constructor for stack-allocation during the initialization of the action space.
   * The struct is designed to map directly to the `ARLAgent`'s input processing, utilizing primitive types that mirror JSON fields.
3. **Blueprint Interface**:
   * `UPROPERTY` fields: `Type` (Control type), `InputValue` (Analog weight), `bAlt`/`bCtrl` (Mod keys), `Action` (Action identifier), `CameraState` (Target index).
4. **Component Architecture**: Defined as a `USTRUCT(BlueprintType)` used as the element type for the `ActionSpace` array in `UInferenceComponent`.
5. **Network/Replication**: No internal replication; state is handled via local execution or higher-level JSON serialization.

## FGameStateData

1. **Purpose**: Provides a standardized snapshot of the world state, encompassing unit metrics, resources, and spatial data for inference.
2. **Implementation (CPP Analysis)**:
   * Acts as a data-heavy container used to feed the 21-feature vector for the ONNX model and 40+ keys for the Blackboard.
   * Includes unit counts per tag (Alt1-6, Ctrl1-6, CtrlQ/W/E/R) to support strategic decision-making in the Behavior Tree.
3. **Blueprint Interface**:
   * Fully exposed via `BlueprintReadWrite` across multiple categories: Unit counts, health/damage metrics, FVector spatial data, resource counts, and resource caps.
4. **Component Architecture**: `USTRUCT(BlueprintType)` used as the primary input interface for all decision-making methods.
5. **Network/Replication**: Pure data structure; replication is handled at the Actor level before the struct is populated.

## UInferenceComponent

1. **Purpose**: Orchestrates AI decision-making by routing game state data through either a Reinforcement Learning model (via NNE) or a traditional Behavior Tree.
2. **Implementation (CPP Analysis)**:
   * **NNE Lifecycle**: `BeginPlay` retrieves the `NNERuntimeORTCpu` CPU runtime. It initializes a `TSharedPtr<IModelCPU>` and creates a `IModelInstanceCPU`. `SetInputTensorShapes` is used to define a 1x21 input tensor.
   * **State Flattening**: `ConvertStateToArray` performs manual serialization of `FGameStateData` into a `TArray<float>`, maintaining strict ordinal alignment with the trained model's input layer.
   * **Sync Inference**: `GetActionFromRLModel` utilizes `FTensorBindingCPU` to bind raw pointer data from the converted array and the output Q-value buffer. It executes `RunSync` and implements an Argmax algorithm to derive the optimal `ActionIndex`.
   * **BT Execution**: `ChooseJsonAction` implements brain routing. For BT mode, it manually triggers `BehaviorTreeComp->TickComponent` after refreshing the Blackboard via `UpdateBlackboard`. It retrieves the result from the `SelectedActionJSON` Blackboard key.
   * **JSON Dispatch**: `ExecuteActionFromJSON` parses input via `TJsonReader` and `FJsonSerializer`. It handles both single objects and `TArray<TSharedPtr<FJsonValue>>` (bulk actions), forwarding them to the `ARLAgent::ReceiveRLAction`.
3. **Blueprint Interface**:
   * `UPROPERTIES`: `BrainMode` (EBrainMode), `StrategyBehaviorTree` (UBehaviorTree\*), `QNetworkModelData` (UNNEModelData\*).
   * `UFUNCTIONS`: `ChooseAction`, `ChooseJsonAction`, `ExecuteActionFromJSON`, `PushBlackboardFromGameState`, `GetActionAsJSON`.
   * `Events`: `PerformParsedAction` provides a hook for Blueprint-side logic execution.
4. **Component Architecture**:
   * Disables ticking (`bCanEverTick = false`) as inference is event-driven (timer or request-based).
   * `InitializeActionSpace` populates the 36-index action map corresponding to the model's output neurons.
5. **Network/Replication**: Local component execution; not marked for replication. Assumes execution on the authority or autonomous proxy.

---
