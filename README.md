# AFTER LIFE: CITY OF SHADOWS

A native PS4 homebrew life-simulation project targeting PS4 Slim / firmware 12.02 / GoldHEN, built with OpenOrbis v0.5.4. The confirmed launchable baseline is commit `1c3d6c55ea8f3a82b5c83fe758443f8b998471f3`. This branch adds the first playable 3D city-district slice on top of that package/runtime foundation; the new game build still needs physical-console validation.

## Current city-district slice

- A perspective 3D third-person scene with a depth buffer, perspective-correct textured triangles, baked directional shading, distance fog, and a following camera.
- A connected 3-by-3 city-block layout with varied three-to-six-storey façades, window frames and glass, balconies, roof plant, street markings, sidewalks, trees, lamps, benches, and a bus shelter.
- An animated proportioned 3D player model, controller movement/look, walk/run speeds, collision against buildings and selected street props, and an apartment test interior with a return interaction.
- A low-poly 3D sedan and motorcycle parked on the avenue. Approach and press Square to enter; steer with the left stick, accelerate with R2 (or forward on the stick), brake with L2/Space, and press Square to exit when a clear side is available. Both vehicles have rolling wheel geometry, follow cameras, forward/reverse speed, and collision against city AABBs and each other.
- Fourteen original 256-by-256 BMP material textures. `scripts/generate_assets.py` regenerates them without external imaging packages; asphalt, paving, brick, limestone, and glazing now have richer scale-appropriate wear, joints, and reflection variation.
- Phase 1 adds striped sloped awnings over existing storefront windows, made from static fabric panels.
- The player visibility correction fixes a frame-lifetime bug, reuses avatar mesh storage, adds distinct driving/riding poses and visible clothing details, and supports drawing the driver through open/composited car windows. The district, collisions, controls, vehicles and camera remain intact.
- A modular split between `src/engine/` (math and software rasterizer), `src/world/` (district, chunk visibility, collisions and interactions), and `src/main.cpp` (SDL2 presentation, input and game loop).

The city is procedurally authored geometry and original generated materials, not purchased or downloaded art. The player and vehicles are original low-detail development models, not final production art. Traffic, pedestrians/NPC routines, vehicle damage, property/economy systems, saving, full indoor exploration, and production-quality animation are not implemented yet.

## Controls

- **On foot — left stick:** move relative to the camera; **R2:** run; **right stick:** orbit camera.
- **Near a parked vehicle — Square:** enter. **In a vehicle — left stick:** steer and accelerate/reverse; **R2:** accelerate; **L2:** brake; **right stick:** orbit the smooth follow camera; **Square:** exit on a clear side.
- **Square:** contextual interaction at a door, bus-stop notice, or parked vehicle.
- **Options button (SDL-PS4 button 9):** open/close the pause menu. It no longer exits the process.
- **D-pad up/down + Cross:** navigate/resume/restart the district; Circle resumes.
- **WASD / arrows, Shift, E, Space, P, Enter, Backspace, Escape:** keyboard fallback for development builds. Space brakes while driving; Escape is the only normal app-exit path.

The controller axis/button indices used by gameplay remain provisional until checked with the standalone diagnostic FPKG on the PS4. The diagnostic build now lists every SDL-reported axis as a raw signed value and every SDL-reported button as released/pressed, alongside the counts SDL reports; the display does not assign control names to those indices. It also shows ScePad stick/trigger values when the native read succeeds. For the pinned OpenOrbis SDL-PS4 v1.0 backend, inspection of `PS4_JoystickGetDeviceInstanceID` shows that `SDL_JoystickInstanceID()` is populated with `scePadGetHandle(...)`; the diagnostic guards against non-positive handles and reports the native read result. This verifies the handle path for that pinned backend, not the controller mapping or successful hardware reads on this build.

The host engine smoke test also checks all eight camera-relative movement directions, five camera yaw angles, follow-camera placement, and that the player model's forward vector agrees with its travel direction. These are math/source tests only; they do not establish DS4 mapping on a PS4.

## Rendering technology and constraints

