# Characters/Camera — RTS Unit Template C++ Reference

*C++ Reference · Chapter 8 of 39 Characters/Camera*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/characters-camera

## ACameraBase

1. **Purpose**: Core base class for the RTS camera system, providing basic movement, zooming, rotation, and terrain-following capabilities for the player's viewpoint.
2. **Implementation (CPP Analysis)**:
   * **Movement**: `MoveInDirection` uses trigonometric functions (`FMath::Cos`/`FMath::Sin`) based on `SpringArmRotator.Yaw` to calculate world-space direction from local input. It includes terrain following via `LineTraceSingleByChannel` against `ECC_WorldStatic` to adjust Z-height and clamps position within `CameraPositionMin/Max`.
   * **Zooming**: `ZoomIn` and `ZoomOut` implement a velocity-based system using `ZoomAccelerationRate` and `ZoomDecelerationRate` to modify `SpringArm->TargetArmLength`.
   * **Rotation**: `RotateCamera` and `OrbitCamLeft` handle Yaw manipulation with interpolation and normalization to [0, 360). `IsCameraInAngle` checks alignment with predefined `CameraAngles`.
   * **Spatial Constraints**: `BeginPlay` automatically populates camera bounds from the first `ANavMeshBoundsVolume` found in the level if `UseNavBoundMinMax` is true.
3. **Blueprint Interface**:
   * **UPROPERTIES**: Configurable speeds (`CamSpeed`, `ZoomSpeed`), rotation limits (`SpringArmMin/MaxRotator`), and camera angles. Exposed component pointers for `SpringArm` and `CameraComp`.
   * **UFUNCTIONS**: `SetCameraState`, `JumpCamera`, `LockOnUnit`, and various Zoom/Rotate utilities are `BlueprintCallable`.
4. **Component Architecture**:
   * Constructor initializes a `UCapsuleComponent` (via `ACharacter`) as the physics root.
   * `CreateCameraComp` (called during initialization) sets up `USpringArmComponent` attached to the capsule, and `UCameraComponent` attached to the spring arm.
5. **Network/Replication**:
   * `BlockControls` is replicated via `DOREPLIFETIME`.
   * `SpringArm` is explicitly set to replicate (`SetIsReplicated(true)`).

## AExtendedCameraBase

1. **Purpose**: Extension of the base camera to handle complex UI management, RTS-specific input processing, and game state integration (Win/Lose conditions).
2. **Implementation (CPP Analysis)**:
   * **Input Mapping**: `SetupPlayerInputComponent` utilizes `UEnhancedInputComponentBase` to bind `FGameplayTag` identifiers to member functions.
   * **State Machine**: `SwitchControllerStateMachine` acts as a central dispatcher, routing raw input actions to specific logic (abilities, selection, camera modes) based on modifier keys (`IsCtrlPressed`, `AltIsPressed`).
   * **UI Logic**: `UpdateTabModeUI` manages visibility of `ResourceWidget`, `WinConditionWidget`, and `MapMenuWidget`. It applies post-process blur to the `CameraComp` when the menu is active by overriding Depth of Field settings.
   * **Event Handling**: `InitializeWinConditionDisplay` binds to `AWinLoseConfigActor` delegates (`OnWinConditionChanged`, `OnTagProgressUpdated`) to trigger UI feedback.
3. **Blueprint Interface**:
   * **UPROPERTIES**: Pointers to various UMG widgets (`TalentChooserWidget`, `UnitSelectorWidget`, etc.) and the `InputConfig` data asset.
   * **UFUNCTIONS**: Implementation of specialized input handlers (`Input_LeftClick_Pressed`, `Input_Tab_Pressed`) and UI update triggers.
4. **Component Architecture**: Inherits the `ACameraBase` hierarchy. Configures the capsule and mesh collision responses to ignore pawns while blocking world static geometry in the constructor.
5. **Network/Replication**:
   * `Client_UpdateWidgets` is a `Reliable Client` RPC used to synchronize widget pointers from the server to the local client.
   * Leverages base class `BlockControls` replication.

## AAdvancedCameraBase

1. **Purpose**: A specialized camera variant that supports an attached physical platform for spawning units or other gameplay actors.
2. **Implementation (CPP Analysis)**:
   * **Spawn Logic**: `CustomSpawnPlatform` uses `GetWorld()->SpawnActor` to instantiate an `AUnitSpawnPlatform` using a `TSubclassOf` reference.
   * **Attachment**: The spawned platform is attached to `CameraComp` using `KeepWorldTransform`. Its location is calculated dynamically relative to the camera's forward, right, and up vectors using `CustomPlatformOffset`.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `CustomPlatformOffset` (FVector), `CustomSpawnPlatformClass` (TSubclassOf), and a reference to the spawned `CustomAttachedPlatform`.
   * **UFUNCTIONS**: `CustomSpawnPlatform` is `BlueprintCallable` to allow manual re-triggering of the platform setup.
4. **Component Architecture**: Inherits from `AExtendedCameraBase`. It does not add new components in the constructor but manages the lifecycle of an external actor.
5. **Network/Replication**: Relies on the standard Actor attachment replication and base class replication features.

## ARLAgent

1. **Purpose**: A Reinforcement Learning (RL) enabled agent that provides an interface for external training scripts or internal AI behavior trees to control the camera and issue RTS commands.
2. **Implementation (CPP Analysis)**:
   * **Data Aggregation**: `GatherGameState` iterates through `GameMode->AllUnits`, calculating cumulative health, damage, and counts for friendly vs. enemy units, categorized by `FGameplayTag` (e.g., Ctrl1, Alt2).
   * **Action Processing**: `ReceiveRLAction` parses incoming JSON strings using `FJsonSerializer`. It maps JSON keys (action names, camera states) to native functions like `SwitchControllerStateMachine`, `PerformLeftClickAction`, or resource management calls.
   * **IO Management**: `UpdateGameState` periodically triggers state gathering. If `bEnableSharedMemoryIO` is true, it uses `FSharedMemoryManager` for high-speed IPC with external processes.
   * **Pathfinding Integration**: `PerformRightClickAction` and `RunUnitsAndSetWaypoints` interface with the controller to issue mass movement commands using grid-based offsets.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `InferenceComponent` (UInferenceComponent), `bIsTraining` flag, and `DeltaMovement` for discrete RL step sizes.
   * **UFUNCTIONS**: `ReceiveRLAction` for external control; `Server_PlayGame` for server-side inference.
4. **Component Architecture**: Includes a `UInferenceComponent` in the constructor for Behavior Tree and model inference integration.
5. **Network/Replication**:
   * `Server_RequestGameState`: Server RPC to pull data from the authoritative GameMode.
   * `Client_ReceiveGameState`: Client RPC to deliver processed data to the agent for RL consumption.
   * `Server_PlayGame`: Server RPC that encapsulates the "Observe-Decide-Act" loop.

---
