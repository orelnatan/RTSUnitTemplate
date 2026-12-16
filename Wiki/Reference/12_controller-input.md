# Controller Input — RTS Unit Template C++ Reference

*C++ Reference · Chapter 12 of 39 Controller Input*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/controller-input

## FTaggedInputAction

1. **Purpose**: Data structure for mapping a Gameplay Tag to an Enhanced Input Action asset.
2. **Implementation (CPP Analysis)**: A `USTRUCT` that pairs a `UInputAction` pointer with a `FGameplayTag`. It serves as the primary data entry type for input configurations.
3. **Blueprint Interface**:
   * `InputAction`: `EditDefaultsOnly` pointer to a `UInputAction`.
   * `InputTag`: `EditDefaultsOnly` `FGameplayTag`.
4. **Component Architecture**: Standard reflection-enabled struct used within `UInputConfig`.
5. **Network/Replication**: Not replicated; used for local client-side input mapping.

## UInputConfig

1. **Purpose**: Data Asset that stores a collection of input-to-tag mappings.
2. **Implementation (CPP Analysis)**:
   * `FindInputActionForTag`: Logic involves a linear search through the `TaggedInputActions` array. It validates the pointer and compares tags, returning the first valid match.
3. **Blueprint Interface**:
   * `TaggedInputActions`: `TArray<FTaggedInputAction>` exposed for editor configuration.
4. **Component Architecture**: Inherits from `UDataAsset`, facilitating persistent, shared configuration across the project.
5. **Network/Replication**: None. Standard asset behavior.

## UAssetManagerBase

1. **Purpose**: Project-specific Asset Manager for handling initial system loading and global access.
2. **Implementation (CPP Analysis)**:
   * `Get()`: Provides static access to the manager via `static_cast` of the `UAssetManager` singleton.
   * `StartInitialLoading()`: Overrides the engine lifecycle to trigger `FGameplayTags::InitializeNativeTags()`, ensuring tags are ready before other objects initialize.
3. **Blueprint Interface**: Default Unreal Asset Manager interface.
4. **Component Architecture**: Singleton pattern inheriting from `UAssetManager`.
5. **Network/Replication**: None. Handles local application lifecycle and asset indexing.

## FGameplayTags

1. **Purpose**: Centralized registry for native Gameplay Tags associated with input events.
2. **Implementation (CPP Analysis)**:
   * `InitializeNativeTags()`: Interacts with `UGameplayTagsManager` to register all hardcoded tags.
   * `AddAllTags()`: Defines the logic for registering specific tags for clicks, modifiers (Ctrl, Alt, Shift), movement (WASDQE), actions (R, F, C, G, T, P, O), and UI (Esc, F1-F6).
   * `AddTag()`: Internal helper using `UGameplayTagsManager::AddNativeGameplayTag` to create tags with a "(Native)" comment prefix.
3. **Blueprint Interface**: Exposes various `FGameplayTag` members for C++ access (e.g., `InputTag_LeftClick_Pressed`).
4. **Component Architecture**: Static singleton instance `GameplayTags` initialized at engine startup.
5. **Network/Replication**: Native tags are consistent across server and client as they are defined in code.

## UEnhancedInputComponentBase

1. **Purpose**: Specialized Input Component that allows binding functions to input actions via Gameplay Tags rather than direct asset references.
2. **Implementation (CPP Analysis)**:
   * `BindActionByTag`: A template function that accepts a `UInputConfig` and a `FGameplayTag`. It looks up the associated `UInputAction` and performs a standard `BindAction`.
   * Supports passing a `CamState` integer to the bound function, allowing for state-dependent input processing.
3. **Blueprint Interface**: Inherits functionality from `UEnhancedInputComponent`.
4. **Component Architecture**: Extension of the Enhanced Input system designed for decoupled input management.
5. **Network/Replication**: Local component; processes hardware input on the client. Resulting actions must be communicated to the server via external RPCs if state changes are required.

---