The game now has two renderer paths behind the existing `Mesh` / `Camera` / `Material` scene contract. The normal path attempts an in-process Piglet/EGL OpenGL ES 2.0 renderer: it uploads the existing world triangles and material textures, performs camera projection, depth testing, texture sampling, baked-light interpolation, and distance fog in GPU shaders, then draws the existing UI overlay. The HUD labels the active path as GPU or CPU. If Piglet initialization, shader compilation, or drawing fails, the same game falls back to the preserved CPU `SoftwareRenderer` and SDL surface path. No game identity or world/gameplay code is replaced.

This is an initial integrated GPU backend, not a finished performance pass. Static city geometry is cached in one VBO with per-chunk material ranges; current distance/cone visibility selection determines which cached chunks draw, while visible dynamic geometry is still batched and uploaded per frame. The OpenGL ES shader compiler/context path has been compiled in CI but remains unverified on the target console. The software backend remains an explicit fallback. GPU acceleration, visual parity, and 30 FPS remain unproven until physical PS4 testing.

The user's earlier physical test on PS4 Slim / FW 12.02 / GoldHEN reported about 5 FPS, poor image quality, and CE-34878-0 after pressing the controller's “START”/menu button. No PS4 crash dump or backtrace was supplied. The current source routes OPTIONS to a rising-edge pause action rather than immediate exit; this removes that direct teardown path but does not prove the exact earlier crash cause or validate the new build.

The SoftwareRenderer remains the rollback path. Its rasterizer steps barycentric edge weights across scanlines rather than recomputing three edges per candidate pixel, reuses reciprocal depth for perspective interpolation, stores each triangle's face normal/center when geometry is built, and culls whole meshes against the camera frustum. The reproducible `make profile-engine` benchmark runs 300 measured frames after 60 warm-up frames for walk, run, camera turn, parked-vehicle on/off, car driving/steering, and motorcycle driving. In one paired desktop run at 640x360, the old and optimized software rasterizers measured 26.62 vs 19.32 ms/frame walking and 26.26 vs 18.44 ms/frame driving with the same current world/models. The comparison images differed at 241/230,400 and 310/230,400 pixels respectively, with maximum per-channel deltas of 23 and 19. A separate matched host comparison with the two parked vehicles visible added about 1.1 ms/frame (17.67 to 18.77 ms); their geometry is kept low-poly and one-sided, but this cost still needs measurement on PS4. All these are host-only results, not a PS4 Slim FPS claim. The runtime log separates full frame, update, scene construction, CPU render/GL submission, UI drawing, and present/swap. It also prints estimates for world mesh, vehicle mesh, texture, framebuffer, and GPU texture bytes; those are allocated asset sizes, not total process RSS or GPU heap use. Piglet submission is asynchronous, so CPU stage timings do not independently measure GPU execution time; the observed real FPS and swap wait must be read on the console.

## Performance milestone: static GPU cache and upload telemetry

Source tracing confirmed two per-frame costs on the Piglet path: the renderer rebuilt per-material vertex batches and streamed the visible city through `glBufferData` every frame, and it re-uploaded the full 640x360 UI texture every frame even when the HUD had not changed. The world geometry itself was authored once at startup, but its GPU VBO was not cached. The renderer now packs the full static city into a material-batched `GL_STATIC_DRAW` VBO once at startup (and refreshes it only on district restart), while retaining each city's chunk ranges so the existing distance/cone visibility selection limits which cached ranges are drawn. Each frame batches/uploads only visible dynamic meshes (player and vehicles, plus the small interior when active). The city is neither removed nor reduced. The HUD overlay is uploaded only when its pixels change. Material textures are still uploaded once on initialization.

The on-screen stats show FPS plus CPU render/batch-submission time and GPU execution time when `GL_EXT_disjoint_timer_query` is available. `GPU --` means the extension did not provide a valid asynchronous GPU measurement; the backend label at lower right still distinguishes GPU from CPU fallback. `[AFTER-LIFE PERF]` logs also report CPU scene building, dynamic batch CPU time, GL submission CPU time, last GPU timer result, draw calls, dynamic VBO bytes/frame, changed overlay bytes/frame, and `present_swap_ms`. GL submission time is not GPU execution time, and swap time is not a pure GPU timer. This separates what can be measured from what remains unavailable on that firmware.

