# Splinter Cell: Double Agent - XBE Recomp, Xbox UWP port

An unofficial port of [TGP482/SCDA-XBERecomp](https://github.com/TGP482/SCDA-XBERecomp), the static recompilation of
the original Xbox version of Splinter Cell: Double Agent, to a UWP app that runs on a retail Xbox Series X|S in
Developer Mode. Single player and co-op are supported. Versus is cut from the Xbox version.

> [!IMPORTANT]
> This repository contains no game code and no game data. It does not distribute `SCDA.dll` (the recompiled game
> code), the game's XBE, ISO or data files, or a playable package. You build the game code yourself, in a private
> repository, from `default.xbe` of your own legally acquired copy, and keep the resulting package on your own console.

For the PC version, its features and its settings, see the
[upstream README](https://github.com/TGP482/SCDA-XBERecomp#readme). This README covers the Xbox port only.

## Screenshots

Photos of the game running on an Xbox Series X, with the FPS counter on. The dashboard tile art is from the
author's private build; the public package template has no game artwork.

| | |
| --- | --- |
| <img src="docs/screenshots/dashboard-tile.jpg" width="400"> | <img src="docs/screenshots/title-screen.jpg" width="400"> |
| The app on the Xbox dashboard, installed in Developer Mode. | Title screen at 60 fps. |
| <img src="docs/screenshots/title-screen-prison.jpg" width="400"> | <img src="docs/screenshots/mission.jpg" width="400"> |
| Title screen, prison corridor. | In a mission. |
| <img src="docs/screenshots/game-mode-menu.jpg" width="400"> | <img src="docs/screenshots/settings-graphics.jpg" width="400"> |
| Game mode menu. Solo and Coop are playable; Versus is cut from the Xbox version. | Recomp Settings, Graphics: the Series X preset that holds 60 fps (now the Xbox default). |
| <img src="docs/screenshots/settings-display.jpg" width="400"> | |
| Recomp Settings, Display. | |

The settings photos are from the first test build. The Xbox build now hides the rows that do not apply on the
console (Renderer, Monitor, Display Mode, Resolution, HDR Output).

## What you need

- An Xbox Series X or S in [Developer Mode](https://learn.microsoft.com/windows/uwp/xbox-apps/devkit-activation).
- Your own copy of the game (USA/Europe release, `default.xbe` SHA-1 `91290baf93c2f6ae735a3106c48734665c826d84`), as
  an ISO on a USB drive.
- A GitHub account for a private repository. The build runs on GitHub Actions, so no Windows PC is needed.

## Build and install

The steps are in [uwp/README.md](uwp/README.md#build-your-own-package). In short:

1. Import this repository as a **private** repository.
2. Add `.github/workflows/uwp-full.yml` from `uwp/ci/uwp-full.yml`, and upload your `assets/default.xbe`.
3. GitHub Actions recompiles the XBE, builds `SCDA.exe` and `SCDA.dll`, and produces the signed package (artifact
   `SCDA-msix`). The compiled game code is cached, so later builds skip the recompile.
4. Install the package with the Xbox Device Portal (with its VCLibs dependency), and set the app type to **Game**.
5. Start it, and pick your ISO from the USB drive. The choice is remembered.

The recommended Series X settings, which hold 60 fps, are the Xbox build's defaults. See
[uwp/README.md](uwp/README.md#recommended-settings-xbox-series-x).

## What's new on Xbox

Items marked *(not yet tested on the console)* are in the code but have not been confirmed on a Series X yet.

**Runs on the console**
- Starts and plays on an Xbox Series X in Developer Mode, with a controller, at 60 fps.
- Graphics fixed for the console: the Direct3D 12 swap chain is created the way the Xbox requires, the shader
  pipeline cache that made the console's driver stop the game is turned off, and tearing mode is off.
- The 4 GB of memory the original Xbox game expects is reserved in a way the console allows.
- Moving from the main menu into a mission restarts the app cleanly, as the game does on PC.

**Game files and saves**
- Pick your game ISO from a USB drive with the system file picker; it is remembered. Change it later in Recomp
  Settings, General, Game ISO.
- Save games to an external drive: Export Saves writes all saves to a `.scdasave` file on a USB drive, Import Saves
  brings them back (current saves are backed up first). *(not yet tested on the console)*

**Settings and display**
- A Series X preset that holds 60 fps is the default (see
  [Recommended settings](uwp/README.md#recommended-settings-xbox-series-x)). Shadow Resolution 8192 is marked
  "May be slow".
- Settings that do not apply on a console are hidden: Renderer (Direct3D 12 only), Monitor, Display Mode,
  Resolution, HDR Output, and FSR3.
- Performance overlay: frame time graph, FPS, CPU, GPU frame time and memory use, off by default.
  *(not yet tested on the console)*
- Button prompts show the controller's buttons first, not PC keys. *(not yet tested on the console)*

**Stability**
- Problems show a dialog with what to do (Retry, Pick ISO, Exit) instead of the app closing, and crashes are written
  to the log.
- Versus is cut: choosing it shows a message and the game stays in its menu. *(not yet tested on the console)*

Details are in [uwp/README.md](uwp/README.md) and the [changelog](uwp/CHANGELOG.md).

## Known issues

The port is built on the PC version, so some text can still name keyboard keys, for example "Press (ENTER) to
begin", Space or Shift. The prompts now start with controller buttons on Xbox and switch to keys only when a
keyboard is used, but a key name can still show up in places. The default bindings on a controller:

| Key shown | Controller | Action |
| --- | --- | --- |
| Enter, Space | A | interact, confirm in menus |
| Escape | Start (B goes back in menus) | pause |
| Shift | Y | jump |
| C | B | crouch |
| E | X | use / equip |
| Q | Left stick click | back to wall, switch hand |
| Left mouse button | Right trigger | fire |
| Right mouse button | Left trigger | alternate fire |
| Ctrl | Left bumper | quick inventory |
| F, V | Right bumper | co-op action / whistle picker |
| F1 | View | OPSAT |
| 1 | Right stick click | EEV vision, zoom, sniper |
| 2, 3, 4, 5 | D-pad left, right, up, down | night, thermal, EMF, sticky cam vision |

The items marked *(not yet tested on the console)* above, and the hidden settings rows, still need a check on the
console.

## How this port was made

A summary of the main steps:

1. **Win32 to UWP.** The PC host is a Win32 program. On the console, a UWP app runs in an app container that has no
   windows, process creation or ordinary file access. A small shim layer (`uwp/shim`) maps the Win32 calls the host
   uses to their app-container forms (`FromApp` memory calls, `CreateFile2`, `LoadPackagedLibrary`), and a CoreWindow
   app (`uwp/src`) replaces the Win32 window and main loop.
2. **Controllers.** SDL has no UWP support, so controllers go through Windows.Gaming.Input behind a small SDL3
   stand-in, with the same bindings and rumble as on PC.
3. **Guest memory.** The game expects the Xbox's address space at a fixed place. On the console, the 4 GB guest space
   is reserved as placeholder memory and mapped in parts (`VirtualAlloc2FromApp`, `MapViewOfFile3FromApp`).
4. **Direct3D 12 on the console.** The swap chain is created on the CoreWindow's thread, tearing is off, and the D3D12
   pipeline library is disabled because the console's driver removes the device when it is used. Direct3D 11,
   Vulkan and FSR 3 are not built.
5. **Game files from USB.** The system file picker opens the ISO from a USB drive, and the app keeps access to it
   across launches. Startup problems show a dialog (Retry, Pick ISO, Exit) instead of closing the app.
6. **Relaunches.** The game restarts itself between the front end and a mission. On the console, this goes through
   `CoreApplication::RequestRestartAsync`.
7. **Game code built privately.** On PC, the game code is compiled on the player's PC at first start, which is not
   possible on a console. Here it is compiled ahead of time into `SCDA.dll` by a GitHub Actions workflow in your own
   private repository, from your own XBE, and packaged with the app.

The changes from the PC build are listed in [uwp/README.md](uwp/README.md#what-changes-from-the-pc-build). The
version history is in [uwp/CHANGELOG.md](uwp/CHANGELOG.md).

## Credits

**Xbox UWP port:** Amine ([aminerochdi1](https://github.com/aminerochdi1)), with Claude (Anthropic).

**SCDA-XBERecomp**, the recompilation this port is built on: TGP482 and Joshhhuaaa, under the MIT License.
The recompiler comes from TGP482's [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp).

[xbased](https://github.com/crazyriddler/xbased) showed that an app on Xbox Developer Mode can reserve the memory a
guest needs. It was used as a reference only, and none of its code is included.

Splinter Cell and Double Agent are trademarks of Ubisoft. This project is not affiliated with or endorsed by Ubisoft
or Microsoft.

## Third party software

The licence texts are in [THIRD_PARTY.txt](THIRD_PARTY.txt).

Used by the Xbox build:

| Software | Use | Licence |
| --- | --- | --- |
| [toml++](https://github.com/marzer/tomlplusplus) | settings files | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui) | settings overlay | MIT |
| [AMD FidelityFX CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS) | sharpening shader | MIT |
| [XbSymbolDatabase](https://github.com/Cxbx-Reloaded/XbSymbolDatabase) | XDK function names in `config/xdk_symbols*.toml` | MIT |
| [Zydis](https://github.com/zyantific/zydis) and [Zycore](https://github.com/zyantific/zycore-c) | x86 decoder of the recompiler (private build only) | MIT |
| [C++/WinRT](https://github.com/microsoft/cppwinrt) | Windows Runtime calls, from the Windows SDK | MIT |

Used by the PC build only, not built for Xbox:

| Software | Licence |
| --- | --- |
| [SDL](https://github.com/libsdl-org/SDL) | zlib |
| [Opus](https://github.com/xiph/opus) | BSD 3-Clause |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | MIT |
| [AMD FSR SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) | MIT |
| [DirectX Shader Compiler](https://github.com/microsoft/DirectXShaderCompiler) | University of Illinois/NCSA and MIT (`dxil.dll`: Microsoft Software License Terms) |

## Licence

MIT. See [LICENSE](LICENSE).
