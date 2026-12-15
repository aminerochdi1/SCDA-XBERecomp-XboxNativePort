# UWP port (Xbox Dev Mode)

Runs the Splinter Cell: Double Agent recompilation as a UWP app on a retail Xbox in Dev Mode. Story and co-op only
(`default.xbe`). Versus is cut: it is not built, and choosing it in the game's menu shows a message and stays in the menu.

No game code or game data is in this repository. You provide both from your own copy of the game.

## What changes from the PC build

| PC | UWP |
| --- | --- |
| Win32 window, `src/app/main.cpp` | CoreWindow app, `uwp/src/uwp_main.cpp` |
| D3D12 swap chain on the HWND | swap chain on the CoreWindow (`gpu/d3d12.cpp`, `SCDA_UWP`) |
| D3D11, Vulkan, FSR 3 | not built; both renderer settings start D3D12 |
| SDL3 controllers | Windows.Gaming.Input behind an SDL3 stand-in (`uwp/shim/SDL3`, `uwp/src/uwp_gamepad.cpp`) |
| Raw input mouse, keyboard state | CoreWindow key events (`uwp/src/uwp_input.cpp`), no mouse |
| Headset voice, voice link, gyro | not built (`uwp/src/uwp_stubs.cpp`) |
| `VirtualAlloc`, `MapViewOfFileEx`, `CreateFileW`, `LoadLibraryW` | `FromApp` / `CreateFile2` / `LoadPackagedLibrary` forms (`uwp/shim/uwp_win32.h`) |
| Relaunch between the front end and a mission (`CreateProcessW`, `kernel/boot.cpp`) | `CoreApplication::RequestRestartAsync` with the same `--relaunched` / `--coop-host` arguments |
| Game code built on the player's PC (`game_code.cpp`, starts clang and lld) | not built: `SCDA.dll` is built ahead on a PC and shipped in the package. It is derived from your disc: keep that package to your own console |
| Files beside the exe | the app's `LocalState` (`assets`, `logs`, `hdd`, `scda.toml`) |

## Game files

Either of:

- A disc image (`.iso`) anywhere the console's file picker reaches, such as a USB drive. When the app finds no game
  it opens the picker; the choice is remembered across launches (`FutureAccessList`). The settings panel's
  **Game ISO** button picks another and restarts the app.
- `LocalState\assets\` (or `assets\` inside the package): `default.xbe` with the `Default` and `Media` folders from
  the disc, or the `.iso`. Extracted files here come before a picked image.

## Build your own package

The console cannot compile, so the game code (`SCDA.dll`, recompiled from your `default.xbe`) is built for you by
GitHub Actions in a **private** repository of your own. It never goes in this repository or its releases, and you
should never share the package it makes.

1. Create a private copy of this repository: https://github.com/new/import, paste this repository's URL, choose
   **Private**. (A fork of a public repository cannot be private, so do not fork.)
2. In your copy, add the full-build workflow: **Add file > Create new file**, name it
   `.github/workflows/uwp-full.yml`, and paste the content of `uwp/ci/uwp-full.yml`. Commit.
3. Upload your game's `default.xbe` (NA/EU, sha1 `91290baf93c2f6ae735a3106c48734665c826d84`): **Add file > Upload
   files**, put it in a folder named `assets` (so the path is `assets/default.xbe`). Commit.
4. Open **Actions**: the "UWP full (private)" run builds everything (about an hour the first time; later runs reuse
   the compiled game code). Download the `SCDA-msix` artifact.
5. Install on the console from the Device Portal (`https://<console ip>:11443`): **Add**, pick `SCDA.msix`, add
   `Microsoft.VCLibs.x64.14.00.appx` as a dependency. In Dev Home, View details, set App type to **Game**.
6. Start it and pick your disc image (`.iso`) on a USB drive. Logs are in the app's `LocalState\logs`
   (Device Portal, File explorer, LocalAppData).

Each build is signed with a new certificate: uninstall the previous version before installing a new one (this also
forgets the picked ISO).

## Save games on a USB drive

The saves stay in the app's `LocalState\hdd\E` (`UDATA`, `TDATA`). To copy them to or from a USB drive, use Recomp
Settings, General:

- **Export Saves** opens the system save dialog: pick the USB drive and a name. All saves go into one `.scdasave`
  file.
- **Import Saves** opens a `.scdasave` file, says how many files it holds and asks before replacing. The current saves
  are moved to `hdd\E\saves-backup`, and the game restarts with the imported ones.

The saves cannot be kept on the USB drive while playing: the console gives apps no folder access to it, only single
files picked by the user.

## Performance overlay

Recomp Settings, Display, Performance Overlay (off by default) shows in the top right corner:

- a graph of the last 120 frame times, with FPS, average and worst frame time;
- CPU: this app's CPU time as a share of all cores;
- GPU: the GPU's time for a frame, measured with Direct3D 12 timestamps, and its share of the frame time (an
  approximation of GPU usage, the console reports no GPU load to apps);
- memory: what the console counts against the app, and its limit.

## Recommended settings (Xbox Series X)

The Xbox build starts with this preset, which runs at 60 fps on a Series X (Recomp Settings, Graphics):

| Setting | Value |
| --- | --- |
| Shader Model | 3.0 |
| HDR Rendering | On |
| Tone Mapping | On |
| Ambient Occlusion | Off |
| Anti Aliasing | Off |
| SMAA | On |
| Anisotropic Filtering | 16x |
| Shadow Resolution | 4096 |
| Shadow Distance | 8x |
| Shadow Filter | SM1.1 |

Shadow Resolution 8192 is marked "MAY BE SLOW": it can drop below 60 fps. An existing settings file keeps its
values; the Defaults button on the Recomp Settings page goes back to this preset. Not yet measured on a Series S.

## Build status

`SCDA_UWP=ON` with `SCDA_HOST_ONLY=ON` (the default) builds `SCDA.exe` for an app container against stub symbols
and an import library made from `config/*.toml`, with no game code. `uwp/package/make_package.ps1` packs it into a
signed test `SCDA.msix` (plus its `.cer` and the VCLibs framework package). The test package installs and starts,
opens the file picker for the `.iso`, then logs to `LocalState\logs` what it found and that `SCDA.dll` is
missing, and exits. The GitHub Actions workflow
`.github/workflows/uwp-host.yml` builds and uploads it. The full build (your XBE, `SCDA.dll`) runs privately.

The full build (`SCDA_HOST_ONLY=OFF`) needs your `default.xbe`: run it only in a private repository, with
`publish_private.sh` (beside `publish_repo.sh` in your local UWP folder) and `uwp/ci/uwp-full.yml`. It recompiles the
xbe with `xbe_recomp` (`SCDA_RECOMP_ONLY=ON`), builds `SCDA.dll` from it and packs it with `SCDA.exe`.
