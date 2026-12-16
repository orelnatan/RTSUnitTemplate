# RTS Unit Template — Guide

Source: https://wiki.teufel-engineering.com/rts-unit-template

## Create your own RTS Units !

* CTRL + E -- Rotate Cam Right (works also when Cam is locked to Unit )
* CTRL + Q - Rotate Cam Left (works also when Cam is locked to Unit )
* CTRL + Left Mouse Click -- Move Cam to Mouse Position
* CTRL + W -- Zoom Cam In
* CTRL + S -- Zoom Cam Out
* CTRL + HOLD SPACE -- Fast Zoom Out to Position
* CTRL + SPACE + Left Mouse - Move Cam to Mouse Position
* Mouse to Screen Edges -- Move Cam to Mouse Position
* Right Click when Unit Selected -- Move Unit
* Shift + Right Click when Char. Sel. -- Move Unit through Waypoints
* CTRL + G when Unit Selected -- Lock Unit on Character
* CTRL + T when Unit Selected -- Switch to Third Person Mode
* Press A when Character Selected - toggle Attack
* Press A + Left Click when Character Selected - Move to Position and Attack
* Press A + Left Click on Enemy - Focus this Enemy
* HOLD TAB -- Show Control-Widget

Gameplay Preview: <https://youtu.be/FwVmgxJtab4>

For Questions you can write to [info@teufel-engineering.com](mailto:info@teufel-engineering.com) or Join my Discord: <https://discord.gg/HM5f2zFazk>
If you find any Issues or Bugs i appreciate your Mail.
I will fix any Bugs as soon as i can and update the Product.

## Download the Plugin

All plugins are on **Fab** (which replaced the Unreal Engine Marketplace):
<https://www.fab.com/sellers/Silvan%20Teufel>

Three products share this code base. Pick **one** — they carry the same plugin and module names,
so installing two of them side by side makes them clash at load time:

| Product | Contains |
| --- | --- |
| *RTS/RPG Unit Template* | the unit engine on its own |
| *RTSUnitTemplate with WeaponModule* | unit engine **+** weapon system, one self-contained plugin |
| *MassMassShooter* | unit engine **+** weapon system **+** multiplayer shooter layer |

After buying, the plugin lands in your engine folder, for example:
`C:\Program Files\Epic Games\UE_5.8\Engine\Plugins\Marketplace\RTSUnitTemplate`

