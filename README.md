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

The game now has two renderer paths behind the existing `Mesh` / `Camera` / `Material` scene contract. The normal path attempts an in-process Piglet/EGL OpenGL ES 2.0 renderer: it uploads the existing world triangles and material textures, performs camera projection, depth testing, texture sampling, baked-light interpolation, and distance fog in GPU shaders, then draws the existing UI overlay. The HUD labels the active path as GPU or CPU. If Piglet initialization, shader compilation, or drawing fails, the same game falls back to the preserved CPU `SoftwareRenderer` and SDL surface path. No game identity or world/gameplay code is replaced.

This is an initial integrated GPU backend, not a finished performance pass: the current GPU path rebuilds and uploads the visible vertex batches each frame, and the OpenGL ES shader compiler/context path has only been compiled in CI—not run on the target console. The software backend remains an explicit fallback while the PS4 path is verified. GPU acceleration, visual parity, and 30 FPS remain unproven until a physical PS4 test.

The user's earlier physical test on PS4 Slim / FW 12.02 / GoldHEN reported about 5 FPS, poor image quality, and CE-34878-0 after pressing the controller's “START”/menu button. No PS4 crash dump or backtrace was supplied. The current source routes OPTIONS to a rising-edge pause action rather than immediate exit; this removes that direct teardown path but does not prove the exact earlier crash cause or validate the new build.

The original SoftwareRenderer remains the CPU reference: it transforms/clips triangles and performs per-covered-pixel depth, texture, fog, and shading work at 640x360 before SDL scales the frame. A prior host-only measurement was about 29 ms/frame for that renderer and is not a PS4 result. Existing timing logs report update, renderer submission, and presentation stages; GPU timings still need on-device interpretation because GL submission can be asynchronous.

GPU API constraints:

- OpenOrbis v0.5.4 provides EGL/GLES2 headers and the official `samples/piglet` context setup (`libScePigletv2VSH`). The project now uses the standard GLES2 shader-source/compile API and falls back if it is rejected; this behavior is not proven until the target firmware runs it.
- The official Piglet sample demonstrates precompiled PSSL shader binaries from `libScePrecompiledShaders`, not a portable source-shader compiler. This project does not apply firmware patches, hard-coded offsets, or a second game's identity.
- The SDL-PS4 accelerated renderer is not used as the GPU backend. The existing CPU renderer remains available for rollback while EGL/shaders and image correctness are checked on PS4 Slim / FW 12.02.

Next renderer work should be driven by the console result: confirm Piglet context and shader compile, verify depth/material orientation against the software reference, collect frame timings, then optimize static geometry uploads and only afterward decide if a broader rendering migration is warranted.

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
