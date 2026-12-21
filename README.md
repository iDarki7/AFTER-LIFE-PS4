# AFTER LIFE: CITY OF SHADOWS — Phase 01

A small native PS4 homebrew prototype built with the community-maintained OpenOrbis toolchain. Phase 01 is deliberately limited to a top-down city scene, basic movement, controller input, and a following camera.

## Phase 01 controls

- DualShock 4 left stick or D-pad: move.
- Options: exit.
- Keyboard arrows / WASD and Escape are also handled as a development fallback.

The renderer draws a deterministic, low-detail city grid in software. The camera follows the player; there are no game assets or external content in this phase.

## Reproducible build inputs

- OpenOrbis PS4 Toolchain **v0.5.4**, LLVM 18 bundle. The workflow verifies the published SHA-256 `3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526` before extraction.
- OpenOrbis SDL2 PS4 port **v1.0**, downloaded from its versioned GitHub release. Its release does not publish an asset digest; CI records the downloaded archive's SHA-256 in the build artifact, but that recorded digest is not an upstream authenticity check.
- Ubuntu 24.04 host, `clang-18`, `clang++-18`, `ld.lld-18`, GNU Make, Python 3, and the .NET 10 SDK/runtime. `DOTNET_ROLL_FORWARD=Major` allows the older bundled `PkgTool.Core` to use the installed runtime.
- The bundled PkgTool also loads OpenSSL 1.1. The workflow builds OpenSSL 1.1.1w from its pinned upstream commit into a private temporary prefix and sets `LD_LIBRARY_PATH` only for that CI job. It does not replace Ubuntu's system OpenSSL; the compatibility library is for running this legacy packager and is not used to protect network services.

GitHub Actions provisions these dependencies in `.github/workflows/ps4-build.yml`. Toolchain and Actions references are pinned; the OpenOrbis archive is checksum-verified. `OO_PS4_TOOLCHAIN` must point to the extracted `OpenOrbis/PS4Toolchain` directory.

## Local build

On a Linux host with the dependencies above installed and SDL2 PS4 port v1.0 extracted into the toolchain's `include/` and `lib/` directories:

```sh
export OO_PS4_TOOLCHAIN=/absolute/path/to/OpenOrbis/PS4Toolchain
make check-toolchain
make eboot
make package
make validate
```

`make validate` runs the bundled `PkgTool.Core pkg_validate` against the generated package and writes a SHA-256 sidecar. `make clean` removes generated build output.

## CI output and limits

Pushes and manual workflow runs compile `src/main.cpp`, convert the linked ELF to the PS4 EBOOT format, create the GP4/SFO package inputs, build an FPKG with `PkgTool.Core`, validate the package structure, and upload the `.pkg` plus digest as a 30-day Actions artifact. The artifact is a homebrew package for original project code; it is not a retail-signed Sony package and contains no commercial game data.

Package validation is not a PS4 installation or runtime test. This checkout has not yet been tested on a physical PS4, including firmware 12.02, and no successful build is claimed until the workflow completes. Installing or launching it requires a compatible homebrew environment on the console. Use only homebrew and content you are authorized to use.
