# Animations Module — RTS Unit Template C++ Reference

*C++ Reference · Chapter 2 of 39 Animations Module*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/animations-module

## FUnitAnimData

1. **Purpose**: Defines a data structure for animation configuration rows within a Data Table, mapping unit states to specific animation parameters.
2. **Implementation (CPP Analysis)**: Inherits from `FTableRowBase` for Unreal Engine DataTable compatibility. It stores `UnitData::EState` as a lookup key and provides target values for blend spaces (`BlendPoint_1`, `BlendPoint_2`), interpolation speeds (`TransitionRate_1`, `TransitionRate_2`), and precision thresholds (`Resolution_1`, `Resolution_2`). It also associates a `USoundBase` asset with the state.
3. **Blueprint Interface**: All members are exposed via `UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = RTSUnitTemplate)`, allowing designers to define animation behavior in the Editor's DataTable spreadsheet.
4. **Component Architecture**: Uses `GENERATED_BODY()` macro. No specialized constructor logic is present as it is a data-only structure.
5. **Network/Replication**: Not directly replicated. This struct is used to populate `UUnitBaseAnimInstance` properties which are themselves replicated.

## UUnitBaseAnimInstance

1. **Purpose**: The core Animation Instance class responsible for driving character animations based on the `AUnitBase` state, handling smooth parameter transitions, and state-triggered audio.
2. **Implementation (CPP Analysis)**:
   * `NativeUpdateAnimation`: Polls the `AUnitBase` owner to synchronize `CharAnimState`. It manages a `SoundTimer` to trigger `UGameplayStatics::PlaySoundAtLocation` exactly once when entering a state (if a sound is defined). It performs manual linear interpolation for `CurrentBlendPoint_1` and `CurrentBlendPoint_2`: if the absolute difference between the current and target value is within the `Resolution` threshold, it snaps to the target; otherwise, it moves by `TransitionRate_1` / `TransitionRate_2` (thresholds `Resolution_1` / `Resolution_2`).
   * `SetBlendPoints`: Iterates through the `AnimDataTable` to find a matching state row. It includes specialized logic for `ASpeakingUnit`, checking the `SpeechBubble` animation time to determine if it should use speech-specific blend points or revert to the default state data.
3. **Blueprint Interface**:
   * `UPROPERTY` members like `CharAnimState`, `CurrentBlendPoint_1`, and `CurrentBlendPoint_2` are available for access within Animation Blueprints (AnimBP).
   * `SetBlendPoints` is a `BlueprintCallable` function allowing manual updates to the animation targets.
   * `AnimDataTable` is a configurable `UDataTable` reference for defining the unit's animation profile.
4. **Component Architecture**: The constructor initializes `CharAnimState` to `UnitData::Idle`. It overrides `NativeInitializeAnimation` and `NativeUpdateAnimation`.
5. **Network/Replication**: `GetLifetimeReplicatedProps` only replicates `AnimDataTable`. Animation state is derived locally on each machine from the unit (whose state comes through Mass replication); blend values are not replicated.

---

## UStoryBlueprintLibrary

1. **Purpose**:
   A static Blueprint Function Library acting as the primary entry point for the Story System. It facilitates the creation and queuing of story-driven UI elements (widgets) by interfacing with the `UStoryTriggerQueueSubsystem`.
2. **Implementation (CPP Analysis)**:

* **Subsystem Interaction**: All functions retrieve the `UStoryTriggerQueueSubsystem` from the `UGameInstance` via `WorldContextObject->GetWorld()->GetGameInstance()`.
* **Data Encapsulation**: Functions convert individual parameters or `DataTable` row data into a `FStoryQueueItem` struct before passing it to the subsystem's `EnqueueStory` method.
* **EnqueueStory**: Handles hard-referenced assets (`UTexture2D*`, `UMaterialInterface*`).
* **EnqueueStorySoft**: Handles soft-referenced assets (`TSoftObjectPtr`), reducing immediate memory pressure and cook-time dependencies.
* **EnqueueFromDataTableRow**: Uses `Table->FindRow<FStoryWidgetTable>` to pull structured data from a `UDataTable`. Implements a random selection fallback using `FMath::RandRange` on `Table->GetRowNames()` if the provided `RowName` is empty and `bRandomIfNone` is enabled.

3. **Blueprint Interface**:

* `EnqueueStory`: `UFUNCTION(BlueprintCallable, Category="Story")`. Takes hard references to UI assets, text, and sound.
* `EnqueueStorySoft`: `UFUNCTION(BlueprintCallable, Category="Story")`. Optimized version using soft pointers for assets.
* `EnqueueFromDataTableRow`: `UFUNCTION(BlueprintCallable, Category="Story")`. Integrates with the Unreal Engine DataTable system for data-driven storytelling.
* All functions utilize `meta=(WorldContext="WorldContextObject")` to automatically resolve the calling context.

4. **Component Architecture**:
   Inherits from `UBlueprintFunctionLibrary`. It is a stateless utility class and does not utilize a constructor for component initialization or scene attachment.
5. **Network/Replication**:
   Functions are executed locally. Since it interacts with `UGameInstanceSubsystem`, the effects (UI widgets) are inherently client-side. There is no internal RPC or property replication logic; network synchronization of story triggers must be handled at the Actor/GameState level before calling these functions.

---
