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
| [#3220](https://github.com/xcl-dev/xcl/issues/3220) | One cold driver build per compute pipeline: a second caller of the same key waits for the first and takes its blob instead of compiling again (`KeyedFlight`). Other keys never wait; a failed or panicking build releases the key. | `crates/xcl/src/hle/d3d12x/real.rs` |
| [#3166](https://github.com/xcl-dev/xcl/issues/3166) | A closed standby is recorded empty on a private allocator before it can be submitted, so a failed mid-list split no longer removes the device. Carried from upstream PR [#3167](https://github.com/xcl-dev/xcl/pull/3167) by KOLESNiii at `57e0e5c3`. | `crates/xcl/src/hle/d3d12x/list_x.rs` |
| [#3574](https://github.com/xcl-dev/xcl/issues/3574) | Direct DXIL pixel shaders run through `s_cbranch_execz` skips with EXEC 0 on NVIDIA (wave32), so pixels a skipped block should write are no longer left unwritten. Carried from upstream PR [#3591](https://github.com/xcl-dev/xcl/pull/3591) by Royalflamejlh at `f6a07c87`, merged by hand beside the #3520 lines. | `crates/xcl/src/gpu/dxil/`, `crates/xcl/src/gpu/recomp/`, `crates/xcl/src/gpu/adapter.rs` |
| [#3489](https://github.com/xcl-dev/xcl/issues/3489) | A new texture leaves the undefined layout from its creation state, so barriers no longer drop its first transition. Carried from upstream PR [#3527](https://github.com/xcl-dev/xcl/pull/3527) by afpruivo at `0d61b2c2`. | `crates/xcl/src/hle/d3d12x/` |
| [#3204](https://github.com/xcl-dev/xcl/issues/3204) | Descriptor heap binding lists are kept inline: no allocation for the usual view and sampler pair. Carried from upstream PR [#3206](https://github.com/xcl-dev/xcl/pull/3206) by mokkamokacaffe at `53c5db79`. | `crates/xcl/src/hle/d3d12x/heap_bindings.rs`, `console_list.rs`, `list_x.rs` |
| [#3073](https://github.com/xcl-dev/xcl/issues/3073) | Resizable BAR: XCL's own upload buffers that the CPU only writes (the texture staging buffer, the sparse staging ring and its zero buffer) go to `GPU_UPLOAD` video memory while the adapter's budget has room, so the GPU reads them without crossing the bus. Ported from XSEmu's XCL fork (`crates/xcl/src/gpu/rebar.rs`). `XCL_REBAR=0` turns it off; `XCL_REBAR=sparse,textures` picks the kinds. | `crates/xcl/src/gpu/rebar.rs`, `gpu/texture.rs`, `hle/d3d12x/sparse.rs`, `hle/d3d12x/real.rs` |
| [#3568](https://github.com/xcl-dev/xcl/issues/3568) | `XCL_UMA_DRIVER=mixed` ranges are fitted to the coherent window actually made: one cut off by the window's end is left out, and a CUSTOM tail under 256 MB joins the last range, instead of a crash before the first frame. | `crates/xcl/src/hle/d3d12x/uma_driver.rs` |
| [#3441](https://github.com/xcl-dev/xcl/issues/3441) | Completed PSO generation pins are swept when nothing new is pinned, so released two-pass pipelines take their state with them. Carried from upstream PR [#3185](https://github.com/xcl-dev/xcl/pull/3185) by afpruivo at `0cd75eae`. | `crates/xcl/src/hle/d3d12x/list_x.rs`, `crates/xcl/src/hle/d3d12x/pso_async.rs` |
| [#3269](https://github.com/xcl-dev/xcl/pull/3269) regression | Direct DXIL f32 compares test for NaN explicitly again: AMD drivers answer `fcmp one` as `une` and merge ordered/unordered pairs, which gave wrong shader branches. Carried from upstream PR [#3539](https://github.com/xcl-dev/xcl/pull/3539). | `crates/xcl/src/gpu/dxil/lower_valu.rs` |
| — | Direct DXIL 32- and 64-bit atomic float min/max leave memory unchanged on a NaN operand. Carried from upstream PR [#3283](https://github.com/xcl-dev/xcl/pull/3283). | `crates/xcl/src/gpu/dxil/lower_mem.rs`, `core_tests.rs` |
| — | DirectStorage decompresses file-backed zlib requests on its 4-worker pool by default (`XCL_DSTORAGE_PARALLEL_DECOMPRESS=0` turns it off). Carried from upstream PR [#3325](https://github.com/xcl-dev/xcl/pull/3325). | `crates/xcl/src/hle/dstorage/parallel.rs` |
| — | `xcl shaders` opts out of EcoQoS execution-speed throttling, so hybrid CPUs keep it off the E-cores only. Carried from upstream PR [#2777](https://github.com/xcl-dev/xcl/pull/2777), merged by hand. | `crates/xcl/src/shaders.rs` |
| — | The direct-DXIL optimizer's value numbering, CFG walks and hoisting allocate less. Carried from upstream PR [#3646](https://github.com/xcl-dev/xcl/pull/3646); its `dispatch_plan` hunk is absent from this base. | `crates/xcl/src/gpu/dxil/` |
| — | Shader preparation workers adapt to the PC: the work is cut into slices (logical processors less two, at most 32), and each worker starts only once the last has had 3 s to grow and one more still leaves a fifth of the RAM (at least 4 GB) and 8 GB of commit to the rest of the system. They run below normal priority. `XCL_PREPARE_WORKERS` still sets the slices. | `crates/xcl/src/shaders.rs`, `crates/xcl/src/host.rs` |
| — | `xcl shaders --precompile` and `pso-precompile` start each job only while the free RAM covers a fifth of the RAM (at least 4 GB) plus 1 GB per running job; one job always runs. Commit alone counts the page file. | `crates/xcl/src/gpu/recomp/dxc.rs`, `crates/xcl/src/shaders.rs` |
| — | The shipped `XCLNova.exe` is built with `--profile dist`: fat LTO and one codegen unit. | `Cargo.toml` |

Each change has a unit test beside it.

## Building

```powershell
cd nova
cargo build --profile dist --locked -p xcl --bin xcl   # target\dist\xcl.exe, shipped as core\XCLNova.exe (whole-program optimised)
cargo test --release --locked -p xcl --lib
```

## Moving to a newer upstream

Replace `nova/` with a newer upstream snapshot (`git archive`), then carry the rows of the table
above that upstream has not fixed itself, and update the base commit here.