You can also copy it into your project instead, under `YourProject\Plugins\`. That is the better
place if you intend to change the source.

If you can find this folder in your enginge plugins folder the download was successful.
If the plugin is in another folder, you should copy it here.

## Install the Plugin

Open Unreal Editor. Click Edit -> Plugins to open the plugin window.
Search for RTSUnitTemplate and put a check mark at it.

## Import Settings

The plugin ships ready-made project settings in `Plugins\RTSUnitTemplate\Config\ProjectTemplate\` (see the `README.md` there). They are **not** applied automatically:

* **Required:** copy `DefaultMass.ini` to `<YourProject>\Config\DefaultMass.ini` (replace an older copy, do not merge). Without it Unreal's built-in Mass movement/avoidance processors stay active and RTS units do not move. Replace it again after every plugin update.
* **Required:** take `DefaultPlayerInputClass=EnhancedPlayerInput` and `DefaultInputComponentClass=/Script/RTSUnitTemplate.EnhancedInputComponentBase` from `DefaultInput.ini`.
* Optional: `DefaultEngine.ini` (example maps, NavMesh `RuntimeGeneration=Dynamic` for buildings, replication CVars, EOS block), `DefaultGame.ini` (replicated Mass fragments) and the other files in that folder.

The plugin's own `Config\Engine.ini` and `GameplayTags.ini` are applied automatically (Asset Manager class and all gameplay tags). Further settings live under *Project Settings → Plugins → RTS Unit Template* (`URTSUnitTemplateSettings`). Check the Discord for news.

## Enhanced Keyboard Settings

For using Enhanced Keyboard Settings the Plugin (Enhanced Input) has to be activated as well (from Unreal Engine).

You can Change Inputs at: All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Blueprints\Controls (e.g. `IMC_Controls`)

For GameplayTags the Asset Manager Class must be `AssetManagerBase`. The plugin sets this itself through its `Config\Engine.ini` (`AssetManagerClassName=/Script/RTSUnitTemplate.AssetManagerBase`); if your project config overrides it, set it in ProjectSettings (Restart Project after change):

![image](https://user-images.githubusercontent.com/45244380/211891213-c16b45c3-25d7-4af2-bb5c-d4aeb124ceec.png)

Go to ProjectSettings->Input and set EnhancedInputComponentBase as Default Input Component Class (or copy it from `Config\ProjectTemplate\DefaultInput.ini`):

![image](https://user-images.githubusercontent.com/45244380/211891263-032cfbc6-120c-40f3-82f6-b1d7cff938a3.png)

YOu can set MappingContext and ControlAsset in the BP\_CameraBase:

![image](https://user-images.githubusercontent.com/45244380/212332329-42eaec24-7096-4728-8c8a-ede7846c0efc.png)

![image](https://user-images.githubusercontent.com/45244380/212332385-9137f8ed-212e-4c99-bcb5-def35dd7160b.png)

## Test Example Map

Open Unreal Editor. Open folder (In Unreal Editor folder tab):
All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Level\LevelOne (further examples: LevelFive, LevelSix, LevelSeven)

## Example Blueprints

Your can find example Blueprints in the Unreal Editor as well:
All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Blueprints

This Blueprints use the Parent Classes from RTSUnitTemplate Plugin, which you can use for your Blueprints. If you duplicate a Character make sure to reset the AttributeSet in the Details Panel of the Character/Unit BP. Otherwise Game will crash with this Character.

## Create a Blueprint from Parent Classes

1. Right Click inside the Content Browser inside the Unreal Editor -> Create Blueprint
2. Go to "ALL CLASSES" Section and tipe the Name of the Parent Class inside the Search (Choose one of the ParentClasses)
3. Click on Select
4. Go in the Details Penal of you BP\_Class and Type "RTSUnitTemplate" into the Search

BP\_UnitBase Setup

1. For Character choose a Skeletal Mesh and a Animation Blueprint (there are Example Animation Blueprints in the Blueprint Folder All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Blueprints\Animations)
2. Adapt the Trigger Capsule to the Mesh
3. If you need a new Animation Blueprint for your Mesh Create it -> Right Click -> Animations -> Animation Blueprint
4. Copy the Statemachine from my Example Animations Blueprints (All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Blueprints\Animations)
5. Go through all States and change the Animation.
6. Check if the Transition Rules are Setup Correctly. If not you can easily choose the right state from a dropdown.
7. Check Details of the Blueprint by Typing RTSUnitTemplate in the Search.
8. Use Functions and Variables in EvenGraph and Construction Script. Or just use the Parent Class as it is.

Unit AI (no per-unit AI Controller anymore)
Since version 6.8 units no longer use an AI Controller (the former `AUnitControllerBase` family was removed). Movement, combat, healing, working and building states are run by the Mass state processors (see the Mass documentation below). AI opponents are player-level controllers (`ACameraControllerBase` / `ARTSBTController`).

Character Animation Statemachine

1. Right Click Create Animation -> Animation Blueprint
2. Choose `UnitBaseAnimInstance` (`UUnitBaseAnimInstance`) as Parent Class
3. Choose Skeleton
4. Copy Statemachine from (All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Blueprints\Animations)
5. You can change the Time the Unit stuck in the Animation. This will also change Gameplay. To Adjust the Animation Times take a Look into the Unit (`AUnitBase`) properties.

HUD/Actor Setup

1. Create a Blueprint like mentioned above.
2. Type "RTSUnitTemplate" in Search Details.
3. Use Functions and Variables in EvenGraph and Construction Script. Or just use the Parent Class as it is.

Widget Setup

1. Widgets have to be choosen inside the Blueprints of a Character
2. Example Widgets are at (All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Blueprints\Widgets)
3. Example Character with choosen Widgets can be found at (All\Engine\Plugins\RTSUnitTemplate\Content\RTSUnitTemplate\Blueprints\Character)
4. Widget hast to been set Space "Screen" and Draw at Desired Size to true. (In the Widget and in the Character BP)
5. Widget Class has to choose a Blueprint (in the Character BP). Or just use the Parent Class like it is.

## Setup your Animations.

1. Create a Blueprint from the AnimInstance

![image](https://user-images.githubusercontent.com/45244380/231446938-cd8fedc7-2a66-45aa-9380-0a861954280e.png)

2. You have to create a Animation Blueprint

![image](https://user-images.githubusercontent.com/45244380/231446957-9c4b98b0-74fb-4301-921b-10db7547ff21.png)

3. Choose your Skeleton and my Class (preferbly as Blueprint)

![image](https://user-images.githubusercontent.com/45244380/231447011-28cccbfa-a304-4eee-95da-db6513183e9c.png)

4. Setting up a DataTable
   I have an Example DataTable. But the DataTable is Design for use with a 2D-Blendspace.

Miscellaneous->DataTable

![image](https://user-images.githubusercontent.com/45244380/231447039-7248ca38-3867-4695-ab12-081d469495bf.png)

DTUnitAnimData:

![image](https://user-images.githubusercontent.com/45244380/231447180-56df60ff-37e9-4a1a-baf2-11c0dc493e61.png)

The Table is chosen in the in Animation Blueprint:

![image](https://user-images.githubusercontent.com/45244380/231447516-035da2ff-0a81-4712-a12d-a53182a12ad6.png)

I have created example Blendspaces:

![image](https://user-images.githubusercontent.com/45244380/231447497-1563a2ce-2032-4636-b0d1-6337ffc73fe0.png)

And in the State General I use the Blendspace for all other States:

![image](https://user-images.githubusercontent.com/45244380/231447436-5b6d6ff2-2649-4d6f-906e-19abc78ce714.png)

The StateMachine:

![image](https://user-images.githubusercontent.com/45244380/231447408-3610e3dc-7dc1-4b42-886c-0b426f2b3210.png)

The Custom State can just be a Animation Output:

![image](https://user-images.githubusercontent.com/45244380/231447352-1bf7f3a6-b4fd-407c-a6ee-0d4b34c2c69c.png)

## New in 6.8 (overview)

Systems added in the 6.8 line that are not yet covered in detail below:

* **Project settings**: `URTSUnitTemplateSettings` (*Project Settings → Plugins → RTS Unit Template*): AI time scale, travel, formation keeping (`bFormationEnabled`, `FormationBoostNear` …) and more.
* **Formations**: `UUnitFormationSubsystem` with `UUnitFormationGatherProcessor` / `UUnitFormationSteerProcessor`, `UFormationSelectorWidget`.
* **Key bindings**: `URTSKeyBindingSubsystem` (Modern/Classic presets plus user layout, saved in `URTSKeyBindingsSave`), `URTSKeyBindingListWidget`.
* **Languages**: `URTSLanguageSubsystem` (switches text localization from the "Game" localization target).
* **Logistics**: `ULogisticsSubsystem`, `ALogisticsRoad`, `ALogisticsPipeline` (automated transport between buildings).
* **Start loadout**: `UStartLoadoutComponent` / `UStartLoadoutWidget` (start-of-match unit/building selection, difficulty, autobattler mode).
* **Auto abilities**: `UAutoAbilitySubsystem`, `UAbilityTemplateSubsystem`; new abilities such as `UAreaBuffAbility`, `UFrontalSlashAbility`, `UFlyingBuildingAbility`, `USupplyBoostAbility`.
* **Line of sight**: `URTSLineOfSightSubsystem`.
* **Survival / tutorial**: `USurvivalScoreSubsystem`, `ABossWaveSpawner`, `ATutorialActor`, `UTutorialWidget`.
* **Performance test**: console command `RTS.PerfTest.Capacity` (`URTSPerfCapacityTest`).

Copyright 2022 Silvan Teufel / Teufel-Engineering.com All Rights Reserved.
