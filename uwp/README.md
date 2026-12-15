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

`LocalState\assets\` (or `assets\` inside the package): `default.xbe` with the `Default` and `Media` folders from the
disc, or the disc image (`.iso`).

## Build status

`SCDA_UWP=ON` with `SCDA_HOST_ONLY=ON` (the default) compiles every host and hook source for an app container against
stub symbols made from `config/*.toml`. The GitHub Actions workflow `.github/workflows/uwp-host.yml` runs it.
Linking, `SCDA.dll` and packaging (AppxManifest, signing) come next and need your own XBE, so they run privately.

```
cmake -S . -B build -G Ninja -DSCDA_UWP=ON -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build
```
