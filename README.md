# GTA6MapBlips — Vodka plugin

A native GTA VI map-marker mod for **Vodka**, built against **modsdk 1.7.1**. It creates real in-game blips from a local `poi.txt` file. This is no longer the old ViceHook `.asi` build: it is a `modsdk` mod DLL and is deliberately restricted to the Vodka host.

## Hotkeys

- **K** — toggle all loaded POI markers on/off.
- **L** — reload `poi.txt`.

Both keys are registered through modsdk's key-claim API. This avoids the old F8/F9 bindings and lets the host refuse a key if it is reserved or already claimed by another mod. The modsdk quick menu also provides Toggle and Reload actions.

## Target and compatibility

- Host: **Vodka only** (`api->game()->host == "vodka"`). The DLL refuses to load under LarpCity or another host.
- Game: GTA VI Xbox Series build **1.0.2.1**, build ID `1794606036`.
- Loader: **modsdk 1.7.1** runtime and matching SDK.
- Output: `gta6mapblips.dll` (not `.asi`).

The current modsdk 1.7.1 release added Vodka host recognition and documents the Vodka mods folder and reserved keys. The SDK project still labels its Vodka integration as not yet played in-game, so this plugin is source-targeted but has not been runtime-verified on a Vodka installation. Use the log and test with a small POI file first.

## Build without installing the 2 GB+ Windows toolchain (recommended)

You do **not** need to install Visual Studio or the C++ Build Tools on your own PC. This project includes a GitHub Actions workflow that builds the DLL on a hosted Windows 2022 runner. The runner already has Visual Studio 2022/CMake installed and downloads only the small modsdk 1.7.1 SDK (2.4 MiB), checking its SHA-256 before use.

1. Create a GitHub repository. A private repository is fine; a public repository also works.
2. Upload the contents of this project folder to the repository's root (the `.github` folder must be included).
3. Open the repository's **Actions** tab. Select **Build GTA6MapBlips for Vodka**, then choose **Run workflow**. A push to `main` also starts a build automatically.
4. When the run finishes successfully, open it and download the **GTA6MapBlips-Vodka-Plugin** artifact.
5. Extract the artifact and copy its `gta6mapblips` folder into `<Vodka mods folder>\modsdk\mods\`.

This cloud workflow builds the DLL; it does not install the modsdk runtime for you. Install the separate `modsdk-1.7.1-runtime.zip` (1.2 MiB) into the folder beside `vodka.exe` as described below. You do not need the SDK ZIP or Visual Studio Build Tools on your PC when using the cloud workflow.

## Requirements for a local build (skip this section when using GitHub Actions)

- Windows 10/11 x64.
- Visual Studio 2022 or later with the Desktop development with C++ workload.
- CMake 3.25 or newer (bundled with Visual Studio 2022 is suitable).
- `modsdk-1.7.1-sdk.zip`, extracted somewhere on disk.

This plugin does not use the typed `BINDINGS` generator, so Python is not required by this project.

## Build

First download **`modsdk-1.7.1-sdk.zip`** (the SDK package for modders, not `modsdk-1.7.1-runtime.zip`) from the [mod-sdk 1.7.1 release](https://git.gtahub.st/jack/mod-sdk/releases/tag/v1.7.1-alpha.1), then extract it anywhere.

The easiest build flow is to run `build.bat`. It will search common folders and prompt you for the extracted SDK folder if it cannot find it. You can also pass the folder directly:

```bat
build.bat "C:\Tools\modsdk-1.7.1-sdk"
```

Or use PowerShell:

```powershell
.\build.ps1 -ModSdkDir 'C:\Tools\modsdk-1.7.1-sdk'
```

The script validates that the extracted folder contains the modsdk CMake package, sets `MODSDK_DIR` for this build session, and passes the exact `modsdk_DIR` to CMake. You do not need to set a permanent Windows environment variable. Run from a Visual Studio 2022 Developer Command Prompt/PowerShell, or make sure CMake and the Visual Studio C++ x64 build tools are on the PATH. The output is created under `build\vs2022\out\mods\gta6mapblips\`, containing the DLL, manifest, config and POI data.

## Install in Vodka

1. Open the Vodka launcher's **Mods → Open folder**. This is the folder beside `vodka.exe` that Vodka uses for native mods.
2. Install the **modsdk 1.7.1 runtime** into that folder. It should contain `modsdk.dll` beside the `modsdk\` directory.
3. Copy the complete built `gta6mapblips` mod folder into:

   ```text
   <Vodka mods folder>\
     modsdk.dll
     modsdk\
       mods\
         gta6mapblips\
           mod.toml
           gta6mapblips.dll
           config.toml
           poi.txt
   ```

4. Start Vodka and load Story Mode. Check the pause menu's **Mods** page and `modsdk\modsdk.log` if the mod does not load. The mod writes its own `mod.log` in the `gta6mapblips` folder. Its **Toggle** and **Reload** actions are also available from the modsdk quick menu.

Optional deployment helper after building:

```powershell
.\deploy-vodka.ps1 -VodkaModsFolder 'D:\Path\To\Vodka\mods'
```

## POI data format

`poi.txt` is UTF-8, pipe-delimited:

```text
# name|category|world_x|world_y|world_z|icon_name
Downtown ATM|ATM|125.5|-340.2|18.0|blip_cash
Backroom safe|Safe|610.0|220.0|25.0|blip_lock
Gun store|Weapons|800.0|110.0|20.0|blip_weapon_pistol
```

The coordinates above are format examples only, **not real GTA VI locations**. Coordinates must be GTA VI world coordinates in metres (X/Y horizontal, Z vertical). Website pixels, tile coordinates and latitude/longitude are not directly usable without a calibrated conversion.

Supported icon names include `blip_cash`, `blip_lock`, `blip_weapon_pistol`, `blip_car`, `blip_taxi` and `blip_objective`. Leave the last field empty to infer an icon from the POI category/name.

The included `tools\convert_pois.py` converts CSV, JSON or GeoJSON to this format. For web-map coordinates, it needs a control-point CSV that pairs map coordinates with measured GTA VI world coordinates. Do not import an uncalibrated export.

## Notes

- Markers are created eight per game tick to avoid large spikes.
- Hiding markers removes them in batches; showing them recreates only missing blips.
- The plugin does not include a GTA6MAP.IO data dump. It still needs an actual export plus a verified website-to-world coordinate transform before it can display that site's complete POI catalogue.
- If K or L is already claimed by another mod, the loader log will report the key-claim failure. In that case, change the other mod's hotkey or edit this source and rebuild. F8/F9 are not used by this plugin.
- Use K to hide markers before disabling the mod. This build does not export a live-unload callback; enable/disable changes made in the Mods page may take effect on the next game start.
- Use this only in offline Story Mode. No online-service or anti-cheat bypass is part of this mod.

## References

- [mod-sdk releases](https://git.gtahub.st/jack/mod-sdk/releases) — modsdk 1.7.1 and its Vodka support.
- [mod-sdk getting started](https://git.gtahub.st/jack/mod-sdk/src/branch/main/docs/wiki/Getting-Started.md) — Vodka mods folder, SDK setup and build flow.
- [Kerosene minimap blips research](https://kerosene.gg/research/world/minimap-blips/) — native blip creation, icon assignment and removal behaviour.
