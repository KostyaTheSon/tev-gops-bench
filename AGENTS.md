# AI Agent Manual (`tev-gops-bench`)

## 1. Environment & Shell Detection
- **Adapt to the User's Environment:** Before outputting terminal commands, check the user's active shell and OS (e.g., via `echo $SHELL`, `uname -s`, or conversation context). Format commands, pipes, and escaping specifically for their shell (`zsh`, `bash`, `fish`, PowerShell, etc.).
- **In-Place Edits Preferred:** Prefer targeted, in-place edits or concise scripts over dumping full file rewrites unless requested.

## 2. Core Thesis & Hardware Truth
- **Premise:** *"The Wii was never weak - just the developers used it as a texture blender."*
- **Target Hardware:** Nintendo Wii (`RVL-CPU-40`: IBM Broadway PowerPC 750CL @ 729 MHz + ATI Hollywood GX @ 243 MHz, 4 pixel pipelines, 16 TEV VLIW stages, 2 MB 1T-SRAM EFB, 1 MB TMEM, 64 MB GDDR3 MEM2).
- **Do Not Downplay TEV:** TEV is a 16-stage dual-ALU VLIW SIMD combiner (`Color ALU` + `Alpha ALU` running in parallel with zero extra cycle penalty, reaching `122.97 GOPS` / `960.67 MPix/s` effective stage throughput).

## 3. Build, Deploy & Release Rules
- **Build Root:** Always run `make` from the repository root where `Makefile` resides, never inside `source/`.
- **Deployment:** Support both network loading via `wiiload tev_gops_bench.dol` and standard SD/USB Homebrew Channel deployment (`apps/tev-gops-bench/boot.dol`), matching whichever method the user prefers.
- **Release Convention:** Do not use semantic versions (`v1.0`). Releases use build timestamps (`Build of D-M-YYYY HH:MM:SS` with tag `build-D-M-YYYY-HH-MM-SS`).

## 4. `libogc` GX Pitfalls (DO NOT VIOLATE)
- **Never Disable Vertex Channels on Display Lists:** Calling `GX_SetNumChans(0)` + `GX_SetNumTexGens(0)` before `GX_CallDispList(quad_dl, ...)` desyncs the Hollywood Command Processor (CP) and hangs `GX_DrawDone()` forever. Always keep `GX_SetNumChans(1)` and `GX_SetNumTexGens(1)` active when drawing `quad_dl`.
- **Function Naming:** `libogc` uses `GX_SetIndTexMatrix(...)`, NOT Nintendo SDK's `GX_SetIndTexMtx(...)`.
- **Clean Measurement Isolation:** Every new test MUST call `updateProgress(...)` beforehand, which executes `GX_DrawDone()` + `VIDEO_WaitVSync()` so VI scanout DMA and leftover FIFO commands never steal 1T-SRAM/MEM2 bandwidth from `t0 = gettime()`.

## 5. Display & Markdown Rules
- **Pixel Units:** Always label pixel rates as `MPix/s` or `GPix/s` (never `MP/s`).
- **No Leading `0.xx` in `GPix/s`:** If a `GPix/s` score is `< 1.0`, multiply by `1000.0` and format as `MPix/s` (e.g., `960.67 MPix/s`, never `0.96 GPix/s`).
- **Screen Fit (`640x480` Console):** Keep console output between rows `2` and `22` (`4 + i` spacing) so all tests and the exit prompt fit on a single screen without scrolling.
- **Keep Markdown Minimal:** `README.md` must stay concise, direct, and free of bloat.
