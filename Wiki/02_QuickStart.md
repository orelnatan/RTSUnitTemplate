# RTS Unit Template — QuickStart

Source: https://wiki.teufel-engineering.com/RTSUnitTemplate/QuickStart

**Version 6.8.19 · Unreal Engine 5.8 · Windows (Win64)**

Create your own RTS units: Mass-driven armies, buildings, workers, resources, abilities (GAS), fog of war, minimap and multiplayer. This page gets you from a fresh install to your first own unit. For details see the [Guide](https://wiki.teufel-engineering.com/rts-unit-template) and the [C++ Reference](https://wiki.teufel-engineering.com/rts-unit-template/reference).

* Gameplay preview: <https://youtu.be/FwVmgxJtab4>
* Questions & updates: [Discord](https://discord.gg/HM5f2zFazk) (channel `#tutorial_rts_unit_template`) or [info@teufel-engineering.com](mailto:info@teufel-engineering.com)
* Found a bug? A short mail with steps to reproduce helps a lot. Fixes go into the next update.

## 1. Install

1. Get the plugin from **Fab** and install it into your engine (**Fab → Library → Install to Engine 5.8**). It then lives in `<Engine>/Engine/Plugins/Marketplace/RTSUnitTemplate`.
   Alternatively copy the `RTSUnitTemplate` folder into your project's `Plugins/` folder.
2. Open your project, go to **Edit → Plugins**, search for **RTSUnitTemplate**, enable it and restart the editor.
3. The plugin enables what it needs by itself: **Enhanced Input, Gameplay Abilities, MassGameplay, MassAI, MassCrowd, ZoneGraph, ZoneGraphAnnotations, XRBase**.

> It works in Blueprint-only and in C++ projects. In a C++ project you can derive your own classes from all plugin classes (add `RTSUnitTemplate` to your `.Build.cs`).

## 2. What the plugin configures for you

Since 6.x the plugin ships its own config layer in `Plugins/RTSUnitTemplate/Config/`. Unreal applies it automatically, **you don't have to copy anything from older Discord posts anymore**:

| Plugin file | Does |
| --- | --- |
| `Engine.ini` | sets the **Asset Manager** to `AssetManagerBase` (needed for the input tags, without it no key works) and registers `RTSWorldCacheSubsystem` |
| `Mass.ini` | the complete **Mass processor setup**: engine movement/avoidance processors off, the plugin's own processors (UnitMovement, UnitMovingAvoidance, UnitSeparation, DynamicObstacleReg, replication, ...) on |
| `GameplayTags.ini` | all gameplay tags (`Cooldown.*`, `Character.*`, `KeyTag.*`, `Weapon.*`, ...) |
| `DefaultRTSUnitTemplate.ini` | CoreRedirects so content from older versions keeps loading |

> ⚠️ **`DefaultMass.ini` is required.** The plugin's own `Mass.ini` is *not* applied to your project: without a project `DefaultMass.ini` Unreal's built-in movement/avoidance processors stay active and **units do not move**. Copy `Plugins/RTSUnitTemplate/Config/ProjectTemplate/DefaultMass.ini` to `<YourProject>/Config/DefaultMass.ini`. If your project already has an older `DefaultMass.ini` (for example from an earlier Discord post), **replace** it, don't merge: old copies re-enable Unreal's `MassMovingAvoidanceProcessor` and can crash PIE about one second after the log line `ServerKick: Startup freeze released for all units` (access violation in `MassNavigation`). Replace it again after every plugin update.

## 3. Project settings you set yourself

Only a few settings must be in **your** project. Cleaned config templates (no credentials inside) ship with the plugin in the folder `Plugins/RTSUnitTemplate/Config/ProjectTemplate/` — `DefaultInput.ini`, `DefaultEngine.ini`, `DefaultGame.ini`, `DefaultMass.ini` and more.

| Setting | Where | Value |
| --- | --- | --- |
| Default Input Component Class | Project Settings → Input (`DefaultInput.ini`) | `EnhancedInputComponentBase` **(required)** |
| Default Player Input Class | Project Settings → Input | `EnhancedPlayerInput` |
| Default GameMode | Project Settings → Maps & Modes, or per map in World Settings | your GameMode BP (see step 5) |
| Navigation → Runtime Generation | Project Settings → Navigation Mesh | `Dynamic` (buildings cut the NavMesh when they spawn) |
| Online (optional) | `DefaultEngine.ini` | EOS block: enter **your own** Client/Product/Sandbox/Deployment IDs, or disable `OnlineSubsystemEOS` and use `DefaultPlatformService=Null` |

Restart the editor after changing the Asset Manager or the input classes.

## 4. Play the example maps

Open the Content Browser and enable **Settings → Show Plugin Content**. The example levels are in
`Plugins/RTSUnitTemplate Content/RTSUnitTemplate/Level/`:

| Map | Shows |
| --- | --- |
| **LevelSix** | main showcase (default map of the example project) |
| LevelOne | basic units, buildings, workers and resources |
| LevelFive / LevelFive\_RL | larger battle, AI player (RL agent variant) |
| LevelSeven, ReplicationTest | further features / multiplayer replication test |

Press **Play** (Listen Server for multiplayer tests).

> **You can move the camera but not select units?** Press **Tab** once. Hold/press **Tab** again to open the control widget with all key bindings.

### Controls

| Input | Action |
| --- | --- |
| Mouse at screen edge | move camera |
| Ctrl + Q / Ctrl + E | rotate camera left / right (also when locked to a unit) |
| Ctrl + W / Ctrl + S, mouse wheel | zoom in / out (Alt + wheel = zoom only, Ctrl + wheel = scroll abilities) |
| Ctrl + hold Space | fast zoom out |
| Ctrl + left click / Ctrl + Space + left click | move camera to mouse position |
| Left click / drag | select units |
| Right click | move selected units |
| Shift + right click | move through waypoints |
| A | toggle attack · A + left click: attack-move · A + left click on enemy: focus it |
| 1 - 6 | activate the unit's default abilities |
| Ctrl + 1-6, Alt + 1-6, F1 - F6 | unit groups (long press F-key = assign, short press = select) |
| Ctrl + G | lock camera on selected unit |
| Ctrl + T | third-person mode for the selected unit |
| R (with right click) | hold position (stops auto-mining for workers) |
| Tab | enable selection / open control widget |

All key bindings live in `Blueprints/Controls` (`IMC_Controls` + `ControlAsset`) and can be rebound at runtime.

## 5. Set up your own game (framework classes)

Create Blueprints from these parent classes (**Content Browser → right click → Blueprint Class → All Classes**), or duplicate the example BPs in `Blueprints/`:

| Your Blueprint | Parent class | Example BP |
| --- | --- | --- |
| GameMode | `AUpgradeGameMode` (→ AResourceGameMode → ARTSGameModeBase) | `GameModes/BP_GameModeBase_0` |
| GameState | `AUpgradeGameState` (use together with UpgradeGameMode) | – |
| PlayerController | `ACameraControllerBase` (most derived, has all functions) | `Controller/BP_CameraControllerBase` |
| Camera Pawn | `AExtendedCameraBase` (`AAdvancedCameraBase` only adds a spawn platform) | `Characters/Camera/BP_CameraBase` |
| HUD | `APathProviderHUD` | `Hud/BP_PathProviderHud_1` |
| PlayerStart | `APlayerStartBase` (Team Id, Is AI, default waypoint) | `PlayerStart/BP_PlayerStart` |

Set the GameMode as **GameMode Override** in each map's World Settings (or as project default). For AI opponents set `AIPlayerPawnClass` (ARLAgent) and `AIPlayerControllerClass` in the GameMode.

The camera pawn creates the UI: `BP_CameraBase_Menu` → BeginPlay → *Is Locally Controlled* → **Create Widget `BP_MainHUD`** → Add to Viewport. `BP_MainHUD` contains UnitWidgetSelector, Minimap, ResourceWidget, AbilityChooser, TalentChooser and ControlWidget.

## 6. Your first unit (MassAI)

1. Duplicate `Blueprints/Characters/BP_UnitBase` (melee) or `BP_UnitBaseRanged`, or create a Blueprint from `AUnitBase`.
   > ⚠️ **After duplicating a unit, reset the AttributeSet in the Details panel** (search "Attribute"). Otherwise the game crashes with this unit.
2. **Event BeginPlay → `Setup Mass on Unit`** (target: the unit's *Mass Actor Binding Component*). Buildings use `Setup Mass on Building`.
3. **Remove the AI Controller** (Pawn → AI Controller Class = None). MassAI units don't need one.
4. **Attributes:** *Default Attribute Effect* = a `GE_CharacterDefaults*` effect (health, shield, range, run speed, damage, projectile speed, ...). Copy one from `Blueprints/Attributes` and change the values.
5. **Mesh:** skeletal mesh + an Animation Blueprint from `UUnitBaseAnimInstance` (examples in `Blueprints/Animations`, see *Setup your Animations* in the wiki). For huge armies use ISM units (`BP_UnitBase_ISM`) and set **`bUseSkeletalMovement = false`**.
6. **Sight radius** is set on the *Mass Actor Binding Component*.
7. **Avoidance (optional):** BeginPlay → Setup Mass on Unit → Delay → `Set Unit Avoidance Enabled`. Overlapping units: tune `UnitSeparationProcessor`, `UnitMovingAvoidanceProcessor` and `DynamicObstacleRegProcessor` (Project Settings → Mass).

## 7. Spawn units

Units are spawned from **DataTables** with the row struct `FUnitSpawnParameter` (examples in `Blueprints/GameModes/SpawnData`). Important columns: `UnitBaseClass`, `UnitCount`, `TeamId`, `State` (Idle, PatrolRandom, ...), `WaypointTag`, `ShouldLoop` / `LoopTime`, `MaxUnitSpawnCount`, `Attributes`, `SpawnAsSquad`. Assign the table in your GameMode. Place `BP_PlayerStart` actors with a Team Id for every player.

## 8. Abilities & cooldowns (GAS)

* **Default Abilities** array on the unit = keys **1-6**. Attack and Offensive abilities are executed automatically by the AI.
* **Cooldown:** in the ability set *Cooldown Gameplay Effect Class* (e.g. `GE_Projectile_Cooldown`, Duration Policy *Has Duration*). In that GE add **Grant Tags to Target Actor** with a unique `Cooldown.*` tag.
* **Projectile speed:** for normal attacks it is the `ProjectileSpeed` attribute, for abilities it comes from the projectile class.
* **Animations per ability:** play Montages inside the ability via **Multicast** events so clients see them.
* **Area effects with MassAI:** use the `AreaDecal` component (`Server Activate Decal`) and enable *Add Effect Target Fragment* / *Add Gameplay Effect Fragment* in the details.

## 9. Buildings, workers & resources

* **Building:** derive from `BP_BuildingBase` (`ABuildingBase`), give it `GE_CharacterDefaults_Building` and abilities (e.g. `GA_BuildUnit` to produce units). The building AI controller (`BP_BuildingControllerBase`) can fire abilities automatically: *Auto Exe Abilitys Array*.
* **Build places:** `BP_WorkArea_BuildArea*` (Type = BuildArea, Building Class, Build Time, Construction Cost). Workers build the building on the closest WorkArea, and more workers build faster.
* **Resources:** `BP_WorkArea_ResourcePlace_*` / `BP_WorkResource_*`. Six resource types (Primary, Secondary, Tertiary, Rare, Epic, Legendary). Amount and CastTime are set on the WorkArea/WorkResource.
* **Stop auto-mining:** HoldPosition (right click + R) or the variable *AutoMining* on the worker.

## 10. Map size, fog & minimap

* **Fog** (`BP_FogActor`): `FogSize` is the side length **in meters** of a square centered on the world origin (0,0). Set it to your map size and keep the map centered. If you make it much larger, raise `FogTexSize` (default 256) so edges stay sharp.
* **Minimap** (`BP_MinimapActor`): adjust `Minimap Min/Max Bounds` and `Size` to the map.
* **Gather Controller Timer** (GameMode) must be **> 0**: when it fires, teams, cameras, HUD, minimap and fog are set up. 1-2 s for single player, 5-10 s for multiplayer.

## 11. Multiplayer & lobby

* Teams from a lobby: `UPlayerTeamSubsystem` → **Set Team for Player** (call it on the server, e.g. from your menu controller). The GameMode reads it when assigning PlayerStarts.
* Allied teams: **Set Teams Allied** (Team A, Team B, Allied = true).
* Test with *Play As Listen Server* and 2 players.

## 12. Troubleshooting

| Problem | Fix |
| --- | --- |
| Camera moves, units can't be selected | press **Tab** |
| No key does anything | Asset Manager must be `AssetManagerBase` and Input Component `EnhancedInputComponentBase`, then restart |
| Crash ~1 s after "Startup freeze released" | replace `Config/DefaultMass.ini` with the one from `Config/ProjectTemplate/` (see step 2) |
| Units don't move / walk through each other | `Config/DefaultMass.ini` missing or outdated: copy it from `Plugins/RTSUnitTemplate/Config/ProjectTemplate/` (see step 2). Then check that a NavMesh exists. |
| Duplicated unit crashes the game | reset the AttributeSet on the duplicated BP |
| No fog / minimap / team | Gather Controller Timer is 0. Set a value > 0 |
| Log: "No GameplayCueNotifyPaths were specified" | harmless; add your cue folders under `[/Script/GameplayAbilities.AbilitySystemGlobals]` in DefaultGame.ini |

More answers: the FAQ on [Discord](https://discord.gg/HM5f2zFazk) (`#tutorial_rts_unit_template`) and the full [Guide](https://wiki.teufel-engineering.com/rts-unit-template).
