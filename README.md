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
- **Options:** exit.
- **WASD / arrows, Shift, E, Escape:** keyboard fallback for development builds.

## Rendering technology and constraints

The current slice uses a small native CPU triangle rasterizer, presented through the already launch-tested SDL2 PS4 window-surface path. It performs perspective projection, near-plane clipping, back-face/frustum/chunk culling, perspective-correct UV interpolation, and a software depth test. The framebuffer is rendered internally at 640x360 and scaled to a 1280x720 presentation surface. This is real 3D geometry, not a 2D map, but the software path is a compatibility-first stepping stone and is not expected to match commercial PS4-era fidelity.

I inspected the OpenOrbis v0.5.4 graphics path before selecting this renderer:

- The toolchain includes EGL and OpenGL ES 2.0 headers, `Pigletv2VSH` imports, and an official Piglet sample. That sample creates an EGL context and uses Sony precompiled WebKit shader blobs; it is a proven reference, but not a drop-in custom-material engine.
- The pinned OpenOrbis SDL-PS4 port's accelerated PS4 renderer explicitly returns `NULL` and tells applications to use its software renderer.
- A separate community GL test compiles custom GLSL by loading `libSceShaccVSH.sprx` and patching Piglet at hard-coded offsets for a much older firmware (4.74). I did not reuse those firmware-specific patches or assume they work on 12.02. No safe, documented, version-matched custom-shader compilation path has been established for this project's current SDK/firmware workflow.

Therefore this first rendering implementation chooses the known SDL-compatible software path rather than risking the working launch/package foundation on unsupported shader-module patching. Hardware GLES/Piglet remains a research path if a safe 12.02-compatible shader pipeline can be demonstrated. This software renderer does **not** use the PS4 GPU; stable 30 FPS is not established.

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
- **This 3D slice:** host-side renderer/world compilation and a headless scene-render smoke test pass. A host benchmark of one district view averaged about 27 ms per 640x360 frame on this sandbox's CPU; that is not a PS4 measurement and does not demonstrate the 30 FPS target.
- **Automated FPKG build:** pending for this development revision until its GitHub Actions run completes.
- **Physical install, launch, controls, visual review, memory use and frame-rate test:** not yet performed for the new 3D build.

Only the previous baseline is currently confirmed on hardware. The next physical retest must install the new artifact, confirm the 3D district starts, exercise movement/camera/collision/interactions and the apartment entry/exit, and measure frame rate during movement through the street. Do not treat CI or the desktop benchmark as proof of console performance.

## Reproducible build inputs

- OpenOrbis PS4 Toolchain **v0.5.4**, LLVM 18 bundle. The workflow verifies the published SHA-256 `3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526` before extraction.
- OpenOrbis SDL2 PS4 port **v1.0**, downloaded from its versioned GitHub release. Its release does not publish an asset digest; CI records the downloaded archive's SHA-256 in the build artifact, but that recorded digest is not an upstream authenticity check.
- Ubuntu 24.04 host, `clang-18`, `clang++-18`, `ld.lld-18`, GNU Make, Python 3, and the .NET 10 SDK/runtime. `DOTNET_ROLL_FORWARD=Major` allows the older bundled `PkgTool.Core` to use the installed runtime.
- The bundled PkgTool also loads OpenSSL 1.1. The workflow builds OpenSSL 1.1.1w from its pinned upstream commit into a private temporary prefix and sets `LD_LIBRARY_PATH` only for that CI job. It does not replace Ubuntu's system OpenSSL; the compatibility library is for running this legacy packager and is not used to protect network services.

GitHub Actions provisions these dependencies in `.github/workflows/ps4-build.yml`. Toolchain and Actions references are pinned; the OpenOrbis archive is checksum-verified. `OO_PS4_TOOLCHAIN` must point to the extracted `OpenOrbis/PS4Toolchain` directory. Packages are homebrew FPKGs containing original project code and assets, not retail-signed Sony packages or commercial game data. Use only homebrew and content you are authorized to use.
