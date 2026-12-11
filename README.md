# Wii Full Silicon Suite (`tev-gops-bench`)

> "The Wii was never weak - just the developers used it as a texture blender."

Bare-metal benchmark suite and silicon operation profiler for **Nintendo Wii** (`IBM Broadway 729 MHz` + `ATI Hollywood GX 243 MHz`) built with `devkitPPC` and `libogc`.

## Features
- **Decoupled Operation Reference (`kOpSpecs`)**: Every probe maps directly to its physical silicon unit and exact instruction/bus breakdown without hardcoded weights inside benchmark loops.
- **Interactive Dual-Page Console UI**: Press **`A`** on the Wii Remote or GameCube controller after a run to toggle between **Measured Scores** and **Hardware Ops Specification**.
- **Complete Memory Hierarchy Matrix**: Separates internal `eDRAM -> MEM1` (1T-SRAM) and `eDRAM -> MEM2` (DDR3) DMA bursts from `Broadway -> MEM1` and `Broadway -> MEM2` CPU cache-line streams.

## Real Hardware Results (`RVL-CPU-40`)

| # | Test | Time | Rate | Score | Peak | Eff. |
| :-: | :--- | :---: | :---: | :---: | :---: | :---: |
| **1** | **TEV Pure ALU (No Tex)** | `1299.93 ms` | `60.5 MPix/s` | **`30.97 GOPS`** | `31.10 GOPS` | `99.6%` |
| **2** | **TEV 1-Tex + Swap/Konst** | `1309.80 ms` | `60.0 MPix/s` | **`61.48 GOPS`** | `62.21 GOPS` | `98.8%` |
| **3** | **Dual-Tex TMEM (`2× IA8`)** | `1306.18 ms` | `60.2 MPix/s` | **`61.65 GOPS`** | `62.21 GOPS` | `99.1%` |
| **4** | **EFB Alpha-Blend RMW** | `1309.80 ms` | `60.0 MPix/s` | **`61.48 GOPS`** | `62.21 GOPS` | `98.8%` |
| **5** | **XF Raw Strip Peak** | `43.15 ms` | `48.6 MPoly/s` | **`1.51 GFLOPS`** | `1.75 GFLOPS` | `86.3%` |
| **6** | **XF Skin + 8 HW Lights** | `569.56 ms` | `3.7 MV/s` | **`960.95 MFLOPS`** | `1.38 GFLOPS` | `69.6%` |
| **7** | **XF Skin + NBT + 8 TexGens** | `431.49 ms` | `4.9 MV/s` | **`1.23 GFLOPS`** | `1.38 GFLOPS` | `89.1%` |
| **8** | **XF All Combined (`T&L`)** | `707.64 ms` | `3.0 MV/s` | **`1.27 GFLOPS`** | `1.38 GFLOPS` | `92.0%` |
| **9** | **Broadway PS FMA Peak** | `0.36 ms` | `N/A` | **`2.91 GFLOPS`** | `2.92 GFLOPS` | `99.8%` |
| **10** | **Broadway Dual-INT (`IU1+2`)** | `0.76 ms` | `N/A` | **`1.37 GIOPS`** | `1.46 GIOPS` | `93.8%` |
| **11** | **Raw 1-Stage Fillrate** | `1465.46 ms` | `429.3 MPix/s` | **`429.32 MPix/s`** | `972.0 MPix/s` | `44.2%` |
| **12** | **TEV + 4× IndTex Warp** | `2131.92 ms` | `36.9 MPix/s` | **`4.13 GOPS`** | `4.18 GOPS` | `98.8%` |
| **13** | **EFB → MEM1 Copy DMA** | `32.91 ms` | `2279.1 MiB/s` | **`2.39 GB/s`** | `3.89 GB/s` | `61.4%` |
| **14** | **Broadway PSQ Quantized** | `42.01 ms` | `0.2 GFLOPS` | **`0.80 GB/s`** | `1.94 GB/s` | `41.2%` |
| **15** | **Non-Raw Shaded Fillrate** | `1322.96 ms` | `237.8 MPix/s` | **`951.12 MPix/s`** | `972.0 MPix/s` | `97.9%` |
| **16** | **Full Dual-ALU Saturate (`Color+Alpha`)** | `1309.80 ms` | `60.0 MPix/s` | **`122.97 GOPS`** | `124.42 GOPS` | `98.8%` |
| **17** | **MEM1 1T-SRAM CPU Stream** | `231.20 ms` | `553.1 MiB/s` | **`0.58 GB/s`** | `1.94 GB/s` | `29.9%` |
| **18** | **MEM2 DDR3 CPU Stream** | `583.00 ms` | `219.3 MiB/s` | **`0.23 GB/s`** | `1.94 GB/s` | `11.9%` |
| **19** | **EFB → MEM2 Copy DMA** | `33.61 ms` | `2231.5 MiB/s` | **`2.34 GB/s`** | `3.89 GB/s` | `60.2%` |

