# Changelog (UWP port)

## 0.1.0 (2026-12-15)

First version that boots on an Xbox Series X in Dev Mode.

- UWP app (CoreWindow), D3D12 on the CoreWindow, Windows.Gaming.Input controllers, XAudio2.
- Game from a disc image picked with the system file picker (USB drive), remembered across launches; or from
  `LocalState\assets`.
- Guest memory reserved with placeholders (`VirtualAlloc2FromApp`, `MapViewOfFile3FromApp`).
- Front end to mission relaunch through `CoreApplication::RequestRestartAsync`.
- Error dialogs (Retry, Pick ISO, Exit) instead of closing; fatal exceptions written to the log.
- Xbox: no tearing present mode, no D3D12 pipeline library (the console's driver removes the device).
- Xbox: Direct3D 12 only; a `renderer = "d3d11"` or `"vulkan"` in settings
  is ignored (neither backend is built for the console).
- Xbox settings menu: Renderer, Monitor, Display Mode, Resolution and HDR Output rows are hidden (the console picks
  the output). FSR3 is removed from Anti Aliasing and turned off if a settings file has it on.
- Xbox defaults are the Series X preset that holds 60 fps: Shader Model 3.0, HDR Rendering on, Tone Mapping on,
  Ambient Occlusion off, Anti Aliasing off, SMAA on, Anisotropic 16x, Shadow Resolution 4096, Shadow Distance 8x,
  Shadow Filter SM1.1. Shadow Resolution 8192 stays available and is marked "MAY BE SLOW".
- Versus is cut from the Xbox version: choosing it in the game's menu shows "Versus is not part of the Xbox version"
  and the game stays in its menu.
- Xbox: button prompts start with the controller's buttons; keyboard names show only after a keyboard key is
  pressed. The controller's own key events are no longer read as keyboard keys.
- Xbox: Recomp Settings, General has Game ISO (change), Export Saves (to USB) and Import Saves (from USB). Saves
  travel as one .scdasave file picked with the system file picker; an import asks first, backs the current saves
  up to `hdd\E\saves-backup` and is applied at a restart.
- Xbox: Performance Overlay (Display, off by default): frame time graph, FPS, CPU time of the app, GPU frame time
  from Direct3D 12 timestamps, and memory use against the console's limit.
- Top-level README with how the port was made, credits and third party licences; LICENSE names the Xbox port.
- Build your own package in a private repository with `uwp/ci/uwp-full.yml`, which caches the compiled game code.

Tested on an Xbox Series X (2026-12-15): the game plays with a controller and runs smoothly; no problems found
in that first session.
Not yet tested on the console: save export and import, the performance overlay, controller-first prompts, the
Versus message and the hidden settings rows.

Based on [TGP482/SCDA-XBERecomp](https://github.com/TGP482/SCDA-XBERecomp) (MIT, TGP482 and Joshhhuaaa).
