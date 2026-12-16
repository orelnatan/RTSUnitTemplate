# RTS Unit Template: offline copy of the official wiki

A local, searchable copy of Silvan Teufel's official docs for the RTSUnitTemplate plugin,
so they can be read and grepped without a browser.

- **Source:** https://wiki.teufel-engineering.com/RTSUnitTemplate
- **Doc version:** 6.8.19 (Unreal Engine 5.8.0)
- **Downloaded:** 2026-12-16 (43 pages)

## Layout

| File | Wiki tab |
|---|---|
| `01_Overview.md` | Overview: what the plugin is, dependencies, getting started |
| `02_QuickStart.md` | QuickStart: 12-step setup (units, spawning, GAS, buildings, fog, multiplayer, troubleshooting) |
| `03_Guide.md` | Guide: install, import settings, example blueprints, animations, "New in 6.8" |
| `04_Reference_Index.md` | C++ Reference: index of all classes |
| `Reference/NN_<chapter>.md` | C++ Reference: one file per chapter, numbered like the wiki's 39 chapters |

Each file starts with its title, its chapter number, and a `Source:` link to its web page.
Only the docs text was kept; the site menu, sidebar and footer were dropped.
The text is Silvan's, unchanged. Do not edit these files by hand; refresh them instead.

## Refreshing (when Silvan updates the wiki)

1. Download every page under `/RTSUnitTemplate` and `/rts-unit-template` (follow links until no new pages appear).
2. Convert each page to Markdown, keeping only the title, the chapter heading and `<div class="prose">`.
3. Replace the files here, update the version and date above, and commit.
   The git diff then shows exactly what changed in the docs.