## Hardware Operation Specification (`kOpSpecs`)

| # | Silicon Unit | Operation / Bus Breakdown |
| :-: | :--- | :--- |
| **1** | Hollywood TEV RGB ALU | `16x (3ch lerp + bias + scale) = 512 ops/px` |
| **2** | Hollywood TEV + 1×TMEM | `16x (TMEM fetch + channel swap + RGB ALU) = 1024 ops/px` |
| **3** | Hollywood TEV + 2×TMEM | `16x (2-ch TMEM + lerp + scale) = 1024 ops/px` |
| **4** | Hollywood TEV + eDRAM | `16x RGB ALU + eDRAM RMW alpha blend = 1024 ops/px` |
| **5** | XF Clip / Viewport | `21 Mtx3x4 + 4 Div + 6 Viewport = 31 FLOP/vtx` |
| **6** | XF Lighting Unit | `31 Pos + 54 NBT + 176 (4 Diff + 4 Spec Lights) = 261 FLOP/vtx` |
| **7** | XF TexCoord Unit | `31 Pos + 54 NBT + 168 (6× NRM MTX3x4 + 2× Bump) = 253 FLOP/vtx` |
| **8** | XF Full VLIW Engine | `31 + 54 + 168 + 176 (Full T&L Saturation) = 429 FLOP/vtx` |
| **9** | PPC 750CL Dual-PS | `16x ps_madd unroll (4 FLOP/inst) = 64 FLOP/iter` |
| **10** | PPC 750CL IU1 + IU2 | `16x add / rlwinm / xor (2 inst/cycle) = 16 IOPS/iter` |
| **11** | Hollywood ROP / eDRAM | `1x PassClr -> eDRAM (4 pixel pipes @ 243 MHz)` |
| **12** | Hollywood IndTex + TEV | `4x (6 Mtx2x3 + 2 UV) + 16x TEV = 112 ops/px` |
| **13** | Hollywood eDRAM → 1T-SRAM | `640x480x4B 4x4 tiled GX_CopyTex to MEM1` |
| **14** | PPC 750CL PSQ + L1 | `psq_l s16->f32 HW unpack (8B + 2 FLOP/iter)` |
| **15** | Z + Light + Tex + Blend | `Z-test + 1x HW Light + 4x Tex + EFB Alpha Blend` |
| **16** | Hollywood TEV RGB+Alpha | `16x (3ch RGB + 1ch Alpha ALU) = 2048 ops/px` |
| **17** | Broadway → MEM1 (64b FSB) | `2MB L2-bypass lfd/stfd + dcbz (32B cache line)` |
| **18** | Broadway → MEM2 (Arena2) | `2MB Arena2 lfd/stfd + dcbz (32B cache line)` |
| **19** | Hollywood eDRAM → DDR3 | `640x480x4B 4x4 tiled GX_CopyTex to MEM2` |

## Build & Run

```sh
make -j\$(nproc)
wiiload tev_gops_bench.dol
```
