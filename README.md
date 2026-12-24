# AFTER LIFE: CITY OF SHADOWS

A native PS4 homebrew life-simulation project targeting PS4 Slim / firmware 12.02 / GoldHEN, built with OpenOrbis v0.5.4. The confirmed launchable baseline is commit `1c3d6c55ea8f3a82b5c83fe758443f8b998471f3`. This branch adds the first playable 3D city-district slice on top of that package/runtime foundation; the new game build still needs physical-console validation.

## Current city-district slice

- A perspective 3D third-person scene with a depth buffer, perspective-correct textured triangles, baked directional shading, distance fog, and a following camera.
- A connected 3-by-3 city-block layout with varied three-to-six-storey façades, window frames and glass, balconies, roof plant, street markings, sidewalks, trees, lamps, benches, and a bus shelter.
- An animated proportioned 3D player model, controller movement/look, walk/run speeds, collision against buildings and selected street props, and an apartment test interior with a return interaction.
- Fourteen original seamless 256-by-256 BMP material textures. `scripts/generate_assets.py` regenerates them without external imaging packages.
- A modular split between `src/engine/` (math and software rasterizer), `src/world/` (district, chunk visibility, collisions and interactions), and `src/main.cpp` (SDL2 presentation, input and game loop).

The city is procedurally authored geometry and original generated materials, not purchased or downloaded art. The player is an original low-detail development model, not a final realistic character asset. Traffic, pedestrians/NPC routines, driving, property/economy systems, saving, full indoor exploration, and production-quality animation are not implemented yet.

## Controls

- **Left stick:** move relative to the camera.
- **Right stick:** orbit camera.
- **R2:** run.
- **Square:** interact at a highlighted door or the bus-stop notice.
- **Options button (SDL-PS4 button 9):** open/close the pause menu. It no longer exits the process.
- **D-pad up/down + Cross:** navigate/resume/restart the district; Circle resumes.
- **WASD / arrows, Shift, E, P, Enter, Backspace, Escape:** keyboard fallback for development builds. Escape is the only normal app-exit path.

The controller axis/button indices used by gameplay remain provisional until checked with the standalone diagnostic FPKG on the PS4. The diagnostic build now lists every SDL-reported axis as a raw signed value and every SDL-reported button as released/pressed, alongside the counts SDL reports; the display does not assign control names to those indices. It also shows ScePad stick/trigger values when the native read succeeds. For the pinned OpenOrbis SDL-PS4 v1.0 backend, inspection of `PS4_JoystickGetDeviceInstanceID` shows that `SDL_JoystickInstanceID()` is populated with `scePadGetHandle(...)`; the diagnostic guards against non-positive handles and reports the native read result. This verifies the handle path for that pinned backend, not the controller mapping or successful hardware reads on this build.

The host engine smoke test also checks all eight camera-relative movement directions, five camera yaw angles, follow-camera placement, and that the player model's forward vector agrees with its travel direction. These are math/source tests only; they do not establish DS4 mapping on a PS4.

## Rendering technology and constraints

The current slice still uses a CPU triangle rasterizer at 640x360, then scales the framebuffer to a 1280x720 SDL window surface. It is not an acceptable final renderer and it does **not** use the PS4 GPU.

The user's first physical test on PS4 Slim / FW 12.02 / GoldHEN reports about 5 FPS, poor image quality, and CE-34878-0 after pressing the controller's “START”/menu button. No PS4 crash dump or backtrace was supplied to the workspace. The CE-34878-0 cause remains unconfirmed pending a console dump/backtrace or a successful hardware retest. Source inspection found a concrete risky behavior: SDL-PS4 maps the DS4 OPTIONS control to joystick button 9, and this game previously mapped that held button straight to `quit`, immediately entering SDL/window/controller teardown. The code now treats OPTIONS as a rising-edge pause-menu action instead, adds basic menu navigation/restart, and logs averaged update/render/present timings plus triangle counts. This removes the direct menu-button-to-teardown path; it does not prove that teardown caused CE-34878-0. The new build must be retested on the console.

Initial performance diagnosis: there is no GPU work in the render loop. The CPU performs per-triangle transforms/clipping and per-covered-pixel barycentric, depth, texture, fog, and shading math, then SDL scales and copies the whole frame. A fresh sandbox host run of the software renderer alone measured about 29 ms/frame at 640x360 for the initial district camera (about 34 FPS on this host); it is not a PS4 measurement. The new on-device telemetry separates world/update, CPU render, and presentation time so the next console test can identify the dominant share rather than infer it from total FPS.

GPU API research for this toolchain:

