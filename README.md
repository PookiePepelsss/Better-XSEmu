<div align="center">

# NovaEmu

**A Windows launcher for console games you own: Xbox Series X|S (GDK) games with VIctory-based runners, PS5 games with KytyPS5.**

**[Download NovaEmu](https://github.com/PookiePepelsss/Better-XSEmu/releases)**

[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue)](LICENSE)
[![Launcher: Qt 6](https://img.shields.io/badge/launcher-Qt%206-41CD52?logo=qt)](launcher/README.md)
[![Core: Rust](https://img.shields.io/badge/core-Rust-orange?logo=rust)](core/Cargo.toml)
[![Platform: Windows x64](https://img.shields.io/badge/platform-Windows%20x64-0078D6)](#requirements)
[![Status: experimental](https://img.shields.io/badge/status-experimental-red)](#status)

</div>

NovaEmu is one app for your library. You add your game folders, and it finds every game in them.
For each game you can choose which runner plays it. The launcher installs runners when you ask, lets you
pick a runner's version, warms up shaders before you play, and keeps itself up to date.

![NovaEmu Library page with the Jump back in banner and the game grid](assets/readme/launcher-library.png)


## Contents

- [Get started](#get-started)
- [Runners](#runners)
- [PS5 games](#ps5-games)
- [Status](#status)
- [Requirements](#requirements)
- [Build and test](#build-and-test)
- [Repository layout](#repository-layout)
- [Credits and licence](#credits-and-licence)
- [Legal](#legal)

## Get started

1. Download `NovaEmu-Setup.exe` from
   [Releases](https://github.com/PookiePepelsss/Better-XSEmu/releases) and run it. It unpacks to
   `%LOCALAPPDATA%\Programs\XSEmu` and starts the launcher; run it again to update in place.
   (The same files are in `XSEmuLauncher-windows.zip` if you'd rather extract them yourself.)
2. Xbox games run with **XCL Nova**, which is built in, so they work without installing anything
   else. Foxhound, jaxe and ReVIctory can be installed from **Runners**. Open the launcher later from
   `%LOCALAPPDATA%\Programs\XSEmu\XSEmuLauncher\bin\XSEmuLauncher.exe`.
3. Add a folder that holds unpacked games you dumped from your own console, then play from
   **Library**.
4. For PS5 games, open **Runners** and install **KytyPS5** first. PS5 games always use it.

The launcher recognises a game folder by what it contains:

| Platform | Folder contains | Runs with |
|---|---|---|
| Xbox Series X\|S | `MicrosoftGame.config` | XCL Nova (default), Foxhound, jaxe or ReVIctory |
| PS5 | `eboot.bin` and `sce_sys/param.json` | KytyPS5 |

## Runners

| Runner | Games | Install | What it is |
|---|---|---|---|
| **XCL Nova** | Xbox | Built in | The default. Our build of [XCL](https://github.com/xcl-dev/xcl), a compatibility layer for the wider Series GDK catalogue rather than one title, with fixes on top (see [`nova/NOVA.md`](nova/NOVA.md)). |
| **[Foxhound](https://github.com/readmet3xt-lab/foxhound)** | Xbox | Release download | NVIDIA RTX and AMD Radeon, with DLSS or FSR (their SDKs are separate downloads). Developed on NVIDIA. |
| **[jaxe](https://github.com/eikkapine/jaxe)** | Xbox | Release download | AMD Radeon, tuned for steady frame pacing. Started directly, without its own launcher's per-PC tuning. |
| **[ReVIctory](https://github.com/ReTerryDavis/ReVIctory)** | Xbox | Built from source | AMD RDNA 4 (Radeon RX 9070 XT), aiming for a steady 30 fps, with FSR. Needs Rust and the Visual Studio C++ tools. |
| **KytyPS5** | PS5 | Release download | [KytyPS5](https://github.com/KytyPS5/KytyPS5), a PlayStation 5 translation layer that uses Vulkan. |

Each downloaded runner is checked against its published SHA-256 before it is installed. To switch a
runner to a newer or older version, use the version picker on its card in **Runners**. The launcher keeps the copy you were
using, so you can roll back with one click.

XCL Nova is the default on every GPU. Foxhound, jaxe and ReVIctory are VIctory forks, each developed
or tested against one title. VIctory-NVIDIA was removed after its repository was blocked by a DMCA
notice on 2026-12-01.

Launcher settings that reach the VIctory forks: **Start games in** (fullscreen), **Scaling** (stretch),
the **Frame rate overlay**, the **D3D12 adapter** and **Keyboard and mouse as gamepad**. Warm-up
progress is read from the file `warm` records each built pipeline in, so the bar keeps moving
between the lines it prints. How well a title runs is up to each runner.

Anything you add as a **custom runner** (a GitHub fork) is built from source on your PC.

## PS5 games

PS5 support comes from [KytyPS5](https://github.com/KytyPS5/KytyPS5). The launcher installs and
updates KytyPS5, finds your PS5 games and starts them.

- **Adding games.** Put each game in its own folder, unpacked as dumped from your console, with
  `eboot.bin` at the top and `sce_sys/param.json` beside it. Add the folder that holds them in
  **Settings**, just like Xbox games. Each game's name, title ID (for example `PPSA01234`) and version are
  read from `param.json`.
- **Runner.** A PS5 game always runs with KytyPS5. On a PS5 game's page, the **Runs with** list shows
  only PS5 runners. An Xbox game's list shows only Xbox runners, so you can't pick the wrong one by
  accident.
- **Per-game settings.** On the game's page, under KytyPS5:

  | Setting | Choices | KytyPS5 option |
  |---|---|---|
  | Present mode | Mailbox (default), Fifo (vsync), Immediate | `--present-mode` |
  | Window size | 720p (default), 1080p, 1440p, 4K | `--screen-width` / `--screen-height` |
  | Fullscreen | Off, On (borderless) | `--fullscreen` |

- **Versions.** KytyPS5 publishes builds often. Pick any release with the version picker on its card
  in **Runners**. The copy you replaced is kept so you can roll back.
- **Not available for PS5 games yet:**
  - shader warm-up and pre-cache (KytyPS5 has no pre-cache command)
  - the Xbox console, display mode and raytracing choices (they apply to Xbox games only)
  - save transfer between runners

## Status

NovaEmu is experimental research software. Expect crashes, missing features and rendering errors. This
repository makes no claims about whether any title works. KytyPS5 publishes
[its own compatibility list](https://github.com/KytyPS5/KytyPS5).

## Requirements

- Windows 10 or 11, x64.
- **Xbox runners:** a D3D12 GPU with Shader Model 6.6 and mesh shaders, and 16 GB of RAM at least
  (32 GB recommended). DLSS needs an NVIDIA RTX GPU and NVIDIA's DLLs; FSR needs AMD's FidelityFX DLLs.
- **KytyPS5:** a GPU with Vulkan drivers.
- Games you own and dumped yourself. See [Legal](#legal).

## Build and test

The launcher (Qt 6.8, CMake, Ninja, MSVC). There is a full guide in [launcher/README.md](launcher/README.md#build).

```powershell
cmake -S launcher -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build build
cmake --install build --prefix dist
```

Add `-DXSEMU_LAUNCHER_TESTS=ON -DXSEMU_FAKE_EMULATOR=ON` to build the launcher tests, then run
`ctest` in the build folder.

XCL Nova, from `nova/` (shipped as `core\XCLNova.exe`):

```powershell
cd nova
cargo build --release --locked -p xcl --bin xcl            # target\release\xcl.exe
cargo test --release --locked -p xcl --lib
```

The VIctory source tree in `core/` builds with Rust (the toolchain is pinned in
`core/rust-toolchain.toml`); the launcher no longer ships it:

```powershell
cd core
cargo build --release --locked -p victory --bin victory   # target\release\victory.exe
cargo test --release --locked --workspace
```

## Repository layout

| Path | Contents |
|---|---|
| [`launcher/`](launcher/) | NovaEmu, the Qt desktop app: library, runners, settings, saves and updates. |
| [`nova/`](nova/) | XCL Nova: upstream XCL with this project's fixes. [`nova/NOVA.md`](nova/NOVA.md) lists the base commit and each change. |
| [`core/`](core/) | A VIctory source tree with this fork's fixes (formerly built as XSEmu Nova; no longer shipped). See [UPSTREAM.md](UPSTREAM.md). |
| `crates/`, `tests/` | The earlier XCL-based Core. The launcher no longer runs it; it is kept for reference and for its history. |
| `docs/` | Design notes. |
| `scripts/`, `tools/` | Build and test helpers. |

## Credits and licence

- **Foxhound**, **jaxe** and **ReVIctory** are separate GPL-3.0 VIctory forks by their own authors; the launcher
  downloads or builds their official sources, and nothing of theirs is bundled.
- **XCL Nova** is built on [XCL](https://github.com/xcl-dev/xcl) by the xcl-dev contributors (GPL-3.0-or-later),
  which NovaEmu itself also started from.
- **KytyPS5** is a separate GPL-2.0 project by its own authors. The launcher downloads their
  official release, and nothing of theirs is bundled.

NovaEmu is licensed under [GPL-3.0-or-later](LICENSE). Third-party sources and their licences are listed
in [THIRD_PARTY.md](THIRD_PARTY.md). Code ported from another project carries a provenance note in the
file.

## Legal

NovaEmu is not affiliated with or endorsed by Microsoft, Sony, NVIDIA or AMD. Xbox is a trademark of
Microsoft. PlayStation and PS5 are trademarks of Sony Interactive Entertainment.

- This repository contains no game files, console firmware, SDK headers or binaries, keys or dumps.
  Do not commit or share any of them.
- Use NovaEmu only with games you own and dumped from your own console.
- NovaEmu does not decrypt packages and does not bypass DRM.
- Game code runs natively on your PC and is not sandboxed. Run only games you trust.
