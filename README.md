![Free-Volt logo](logo.png)

Free-Volt is an open-source engine for Re-Volt-compatible RC racing content.
This repository contains the game source code, the engine's own assets and the build script.
Game content (cars, levels, sounds, music) is not included: Free-Volt runs on top of an
existing Re-Volt-compatible data installation.

### Download the latest version from the [Releases](https://github.com/BirdSentinel/freevoltdraft/releases) page!

## Features
- Unlocked FPS
- Free Aspect Ratio
- Fast Vulkan render
- Legacy OpenGL 2.0 support for older PC's
- 32bit OS support
- Compatible with contents made for RVGL *(up to 23.1030a)*
- Excellent controller support
- 4 player local Split Screen with new gamemodes
- Ingame Championship editor
- Completely reworked Online mode *(Based on Valve's GNS)*
- Online Championships
- Online Stunt Arena
- Reworked Battle Tag gamemode
- Bots in Battle Tag
- LAN server browser
- New UI flow
- Various Quality of Life fixes
- A ton of bug fixes compared to the original game
- Replay mode
- Photo mode
- Detailed Race Standings UI while in-race
- Auto flip
- Route arrows
- Rocket camera
- Yaw-feedback steering *(Easier to play with controllers)*
- Custom HUD colors
- Custom Frontends
- Use race tracks as Frontends
- Restored original Intro animation
- Restored Instructions page
- Built-in reworked LEGO track editor *(Work in progress)*
- Mirrored mode now only mirrors the track, not the pickups and cars
- Auto unlocks everything in multiplayer/split screen *(not touching single player progress)*
- Stock contents are optional
    - **What does that mean?** The game doesn't need Acclaim stock cars and tracks and fully functions without that. So you can make custom packs with FreeVolt, only containing your custom cars and tracks, only base files *(or replacements)* needed for the game. If a track specific for a gamemode *(like for battle tag and stunt arena)* the game auto hides it from the menus, and without the stock content everything will be auto unlocked. **The bare minimum needed for the game to function:** Base files, 1 track, 1 car.

![Screenshots](screenshots.jpg)

## System Requirements
- 2Ghz CPU
- 2GB Ram
- OpenGL 2.0 or Vulkan 1.0 supported GPU
- Windows 7 32bit or better

## Requirements for building

- Windows 10 or newer
- Visual Studio 2022 (or Build Tools) with the C++ workload and a Windows SDK
- CMake 3.20 or newer
- Git (the first build fetches the pinned network dependencies)

No separate Vulkan SDK is needed; Vulkan headers and SDL3 are vendored in `third_party/`.

## Building

```
build-no-tests.cmd
```

This builds a Release Win32 `freevolt.exe` (the default architecture, matching the original
32-bit data structures) and copies `freevolt.exe`, `freevolt.pdb` and `SDL3.dll` to the
repository root. For a 64-bit build run `build-no-tests.cmd -Architecture x64`; its output goes to `x64/`.

The first build clones GameNetworkingSockets and protobuf at pinned revisions into
`third_party/` and builds protobuf into `build/network-deps`, which takes a few minutes.
Later builds reuse them.

Configuring also installs the engine's runtime resources (`gfx/`, `models/`, editor files
from `edit/`) into `game/`.

## Running

Copy `freevolt.exe` and `SDL3.dll`, together with `gfx/`, `models/`, `edit/`, `wavs/` into a Re-Volt-compatible installation, or run it
from a folder that contains the game data. `freevolt.exe -debug` opens a separate debug
console window.

## Launch parameters

| Parameter | Description |
| --- | --- |
| `-window <width> <height>` | Start in windowed mode at the specified size, overriding the saved display mode and resolution. Both dimensions must be whole numbers: width from 320 to 16384, height from 240 to 16384. **Example:** `freevolt.exe -window 1280 720`|
| `-render <auto/vulkan/opengl>` | Force the renderer for this launch, overriding the saved preference. Auto (the default) tries Vulkan first, then OpenGL 2.0 if Vulkan cannot initialize. Video Settings also saves a renderer preference; changes there take effect after restarting the game. **Example:** `freevolt.exe -render opengl` |
| `-debug` |   Enable debug mode and open the diagnostic console alongside the game Diagnostic logs and crash reports are written to the logs/ folder. **Example:** `freevolt.exe -debug` |

## Layout

| Path | Contents |
| --- | --- |
| `src/` | Game and engine source, grouped by subsystem (`fr_<subsystem>_<name>`) |
| `src/selftest/` | Built-in self checks reachable through `--test-*` switches |
| `shaders/` | GLSL sources of the SPIR-V embedded in `src/render/fr_render_vulkan_shaders.h` |
| `gfx/`, `models/` | Engine-owned UI graphics, fonts, icons and fallback models |
| `edit/` | Track editor resources |
| `third_party/` | SDL3, Vulkan headers, stb and dependency notices |
| `tools/` | Build scripts and the engine module list |
| `wavs/edit/` | Track editor sounds |

---------

## License

Re-Volt was originally released in 1999.
Developed by Acclaim Studios London.
Published by Acclaim Entertainment.

Free-Volt is free. Never pay for it. If you paid for Free-Volt, request a refund
from the person or service that charged you.

This project is and always will remain free of charge. Free-Volt is an add-on
built on top of Re-Volt and requires an existing Re-Volt installation.