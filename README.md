# Wii Full Silicon Suite (`tev-gops-bench`)

> **"The Wii was never weak - just the developers used it as a texture blender."**

Bare-metal hardware benchmark suite for the **Nintendo Wii** (**IBM Broadway @ 729 MHz** + **ATI Hollywood GX @ 243 MHz**), built with `devkitPPC` and `libogc`. Instead of treating Hollywood's **Texture Environment Unit (TEV)** as a basic fixed-function combiner, this suite saturates all **16 VLIW stages** (parallel **Color ALU + Alpha ALU**), **4× Indirect Texture warp units**, **XF hardware skinning + 8-light T&L**, **1T-SRAM EFB-to-MEM2 DMA**, and **Broadway Paired Singles** directly on real console silicon.

## Real Hardware Results (`RVL-CPU-40` @ 243 MHz GPU / 729 MHz CPU)

| # | Compute Engine / Benchmark Kernel | Elapsed Time | Throughput Rate | Compute / Effective Score | Theoretical Peak | Silicon Efficiency |
| :-: | :--- | :---: | :---: | :---: | :---: | :---: |
| **1** | **TEV Pure ALU (`32 ops/stage`)** | `1309.80 ms` | `60.0 MPix/s` | **`30.74 GOPS`** | `31.104 GOPS` | **98.8%** |
| **2** | **TEV Full Pipe (`64 ops/stage`, Color ALU)** | `1309.80 ms` | `60.0 MPix/s` | **`61.48 GOPS`** | `62.208 GOPS` | **98.8%** |
| **3** | **Dual-Tex TMEM (`2× IA8` samplers)** | `1306.18 ms` | `60.2 MPix/s` | **`61.65 GOPS`** | `62.208 GOPS` | **99.1%** |
| **4** | **EFB Alpha-Blend RMW (`GX_BM_BLEND`)** | `1309.80 ms` | `60.0 MPix/s` | **`61.48 GOPS`** | `62.208 GOPS` | **98.8%** |
| **5** | **XF Skin + NBT + 8 HW Lights (`T&L`)** | `707.64 ms` | `3.0 MV/s` | **`1.25 GFLOPS`** | `1.35 GFLOPS` | **92.6%** |
| **6** | **Broadway Paired Singles FMA (`ps_madd`)** | `0.36 ms` | `N/A` | **`2.91 GFLOPS`** | `2.916 GFLOPS` | **99.8%** |
| **7** | **Broadway Dual-Issue Integer (`IU1 + IU2`)** | `0.77 ms` | `N/A` | **`1.36 GIOPS`** | `1.458 GIOPS` | **93.3%** |
| **8** | **Raw 1-Stage Fillrate (Color Update OFF)** | `1465.46 ms` | `429.3 MPix/s` | **`429.32 MPix/s`** | `972.0 MPix/s` (bus-limited) | **44.2%** |
| **9** | **TEV + 4× Indirect Texture Warp (`3×2` mtx)** | `2131.95 ms` | `36.9 MPix/s` | **`4.13 GOPS`** | `4.18 GOPS` | **98.8%** |
| **10** | **EFB (`1T-SRAM`) → MEM2 (`GDDR3`) Copy DMA** | `32.91 ms` | `2279.1 MB/s` | **`2.39 GB/s`** | `3.90 GB/s` (GDDR3 peak) | **61.3%** |
| **11** | **16-Stage Fillrate (Effective Stage Pixels)** | `1309.80 ms` | `60.0 MPix/s` | **`960.67 MPix/s`** | `972.0 MPix/s` | **98.8%** |
| **12** | **Non-Raw Shaded Fillrate (4-Stg + Z24 + Blend)** | `1322.96 ms` | `237.8 MPix/s` | **`951.12 MPix/s`** | `972.0 MPix/s` | **97.9%** |
| **13** | **Full Dual-ALU Saturation (`Color + Alpha`)** | `1309.80 ms` | `60.0 MPix/s` | **`122.97 GOPS`** | `124.416 GOPS` | **98.8%** |

## Key Architectural Takeaways

* **Zero-Penalty Dual-ALU VLIW (`122.97 GOPS`):** Running all 16 stages with both the **3-lane Color ALU** (`GX_SetTevColorOp`) and **1-lane Alpha ALU** (`GX_SetTevAlphaOp`) active takes the exact same **`1309.80 ms` (`60.0 MPix/s`)** as running the Color ALU alone (Tests 2 vs. 13). Most Wii games left the Alpha combiner idle, throwing away half of TEV's parallel datapath.
* **98.8%–99.1% Stage Scaling:** Going from 1 stage (`429.3 MPix/s` rasterizer/tile limit) to 16 stages yields **`960.67 MPix/s`** of effective stage-shaded throughput—hitting **98.8%** of the theoretical `243 MHz × 4 pipes = 972 MStages/s` ceiling.
* **Real-World Shaded Fillrate (`951.12 MPix/s` effective):** Even with a 4-stage textured + lit shader, 24-bit Z-buffer read/write (`GX_PF_RGB8_Z24`), and EFB alpha blending enabled (Test 12), Hollywood sustains **`237.8 MPix/s`** (**~3.96 million shaded pixels per 60 Hz frame**, or over **12×** a full `640×480` framebuffer every frame).
* **High-Speed 1T-SRAM EFB DMA (`2.39 GB/s`):** Copying rendered compute/color tiles out of embedded 1T-SRAM EFB into main GDDR3 memory via `GX_CopyTex` sustains **`2,279.1 MB/s`**, enabling microsecond GPGPU readbacks.

## Building

Requires [devkitPro](https://devkitpro.org) (`devkitPPC` and `libogc`) with `$DEVKITPRO` exported:

```sh
make -j\$(nproc)
```

Load `tev_gops_bench.dol` via the **Homebrew Channel** on real Wii hardware (Dolphin emulates GX on host PC shaders and will not reflect real Hollywood silicon timings).
