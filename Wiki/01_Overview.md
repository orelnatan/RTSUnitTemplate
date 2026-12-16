# RTS Unit Template — Overview

Source: https://wiki.teufel-engineering.com/RTSUnitTemplate

RTSUnitTemplate is a real-time-strategy unit framework for Unreal Engine 5.8. It provides
the unit, ability, movement and save layers an RTS or top-down game needs, built on
Unreal's own systems — Gameplay Ability System, Mass Entity, ZoneGraph and Enhanced
Input — instead of a parallel stack of its own.

> **Version 6.8.19 · Unreal Engine 5.8.0 · Author: Silvan Teufel**
> Category: Game Templates. Full C++ source is included.

## Before you install

The plugin declares these engine plugins as dependencies. Enable them in your project or
the build will fail:

| Dependency | What it is used for |
| --- | --- |
| `EnhancedInput` | player input bindings |
| `GameplayAbilities` | abilities, attributes, effects (GAS) |
| `MassGameplay`, `MassAI`, `MassCrowd` | large unit counts via Mass Entity |
| `ZoneGraph`, `ZoneGraphAnnotations` | lane-based movement for Mass agents |
| `XRBase` | engine base module pulled in by the above |

The plugin ships **two modules**: `RTSUnitTemplate` (runtime) and `RTSUnitTemplateTests`.

## What is inside

The public API is grouped by folder; the numbers are the header files that ship with the
plugin, so they give an honest idea of where the weight sits:

| Area | Headers | What lives there |
| --- | --- | --- |
| `Mass` | 100 | Mass Entity traits, processors and fragments — the part that carries hundreds of units (incl. formations, replication, unit state machines) |
| `Widgets` | 45 | HUD, menu and unit widgets |
| `Actors` | 40 | world actors (pickups, markers, projectiles, logistics roads …) |
| `Characters` | 29 | unit, camera and AI-agent classes |
| `Core`, `System` | 32 | shared types, project settings (`URTSUnitTemplateSettings`) and subsystems (language, logistics, auto abilities …) |
| `GAS` | 13 | ability system integration and ready-made abilities |
| `Controller` | 11 | player controllers, input and key bindings (units need no AI controller; their AI runs in Mass) |
| `GameModes`, `GameStates`, `GameInstances` | 10 | game framework classes |
| `Animations`, `Blueprint`, `Components`, `Hud`, `NavAreas`, `NavFilters`, `PlayerStart`, `Save`, `Spectator`, `Subsystems` | 1–3 each | supporting pieces |

`Content/` ships 2 199 asset files — example blueprints, materials and demo levels.

## Getting started

1. Copy the plugin into `<YourProject>/Plugins/RTSUnitTemplate`.
2. Right-click the `.uproject` → **Generate Visual Studio project files**.
3. Build the project (the plugin is source, not binary-only).
4. Enable **RTSUnitTemplate** and the dependencies above in *Edit → Plugins*, then restart.
5. Copy `Plugins/RTSUnitTemplate/Config/ProjectTemplate/DefaultMass.ini` to
   `<YourProject>/Config/DefaultMass.ini` (required — without it units do not move) and take the
   Enhanced Input lines from `DefaultInput.ini` in the same folder. See the `README.md` there.
6. Open one of the example levels under `Content/` to see a working setup before you
   change anything.

## Extending it

`WeaponModule` is a separate product that builds on this plugin: it adds a weapon,
projectile and inventory layer on top of the Unit/GAS/Mass/Save framework described
above. It requires RTSUnitTemplate to be installed **and enabled before it compiles**.

## Support

* Questions and the full plugin project (including example blueprints and levels):
  [info@teufel-engineering.com](mailto:info@teufel-engineering.com)
* Free UE5 snippet pack: <https://teufel-engineering.com/snippets>

---

*This page describes what ships with the plugin, taken from `RTSUnitTemplate.uplugin`
and the source tree of version 6.8.19. Where a number appears, it was counted, not
estimated.*