The known PS4 Slim report says the previous FPKG still ran at approximately the same FPS after the player fix. That is evidence the lifetime bug was not the frame-rate bottleneck. The new static VBO and dirty-overlay paths target the largest recurring uploads found in source inspection; they still require an A/B run on the actual Slim. No 30 FPS improvement is claimed from host data or CI.

## Player visibility and rendering fix

The missing player was caused by a lifetime bug in the frame builder: `main.cpp` appended a pointer to a `Mesh` declared inside a conditional, then left that scope before either renderer consumed the pointer. The mesh could already be destroyed when submitted. The owner now lives across the full frame loop, and its triangle storage is cleared/reused rather than allocated and freed every frame. Host smoke tests compare rendered pixels with and without the avatar at four camera yaws and two gait phases, check frustum inclusion, and verify car-driver and motorcycle-rider meshes visibly change the rendered frame.

The player now has a fitted car-driver pose and a forward-leaning motorcycle-rider pose. The car cabin has actual window openings instead of an opaque cabin box; glass is composited after opaque geometry in both renderers so the driver reads through it. The jacket gains tailoring details and the clothing/skin texture maps receive finer procedural fabric variation. The player remains rendered in the scene during vehicle use and after exit. Host tests cover the CPU renderer. CI compiles the Piglet/GLES path, but GPU output and the poses remain unverified on PS4 hardware.

Performance check on the host after the player fix, at 640x360 using the SoftwareRenderer: walk 19.44 ms average / 23.72 ms p95; car-drive with the rider 18.53 ms average / 21.14 ms p95; motorcycle-drive with rider 11.95 ms average / 21.54 ms p95. This is one desktop run, not a PS4 Slim benchmark. The persistent mesh and reusable transparent-triangle buffer remove recurring allocations in those paths; no on-console FPS claim is made.

## Visual milestone 1: storefronts and city materials

The first visible improvement adds alternating cloth awnings above existing shop glazing and upgrades the generated asphalt, sidewalk stone, brick, limestone, and glass patterns. It reuses the existing materials/texture path and adds 480 static triangles across the district; the host-estimated geometry allocation stayed at 5,843,200 bytes because existing mesh capacity already covered them. Texture count, resolution, and allocated bytes are unchanged. No new dynamic lighting, shadow, reflection pass, or per-frame effect was introduced. A software-rendered same-camera before/after preview using the same textures changed 5,437 of 518,400 pixels, concentrated at the new storefront awnings.

Validation on the host: `make test-engine` passes. `make profile-engine` passes at 640x360; after this change walk measured 19.86 ms average / 22.34 ms p95, and car-drive 19.01 ms average / 20.59 ms p95. These are CPU-host/software-renderer measurements from one run, not a paired PS4 result or proof of 30 FPS on Slim. The earlier texture-only run and this run are in a similar range but vary with host load. Check the HUD/backend and actual stability on PS4 before approving further visual complexity. This milestone is source-reversible and keeps the prior FPKG available as rollback.

### PS4 Slim baseline capture using only PS4 + phone

