# XCL Nova

XCL Nova is this project's build of [XCL](https://github.com/xcl-dev/xcl), the Xbox Series
compatibility layer by the xcl-dev contributors (GPL-3.0-or-later). The launcher ships it as
`core\XCLNova.exe` and runs Xbox games with it by default.

## Base

Imported from upstream `main` at
[`1c8b5514`](https://github.com/xcl-dev/xcl/commit/1c8b551475e1e7bfe48f94448492a4c3544a2e0f)
(2026-12-01), without its history. Upstream's own files (`README.md`, `LICENSE`, `AGENTS.md`,
`CONTRIBUTING.md`, `HANDOFF.md`, `THIRD_PARTY.md`) are kept unchanged.

## Changes on top of upstream

| Upstream issue | Change | Where |
|---|---|---|
| [#3520](https://github.com/xcl-dev/xcl/issues/3520) | `XCL_RDNA_FLOAT=0` gets its own translation-cache identity and keys the warm list, so a run with it off no longer loads translations made with it on (and the other way round). The default identity is unchanged, so existing caches stay valid. | `crates/xcl/src/gpu/recomp/pso.rs`, `crates/xcl/src/shaders.rs`, `crates/xcl/src/gpu/dxil/mod.rs` |
| [#3465](https://github.com/xcl-dev/xcl/issues/3465) | Two first callers for one device share one ABI root signature: the published one is checked again under the lock. | `crates/xcl/src/hle/d3d12x/real.rs` |

Each change has a unit test beside it.

## Building

```powershell
cd nova
cargo build --release --locked -p xcl --bin xcl    # target\release\xcl.exe, shipped as core\XCLNova.exe
cargo test --release --locked -p xcl --lib
```

## Moving to a newer upstream

Replace `nova/` with a newer upstream snapshot (`git archive`), then carry the rows of the table
above that upstream has not fixed itself, and update the base commit here.
