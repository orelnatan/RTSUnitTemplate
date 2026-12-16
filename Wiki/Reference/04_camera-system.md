# Camera System — RTS Unit Template C++ Reference

*C++ Reference · Chapter 4 of 39 Camera System*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/camera-system

This document provides a technical overview of the camera classes within the RTS Unit Template, detailing their movement logic, input handling, and architectural design.

---

## ACameraBase

1. **Purpose**: The foundational camera pawn responsible for core movement (WASD, edge scrolling), smooth zooming, boundary clamping, and terrain-following logic.
2. **Implementation (CPP Analysis)**:
   * **Movement**: `MoveInDirection` calculates a world-space direction vector by rotating the input direction with the `SpringArmRotator.Yaw`. It uses `FMath::Cos` and `FMath::Sin` to transform local coordinates into world coordinates.
   * **Terrain Following**: Within `MoveInDirection`, it performs a `LineTraceSingleByChannel` vertically to detect `ALandscape` actors, adjusting the pawn's Z-height to maintain a minimum clearance.
   * **Boundary Clamping**: Movement is restricted by `CameraPositionMin` and `CameraPositionMax`. If `UseNavBoundMinMax` is true, these are automatically initialized in `BeginPlay` by iterating through `ANavMeshBoundsVolume` actors using `TActorIterator`.
   * **Smooth Zooming**: `ZoomIn` and `ZoomOut` manipulate `CurrentCamSpeed.Z` using `ZoomAccelerationRate` and `ZoomDecelerationRate`. This speed is then applied to the `SpringArm->TargetArmLength` every update to provide a non-linear, weighted zoom feel.
3. **Blueprint Interface**:
   * **Movement Parameters**: `CamSpeed`, `EdgeScrollCamSpeed`, `AccelerationRate`, `DecelerationRate`.
   * **Zoom Constraints**: `ZoomSpeed`, `SpringArmMinRotator` (Max Tilt), `SpringArmMaxRotator` (Min Tilt).
   * **Limits**: `CameraPositionMin/Max` (FVector2D), `UseNavBoundMinMax` (bool).
4. **Component Architecture**:
   * **USpringArmComponent**: The "boom" for the camera. Initialized with `bDoCollisionTest = false` to prevent the camera from snapping when passing over units.
   * **UCameraComponent**: Attached to the Spring Arm, providing the actual viewport.
5. **Network/Replication**:
   * `BlockControls` is replicated to allow servers to freeze player input during cutscenes or loading.
   * `SpringArm` is explicitly set to replicate (`SetIsReplicated(true)`) to ensure consistent boom lengths across clients.

---

## AExtendedCameraBase

1. **Purpose**: Extends the base camera with high-level RTS features, including complex UI widget management (Abilities, Talents, Resources) and a state-driven input system.
2. **Implementation (CPP Analysis)**:
   * **Input State Machine**: `SwitchControllerStateMachine` acts as a central dispatcher for Enhanced Input. It uses bit-flags or state IDs to trigger complex behaviors like unit selection by tag, ability execution, or camera rotations, accounting for `IsCtrlPressed` and `AltIsPressed` modifiers.
   * **UI Flow**: `Input_Tab_Pressed` cycles through `TabMode` (Resources -> Controls -> Win Conditions). It calls `UpdateTabModeUI` which toggles `ESlateVisibility` for various widgets.
   * **Viewport Effects**: `UpdateViewportBlur` dynamically modifies `PostProcessSettings` on the `CameraComp`. It overrides `DepthOfFieldFocalDistance` and `DepthOfFieldFstop` to create a heavy blur when the UI menu is open.
   * **Ability Integration**: `ExecuteOnAbilityInputDetected` bridges the camera input to the `ACameraControllerBase`, triggering mass ability activations on selected units.
3. **Blueprint Interface**:
   * **Widgets**: `Minimap`, `ResourceWidget`, `TalentChooserWidget`, `AbilityChooserWidget`, `MapMenuWidget`.
   * **Configuration**: `TagTime` (Time held to assign a control group), `AutoAdjustTalentChooserPosition`.
4. **Component Architecture**: Inherits from `ACameraBase`. It primarily manages the lifecycle and event-binding of several `UUserWidget` subclasses.
5. **Network/Replication**:
   * `Client_UpdateWidgets`: A Reliable Client RPC used to initialize widget references on the client side from the server's authoritative state.
   * Replicates team-based data to update the `WinConditionWidget` correctly.

---

## AAdvancedCameraBase

1. **Purpose**: A specialized camera used for maps or scenarios where a physical platform (e.g., a "Command Deck") needs to follow the camera view.
2. **Implementation (CPP Analysis)**:
   * **Platform Attachment**: `CustomSpawnPlatform` calculates a world-space location using the camera's `GetForwardVector`, `GetRightVector`, and `GetUpVector` multiplied by `CustomPlatformOffset`.
   * **Lifecycle**: Spawns an `AUnitSpawnPlatform` using `SpawnActor` and immediately calls `AttachToComponent(CameraComp, FAttachmentTransformRules::KeepWorldTransform)`. This ensures the platform perfectly tracks camera translation and rotation.
3. **Blueprint Interface**:
   * **Platform Settings**: `CustomSpawnPlatformClass` (TSubclassOf), `CustomPlatformOffset` (FVector).
   * **Reference**: `CustomAttachedPlatform` (BlueprintReadOnly).
4. **Component Architecture**: Inherits from `AExtendedCameraBase`. It does not add new internal components but manages an external Actor attachment.
5. **Network/Replication**: Inherits replication from parents; the platform itself manages its own replication.

---

## ARLAgent

1. **Purpose**: A Reinforcement Learning (RL) specialized camera agent. It serves as the interface between the Unreal simulation and an external training process or internal AI model.
2. **Implementation (CPP Analysis)**:
   * **Data Serialization**: `CreateGameStateJSON` uses `FString::Printf` to manually construct a JSON representation of the `FGameStateData`. This includes unit counts, health sums, average positions, and resource levels.
   * **Inter-Process Communication**: `AgentInitialization` creates an `FSharedMemoryManager` mapped to a TeamID-specific memory segment. This is used for low-latency data exchange with external Python/C++ RL trainers.
   * **Action Execution**: `ReceiveRLAction` parses incoming JSON actions using `TJsonReader`. It maps action strings (e.g., "move\_camera", "left\_click") to existing pawn and controller functions.
   * **Game State Gathering**: `GatherGameState` iterates through `GameMode->AllUnits`, aggregating `AttributeSet` data and calculating the `AverageFriendlyPosition` and `AverageEnemyPosition`.
3. **Blueprint Interface**:
   * **Training Config**: `bIsTraining` (Toggles state requests), `bEnableSharedMemoryIO` (Toggles external IPC).
   * **Movement Scale**: `DeltaMovement` (Fixed distance per discrete RL action).
   * **Debug**: `bDebug` (Enables verbose logging of agent decisions).
4. **Component Architecture**:
   * **UInferenceComponent**: An internal component used to load and run models (like ONNX or internal logic) to choose actions when not using shared memory.
5. **Network/Replication**:
   * `Server_RequestGameState` / `Client_ReceiveGameState`: Reliable RPCs used to fetch authority-side game data and deliver it to the client-side RL agent.

---