The agent cannot launch or measure the game on the physical console. Capture the baseline on the current installed build before installing the new FPKG. If that build is no longer installed, use the previous `AFTER-LIFE-CITY-OF-SHADOWS` FPKG artifact from [Actions run 51495592255](https://github.com/iDarki7/AFTER-LIFE-PS4/actions/runs/51495592255); its game code is the same as the current pre-Phase-1 source (the later `d983f28` change only updated README evidence). On the phone, download the artifact, extract its `.pkg`, and copy it to a USB drive with an OTG adapter; install using the same GoldHEN package-install path previously used. If no OTG adapter is available, skip reinstalling and measure whatever current build is already installed.

Use the phone camera to record the TV, keeping the top-right `FPS` counter and bottom-right `GPU`/`CPU` label readable. From a fresh launch, wait 30 seconds in the district, then record about 30 seconds each of walking/running, turning the camera, driving the car, steering while driving, and riding the motorcycle near buildings. Do not press the console menu/OPTIONS during the run. Send the video or just report the FPS range for each segment, whether the HUD says GPU or CPU, and any stutter/crash. No PC or exported log is needed. Repeat the same sequence after installing the Phase 1 FPKG so the two console runs can be compared. The on-screen counter is one-second FPS, not p95; p95 and internal stage timing remain unavailable unless console stderr is captured separately.

GPU API constraints:

- OpenOrbis v0.5.4 provides EGL/GLES2 headers and the official `samples/piglet` context setup (`libScePigletv2VSH`). The project now uses the standard GLES2 shader-source/compile API and falls back if it is rejected; this behavior is not proven until the target firmware runs it.
- The official Piglet sample demonstrates precompiled PSSL shader binaries from `libScePrecompiledShaders`, not a portable source-shader compiler. This project does not apply firmware patches, hard-coded offsets, or a second game's identity.
- The SDL-PS4 accelerated renderer is not used as the GPU backend. The existing CPU renderer remains available for rollback while EGL/shaders and image correctness are checked on PS4 Slim / FW 12.02.

Next renderer work should be driven by the console result: confirm the HUD says GPU (not CPU fallback), collect the split timing log during the listed scenarios, then tune the dominant on-device stage. A PS4 Slim run is still required to determine whether the prior 4–6 FPS was the fallback renderer, CPU-side GPU batch generation, a blocking present/swap, or GPU execution; source/host timings cannot settle that.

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
- **Vehicle/performance stage:** `make test-engine` and `make profile-engine` pass on the host. Actions run [51495592255](https://github.com/iDarki7/AFTER-LIFE-PS4/actions/runs/51495592255) for commit `8fcc56aa891126b2338a321fabaa88fd5fd6532d` passed the host smoke tests, OpenOrbis native compile, FPKG validation/extraction, and uploads. Its `AFTER-LIFE-CITY-OF-SHADOWS` artifact is available from that run. No PS4 Slim FPS, runtime memory, confirmed L2 mapping, GPU-vs-fallback behavior, or stability result is available yet.
- **Memory use:** not measured on-console. The upcoming retest should record cold launch, idle-in-world, and movement metrics as well as the logged stage timings.

The user-reported crash path is removed from controller menu input, but that does not establish the exact CE-34878-0 fault or guarantee stability. Do not update the PS4 firmware. Do not treat CI or desktop timings as proof of console performance.

## Reproducible build inputs

- OpenOrbis PS4 Toolchain **v0.5.4**, LLVM 18 bundle. The workflow verifies the published SHA-256 `3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526` before extraction.
- OpenOrbis SDL2 PS4 port **v1.0**, downloaded from its versioned GitHub release. Its release does not publish an asset digest; CI records the downloaded archive's SHA-256 in the build artifact, but that recorded digest is not an upstream authenticity check.
- Ubuntu 24.04 host, `clang-18`, `clang++-18`, `ld.lld-18`, GNU Make, Python 3, and the .NET 10 SDK/runtime. `DOTNET_ROLL_FORWARD=Major` allows the older bundled `PkgTool.Core` to use the installed runtime.
- The bundled PkgTool also loads OpenSSL 1.1. The workflow builds OpenSSL 1.1.1w from its pinned upstream commit into a private temporary prefix and sets `LD_LIBRARY_PATH` only for that CI job. It does not replace Ubuntu's system OpenSSL; the compatibility library is for running this legacy packager and is not used to protect network services.

GitHub Actions provisions these dependencies in `.github/workflows/ps4-build.yml`. Toolchain and Actions references are pinned; the OpenOrbis archive is checksum-verified. `OO_PS4_TOOLCHAIN` must point to the extracted `OpenOrbis/PS4Toolchain` directory. Packages are homebrew FPKGs containing original project code and assets, not retail-signed Sony packages or commercial game data. Use only homebrew and content you are authorized to use.