- OpenOrbis v0.5.4 includes EGL and GLES2 headers and an official `samples/piglet` application. It creates an EGL window/context through Piglet (`libScePigletv2VSH`) and renders using GPU draw calls and texture sampling. This makes **Piglet + EGL + OpenGL ES 2.0** the most grounded GPU path for this homebrew toolchain.
- The sample's shaders are Sony PSSL binaries retrieved from `libScePrecompiledShaders`; it does not show a portable GLES `glShaderSource` shader compiler workflow. Its demonstrated texturing shader has fixed attributes/uniforms, so it is not yet proven to support this engine's full 3D material pipeline.
- The SDL-PS4 accelerated renderer is a stub, not a usable GPU backend. A community GLES test enables custom shader compilation by patching Piglet at hard-coded 4.74-era offsets and loading `libSceShaccVSH.sprx`; that firmware-specific patch is not safe to apply on 12.02 without validation. The checked OpenOrbis source has no Vulkan headers or sample, so Vulkan is not a justified target here.

The renderer therefore needs an incremental replacement, not another software-renderer quality pass: first add a small Piglet/EGL GPU validation using only the documented sample path and safe resource sizing, then prove a 12.02-compatible shader/asset pipeline before migrating the district. GPU acceleration and 30 FPS remain unverified until the test FPKG runs on the physical PS4.

## Build and validation

CI provisions OpenOrbis v0.5.4 (SHA-256 verified), SDL2-PS4 v1.0, the host dependencies, and PkgTool's isolated OpenSSL compatibility runtime. It then compiles all C++ sources, builds the EBOOT and FPKG, validates the package, extracts it, and checks that both runtime modules and the texture assets are present.

```sh
export OO_PS4_TOOLCHAIN=/absolute/path/to/OpenOrbis/PS4Toolchain
make check-toolchain
make eboot
make package
make validate
```

`make clean` removes `build/`. Asset regeneration is available with `python3 scripts/generate_assets.py`.

## Evidence and testing status

- **Previous baseline:** the user reports commit `1c3d6c55ea8f3a82b5c83fe758443f8b998471f3` installed and launched on a physical PS4 Slim, firmware 12.02, GoldHEN. That confirms the old test application and its FPKG/runtime-module packaging.
- **This 3D slice:** host smoke tests pass. A fresh host benchmark measured about 29 ms for the software render stage alone at 640x360; not a console result.
- **Physical test (user-reported):** PS4 Slim, FW 12.02, GoldHEN, 500GB HDD; about 5 FPS and CE-34878-0 after pressing the controller menu/“START” button. No crash dump/backtrace was available for exact fault attribution. The revised pause handling and stage telemetry are not yet tested on hardware.
- **Automated FPKG build:** the prior city-slice Actions run completed native compilation, FPKG validation/extraction, and artifact upload. Rebuild the current pause-menu/diagnostic changes before installation.
- **Memory use:** not measured on-console. The upcoming retest should record cold launch, idle-in-world, and movement metrics as well as the logged stage timings.

The user-reported crash path is removed from controller menu input, but that does not establish the exact CE-34878-0 fault or guarantee stability. Do not update the PS4 firmware. Do not treat CI or desktop timings as proof of console performance.

## Reproducible build inputs

- OpenOrbis PS4 Toolchain **v0.5.4**, LLVM 18 bundle. The workflow verifies the published SHA-256 `3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526` before extraction.
- OpenOrbis SDL2 PS4 port **v1.0**, downloaded from its versioned GitHub release. Its release does not publish an asset digest; CI records the downloaded archive's SHA-256 in the build artifact, but that recorded digest is not an upstream authenticity check.
- Ubuntu 24.04 host, `clang-18`, `clang++-18`, `ld.lld-18`, GNU Make, Python 3, and the .NET 10 SDK/runtime. `DOTNET_ROLL_FORWARD=Major` allows the older bundled `PkgTool.Core` to use the installed runtime.
- The bundled PkgTool also loads OpenSSL 1.1. The workflow builds OpenSSL 1.1.1w from its pinned upstream commit into a private temporary prefix and sets `LD_LIBRARY_PATH` only for that CI job. It does not replace Ubuntu's system OpenSSL; the compatibility library is for running this legacy packager and is not used to protect network services.

GitHub Actions provisions these dependencies in `.github/workflows/ps4-build.yml`. Toolchain and Actions references are pinned; the OpenOrbis archive is checksum-verified. `OO_PS4_TOOLCHAIN` must point to the extracted `OpenOrbis/PS4Toolchain` directory. Packages are homebrew FPKGs containing original project code and assets, not retail-signed Sony packages or commercial game data. Use only homebrew and content you are authorized to use.
