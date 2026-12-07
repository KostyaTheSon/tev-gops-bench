# AGENTS.md — `tev-gops-bench`

Developer and AI agent guidelines for working on `tev-gops-bench` (bare-metal Nintendo Wii / ATI Hollywood TEV & XF hardware benchmark).

## 1. Premise & Environment Detection
* **Core Thesis:** *"The Wii was never weak - just the developers used it as a texture blender."*
* **Dynamic Shell & OS Detection:** Before outputting terminal commands, check the user's active shell and OS (e.g., via `echo $SHELL`, `uname -s`, or user context). Format commands, escaping, and packaging steps for their actual environment rather than assuming a single shell or installed binary.
* **Toolchain:** `devkitPro` (`devkitPPC` + `libogc`) with `DEVKITPRO` exported. Always build from the repository root (`make clean && make -j$(nproc)`), never inside `source/`.

## 2. Real-Hardware Accuracy First
* **Never Benchmark in Dolphin:** Dolphin's JIT and host-GPU shader translation produce meaningless throughput numbers. All GOPS, GFLOPS, MPoly/s, MPix/s, and GB/s metrics must come from real Wii hardware (`RVL-CPU-40`: 65nm Hollywood @ 243 MHz, Broadway @ 729 MHz).
* **True Register-Level Isolation:** Every benchmark probe must configure distinct hardware state (e.g., `GX_TEXMAP_NULL` for no-texture ALU, `GX_CA_ZERO` pass-through for color-only ALU, `GX_SetTevAlphaOp` for dual-ALU VLIW saturation) rather than duplicating identical register setups with different math multipliers.
* **Clean Measurement Isolation:** Call `updateProgress(...)` before each benchmark pass so `GX_DrawDone()` + `VIDEO_WaitVSync()` drains the GP FIFO and finishes VI scanout DMA before `t0 = gettime()`.

## 3. Hollywood GX & TEV Hardware Rules (Verified on Silicon)
* **Channel & TexGen Control (`GX_SetNumChans` / `GX_SetNumTexGens`):** Never set both `GX_SetNumChans(0)` and `GX_SetNumTexGens(0)` when drawing `quad_dl` (`GX_VA_POS` + `GX_VA_TEX0`)—on real Hollywood silicon this desyncs the Command Processor (CP) and hangs `GX_DrawDone()` indefinitely. Always keep `GX_SetNumChans(1)` and `GX_SetNumTexGens(1)` (or `2` for dual-tex) active when drawing `quad_dl`, and disable TEV texture fetches via `GX_TEXMAP_NULL` / `GX_TEXCOORDNULL` instead.
* **Vertex Descriptors & Cache Coherency:** Always call `GX_ClearVtxDesc()` and `GX_SetVtxDesc(...)` *before* `GX_BeginDispList(...)`, and call `DCFlushRange(...)` immediately after `GX_EndDispList()`. Restore `POS + TEX0` descriptors after XF T&L passes.
* **Function Naming:** `libogc` uses `GX_SetIndTexMatrix(...)`, not Nintendo SDK's `GX_SetIndTexMtx(...)`.
* **Never Read Uninitialized `PREV`:** Real Hollywood silicon does not reset `GX_TEVPREV` between pixels. Stage 0 must initialize from a constant or register (`GX_CC_ZERO`, `GX_CC_HALF`, `GX_CC_C0`, or texture/konst).
* **Disable EFB Dithering for Exact Math:** Call `GX_SetDither(GX_FALSE)` during integer/carry-propagation TEV tests to prevent ±1 LSB rounding noise.
* **Readback Sync:** Pair `GX_CopyTex` readbacks with `GX_PixModeSync()`, `GX_DrawDone()`, and `DCInvalidateRange()` before Broadway reads destination buffers.

## 4. Display & Release Packaging (`build-D-M-YYYY-HH-MM-SS`)
* **Pixel Units:** Always use `MPix/s` or `GPix/s` (never `MP/s`). Auto-scale any `GPix/s` or `GFLOPS` result `< 1.0` by `× 1000` into `MPix/s` or `MFLOPS` so no `0.xx` values appear on screen.
* **Screen Fit (`640×480` Console):** Keep result rows between rows `3` and `18` (`3 + i`) with `\x1b[2J\x1b[1;1H` so all tests fit on one screen without scrolling.
* **Timestamped Releases:** Do not use semantic versions (`v1.0`). Generate a live timestamp tag (`build-D-M-YYYY-HH-MM-SS` with title `Build of D-M-YYYY HH:MM:SS`), support `wiiload tev_gops_bench.dol` as well as Homebrew Channel packaging if `hbc/apps/tev_gops_bench` exists, and publish via `gh release create`.
