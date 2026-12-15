# UWP port (Xbox Dev Mode)

Runs the Splinter Cell: Double Agent recompilation as a UWP app on a retail Xbox in Dev Mode. Story and co-op only
(`default.xbe`); Versus is not built.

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

## Build status

`SCDA_UWP=ON` with `SCDA_HOST_ONLY=ON` (the default) builds `SCDA.exe` for an app container against stub symbols
and an import library made from `config/*.toml`, with no game code. `uwp/package/make_package.ps1` packs it into a
signed test `SCDA.msix` (plus its `.cer` and the VCLibs framework package). The test package installs and starts,
opens the file picker for the `.iso`, then logs to `LocalState\logs` what it found and that `SCDA.dll` is
missing, and exits. The GitHub Actions workflow
`.github/workflows/uwp-host.yml` builds and uploads it. The full build (your XBE, `SCDA.dll`) runs privately.
