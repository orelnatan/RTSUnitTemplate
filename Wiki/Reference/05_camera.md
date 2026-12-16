# Camera — RTS Unit Template C++ Reference

*C++ Reference · Chapter 5 of 39 Camera*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/camera

This document provides a technical deep-dive into the RTS Camera system, covering the hierarchy from base functionality to RL-integrated agents.

---

## ACameraBase

1. **Purpose**: Acts as the foundation for the RTS camera system, providing core movement (panning), zooming, rotation, and coordinate-space boundary clamping.
2. **Implementation (CPP Analysis)**:
   * **Movement**: `MoveInDirection` calculates world direction by rotating input vectors against the `SpringArm` yaw using Sine/Cosine. It includes a line trace to adjust Z-height against `ALandscape` and clamps the final position within `CameraPositionMin/Max`.
   * **Zooming**: `ZoomIn` and `ZoomOut` use acceleration/deceleration logic to modify `SpringArm->TargetArmLength`.
   * **Rotation**: `RotateCamera` and `OrbitCamLeft` handle Yaw adjustments. `RotateCamera` uses a `RotationIncreaser` for smooth transitions and normalizes Yaw to a [0, 360) range.
   * **Boundaries**: In `BeginPlay`, if `UseNavBoundMinMax` is true, it iterates through `ANavMeshBoundsVolume` actors to automatically calculate camera movement limits.
3. **Blueprint Interface**:
   * **Properties**: `CamSpeed`, `ZoomSpeed`, `AccelerationRate`, `CameraPositionMin/Max`, `UseNavBoundMinMax`, `CameraState` (TEnumAsByte).
   * **Functions**: `SetCameraState`, `JumpCamera` (teleport to hit location), `LockOnUnit`.
4. **Component Architecture**:
   * `USpringArmComponent`: Handles the distance and rotation of the camera relative to the pawn root.
   * `UCameraComponent`: Attached to the SpringArm for the actual view rendering.
   * `UCapsuleComponent`: Inherited from ACharacter, used for basic collision and as an attachment parent.
5. **Network/Replication**:
   * `BlockControls`: Replicated boolean to disable input.
   * `SpringArm`: Set to replicate to ensure camera distance/rotation consistency across clients if needed.
   * Uses `GetLifetimeReplicatedProps` for state synchronization.

---

## AExtendedCameraBase

1. **Purpose**: Extends the base camera with UI management, specialized input handling via Enhanced Input, and a state-machine approach to controller interaction.
2. **Implementation (CPP Analysis)**:
   * **State Management**: `SwitchControllerStateMachine` is a massive dispatcher that translates input IDs into specific logic (e.g., camera moves, ability triggers, selection) based on modifier keys (Ctrl/Alt).
   * **UI Logic**: `UpdateTabModeUI` cycles through `TabMode` (Resources, Controls, Win Conditions) and manages widget visibility and `CameraComp` post-process blur settings for a "focus" effect.
   * **Win Conditions**: Binds to `AWinLoseConfigActor` delegates (`OnWinConditionChanged`, `OnTagProgressUpdated`) to dynamically show/hide the `WinConditionWidget`.
3. **Blueprint Interface**:
   * **Properties**: References to various UUserWidgets (`ResourceWidget`, `TalentChooserWidget`, `MapMenuWidget`, etc.), `TagTime` (hold duration for F-key tagging).
   * **Functions**: `UpdateTabModeUI`, `ExecuteOnAbilityInputDetected`, `InitializeWinConditionDisplay`.
4. **Component Architecture**:
   * Adds `LoadingWidgetComp` (UWidgetComponent) for in-world 3D UI display.
   * Inherits `SpringArm` and `CameraComp` from `ACameraBase`.
5. **Network/Replication**:
   * `Client_UpdateWidgets`: A Client-only Reliable RPC to synchronize widget references from the server to the local client.
   * Disables movement replication in constructor (`SetReplicatingMovement(false)`) as RTS cameras are typically locally controlled with server-side validation of actions rather than position.

---

## AAdvancedCameraBase

1. **Purpose**: Provides specialized functionality for spawning and attaching a unit spawn platform that follows the camera's movement and rotation.
2. **Implementation (CPP Analysis)**:
   * **Spawn Logic**: `CustomSpawnPlatform` uses `FActorSpawnParameters` with `AlwaysSpawn`. It calculates a world-space location using the camera's local axes: `ForwardVector * X + RightVector * Y + UpVector * Z`.
   * **Attachment**: Once spawned, the platform is attached to `CameraComp` using `FAttachmentTransformRules::KeepWorldTransform`.
   * **Initialization**: Calls the spawn logic immediately in `BeginPlay`.
3. **Blueprint Interface**:
   * **Properties**: `CustomPlatformOffset` (FVector), `CustomSpawnPlatformClass` (TSubclassOf), `CustomAttachedPlatform` (Reference).
   * **Functions**: `CustomSpawnPlatform` (BlueprintCallable).
4. **Component Architecture**: Inherits from `AExtendedCameraBase`. No additional internal components beyond the external actor attachment.
5. **Network/Replication**: Inherits base replication. The spawned platform actor typically handles its own replication if configured in its class.

---

## ARLAgent

1. **Purpose**: A specialized camera pawn designed for Reinforcement Learning, capable of gathering game state and executing actions via Shared Memory or an Inference Component.
2. **Implementation (CPP Analysis)**:
   * **Data Gathering**: `GatherGameState` iterates through all units in `AUpgradeGameMode`, aggregating counts, health, damage, and positions for both friendly and enemy teams, including per-tag unit counts.
   * **RL Loop**: `UpdateGameState` (timer-driven) triggers server RPCs. `Client_ReceiveGameState` writes JSON data to shared memory via `FSharedMemoryManager`. `CheckForNewActions` reads actions back from memory.
   * **Action Execution**: `ReceiveRLAction` parses JSON strings into commands like `move_camera`, `left_click`, `right_click`, and `resource_management`. It implements custom boundary logic using actors tagged `RLAgentCameraBounds`.
3. **Blueprint Interface**:
   * **Properties**: `bIsTraining`, `bEnableSharedMemoryIO`, `DeltaMovement`, `FallbackBounceDelta`.
   * **Functions**: `ReceiveRLAction`, `AgentInitialization`.
4. **Component Architecture**:
   * `UInferenceComponent`: Subobject used for local decision making when Shared Memory IO is disabled.
5. **Network/Replication**:
   * `Server_PlayGame` / `Server_RequestGameState`: Server RPCs to aggregate state and process model decisions on the authority side.
   * `Client_ReceiveGameState`: Client RPC to pipe server-side state to the RL process.

---
