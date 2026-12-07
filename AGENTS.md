# AGENTS.md — `tev-gops-bench`

Developer and AI agent guidelines for working on `tev-gops-bench` (bare-metal Nintendo Wii / ATI Hollywood TEV & XF hardware benchmark).

## 1. Build & Environment

* **Toolchain:** `devkitPro` (`devkitPPC` + `libogc`) with `DEVKITPRO` exported.
* **Clean Build:** Always verify changes compile with zero warnings using `make clean && make -j$(nproc)`.
* **Host Utilities:** Assume Zsh, Python 3 (`zipfile`), `sed`, `perl`, and `gh` CLI are available; do **not** assume the standalone `zip` binary is installed.

## 2. Real-Hardware Accuracy First

* **Never Benchmark in Dolphin:** Dolphin's JIT and instant GPU execution produce meaningless throughput numbers. All GOPS, GFLOPS, MPoly/s, and GB/s metrics must come from real Wii hardware (`RVL-CPU-40` / 65nm Hollywood @ 243 MHz, Broadway @ 729 MHz).
* **No Fake Workloads:** Every benchmark pass must execute genuine, non-trivial ALU, texture, XF, or DMA operations verified against EFB readbacks (`GX_PeekARGB` / `GX_CopyTex`) so Hollywood cannot optimize out dead stages.

## 3. Hollywood GX & TEV Hardware Rules

* **Never Read Uninitialized `PREV`:** Real Hollywood silicon does **not** reset `GX_TEVPREV` between pixels (unlike Dolphin). Stage 0 must always initialize from a constant or register (`GX_CC_ZERO`, `GX_CC_HALF`, `GX_CC_C0`, or texture/konst).
* **Channel Control (`GX_SetNumChans`):** `GX_SetNumChans(0)` is safe for pure `GX_VA_POS` + `GX_VA_TEX0` geometry passes that do **not** emit `GX_VA_CLR0` or sample `GX_COLOR0A0`. Whenever vertex color attributes or color channels are active, set `GX_SetNumChans(1)` so the XF-to-PE interface never mismatches expected color words and hangs the Command Processor (CP).
* **Disable EFB Dithering for Exact Math:** Call `GX_SetDither(GX_FALSE)` during integer/carry-propagation TEV tests to prevent ±1 LSB rounding noise on RGB8 EFB outputs.
* **Cache Coherency:** Always pair `GX_CopyTex` readbacks with `GX_PixModeSync()`, `GX_DrawDone()`, and `DCInvalidateRange()` before Broadway reads destination buffers.

## 4. Release Packaging (`build-D-M-YYYY-HH-MM-SS`)

* Build fresh `.dol` and `.elf` binaries with `make clean && make -j$(nproc)`.
* Generate the timestamped tag with no leading zeros on day or month:
  ```zsh
  TAG="build-\$(date +'%-d-%-m-%Y-%H-%M-%S')"
  ```
* Update `<release_date>` inside `hbc/apps/tev_gops_bench/meta.xml` (`YYYYMMDDHHMMSS`), copy `tev_gops_bench.dol` to `hbc/apps/tev_gops_bench/boot.dol`, and archive `hbc/apps` using Python's `zipfile` module (`tev_gops_bench_hbc.zip`).
* Publish all three release assets (`tev_gops_bench.dol`, `tev_gops_bench.elf`, and `tev_gops_bench_hbc.zip`) via `gh release create "$TAG"`.
