# GAS Module — RTS Unit Template C++ Reference

*C++ Reference · Chapter 15 of 39 GAS Module*

Source: https://wiki.teufel-engineering.com/rts-unit-template/reference/gas-module

## UAbilitySystemComponentBase

1. **Purpose**: Specialized Ability System Component for the RTS template, extending `UAbilitySystemComponent` to serve as the core component for units and players participating in the Gameplay Ability System.
2. **Implementation (CPP Analysis)**: Inherits all base functionality from `UAbilitySystemComponent`. It acts as the primary interface for granting `UGameplayAbilityBase` instances and managing the `UAttributeSetBase` or `UResourceAttributeSet` associated with the owner.
3. **Blueprint Interface**: Exposed via `UCLASS()`, allowing designers to add this component to Actor Blueprints.
4. **Component Architecture**: Standard Unreal Component setup; meant to be created as a default subobject in an Actor's constructor.
5. **Network/Replication**: Inherits robust replication for GameplayTags, GameplayEffects, and GameplayAbilities from the base GAS component.

## UGameplayAbilityBase

1. **Purpose**: An enhanced base class for RTS-specific abilities, incorporating economic costs, global/local ability gating, UI metadata, and Mass Entity synchronization.
2. **Implementation (CPP Analysis)**:
   * **Ability Gating**: Implements a static registry system (`GDisabledAbilityKeysByTeam`, `GForceEnabledAbilityKeysByOwner`, etc.) to enable/disable abilities globally by string keys. `CanActivateAbility` checks these registries in order: Owner Force > Owner Disable > Team Force > Asset bDisabled > Team Disable.
   * **Mass Sync**: In `ActivateAbility` and `EndAbility`, if `bRotateUnitsToMouse` is true, it manually updates `FTransformFragment` and `FMassAgentCharacteristicsFragment` to ensure the unit's visual representation in Mass matches its Gameplay rotation.
   * **Resource Logic**: Integrates `FBuildingCost` and handles refunds via `AResourceGameMode` if an ability is cancelled and `bRefundOnCancel` is true.
   * **Sound**: `PlayOwnerLocalSound` ensures sounds are played locally for the owning player while specifically filtering out AI agents (`ARLAgent`) to avoid ghost audio from automated units.
   * **Unit Upgrades**: `UpgradeUnits` uses a static map `GActiveUpgradesByTeam` to apply `UGameplayEffect` to current and future units matching specific `FGameplayTag` criteria.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `AbilityIcon`, `ConstructionCost`, `AbilityKey`, `AbilityInputID`, `bDisabled`, `bRotateUnitsToMouse`.
   * **UFUNCTIONS**: `PlayOwnerLocalSound`, `SpawnProjectileFromClass`, `SetAbilitiesEnabledForTeamByKey`, `UpgradeUnits`.
4. **Component Architecture**: Constructor initializes the `ToolTipText` based on name, cost, and hotkey.
5. **Network/Replication**: Leverages `ACustomControllerBase` RPCs to synchronize ability key states (Enabled/Disabled) between server and clients.

## UAttributeSetBase

1. **Purpose**: Manages the combat and movement statistics for RTS units, including health, shields, damage, speed, and various RPG-style attributes.
2. **Implementation (CPP Analysis)**:
   * **PostGameplayEffectExecute**: Implements custom damage handling logic. `EffectDamage` magnitude is applied first to `Shield`. If damage exceeds shield, the remainder is applied to `Health`.
   * **Threshold Notifications**: During damage or healing, it calculates health percentages and triggers `UnitBase->OnHealthThresholdCrossed` at 25% and 50% benchmarks.
   * **Clamping Logic**: `SetAttributeHealth` and `SetAttributeShield` ensure values stay within `[0, Max]` and manage unit state transitions (e.g., calling `DeadEffectsAndEvents` when health reaches zero).
   * **Visual Feedback**: Automatically calls `SpawnIndicator` to display damage (Red), healing (Green), or shield (Blue) numbers over the unit.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `Health`, `Shield`, `MaxHealth`, `AttackDamage`, `RunSpeed`, `Range`, `Armor`, `MagicResistance`.
   * **UFUNCTIONS**: `UpdateAttributes`, `SetAttributeHealth`, `SetAttributeShield`, plus individual attribute setters.
4. **Component Architecture**: Uses the `ATTRIBUTE_ACCESSORS` macro for standard GAS boilerplate.
5. **Network/Replication**: All attributes are replicated via `DOREPLIFETIME_CONDITION_NOTIFY` with `REPNOTIFY_Always`. `OnRep` functions use `GAMEPLAYATTRIBUTE_REPNOTIFY` to maintain client-side prediction and synchronization.

## UResourceAttributeSet

1. **Purpose**: Manages player-level economic data including resource quantities and worker allocation counts.
2. **Implementation (CPP Analysis)**: A specialized `UAttributeSet` that tracks six tiers of resources (Primary to Legendary) and corresponding worker counts. It relies on Gameplay Effects to modify these values during resource collection or unit/building construction.
3. **Blueprint Interface**:
   * **UPROPERTIES**: `PrimaryResource`, `SecondaryResource`, `TertiaryResource`, `RareResource`, `EpicResource`, `LegendaryResource`.
   * **UPROPERTIES**: `PrimaryWorkers`, `SecondaryWorkers`, `TertiaryWorkers`, `RareWorkers`, `EpicWorkers`, `LegendaryWorkers`.
4. **Component Architecture**: Uses `ATTRIBUTE_ACCESSORS` macro; typically added to the `PlayerState` or a global team manager Actor.
5. **Network/Replication**: Uses `REPNOTIFY_Always` for all attributes to ensure all clients on the same team see up-to-date economic status.

---
