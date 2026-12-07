# Wii Full Silicon Suite (`tev-gops-bench`)

> "The Wii was never weak - just the developers used it as a texture blender."

Bare-metal benchmark suite for **Nintendo Wii** (`IBM Broadway 729 MHz` + `ATI Hollywood GX 243 MHz`) built with `devkitPPC` and `libogc`.

## Real Hardware Results (`RVL-CPU-40`)

| # | Test | Time | Rate | Score | Peak | Eff. |
| :-: | :--- | :---: | :---: | :---: | :---: | :---: |
| **1** | **TEV Pure ALU (`32/st`)** | `1309.80 ms` | `60.0 MPix/s` | **`30.74 GOPS`** | `31.10 GOPS` | `98.8%` |
| **2** | **TEV Full Pipe (`64/st`, Color ALU)** | `1309.80 ms` | `60.0 MPix/s` | **`61.48 GOPS`** | `62.21 GOPS` | `98.8%` |
| **3** | **Dual-Tex TMEM (`2× IA8`)** | `1306.18 ms` | `60.2 MPix/s` | **`61.65 GOPS`** | `62.21 GOPS` | `99.1%` |
| **4** | **EFB Alpha-Blend RMW** | `1309.80 ms` | `60.0 MPix/s` | **`61.48 GOPS`** | `62.21 GOPS` | `98.8%` |
| **5** | **XF Raw Strip Peak** | `43.15 ms` | `48.6 MPoly/s` | **`1.17 GFLOPS`** | `1.35 GFLOPS` | `86.7%` |
| **6** | **XF Skin + 8 HW Lights** | `569.56 ms` | `3.7 MV/s` | **`940.0 MFLOPS`** | `1.35 GFLOPS` | `69.6%` |
| **7** | **XF Skin + NBT + 8 TexGens** | `431.49 ms` | `4.9 MV/s` | **`1.20 GFLOPS`** | `1.35 GFLOPS` | `88.9%` |
| **8** | **XF All Combined (`T&L`)** | `707.64 ms` | `3.0 MV/s` | **`1.25 GFLOPS`** | `1.35 GFLOPS` | `92.6%` |
| **9** | **Broadway PS FMA Peak** | `0.36 ms` | `N/A` | **`2.91 GFLOPS`** | `2.92 GFLOPS` | `99.8%` |
| **10** | **Broadway Dual-INT (`IU1+2`)** | `0.76 ms` | `N/A` | **`1.37 GIOPS`** | `1.46 GIOPS` | `93.8%` |
| **11** | **Raw 1-Stage Fillrate** | `1465.46 ms` | `429.3 MPix/s` | **`429.32 MPix/s`** | `972.0 MPix/s` | `44.2%` |
| **12** | **TEV + 4× IndTex Warp** | `2131.87 ms` | `36.9 MPix/s` | **`4.13 GOPS`** | `4.18 GOPS` | `98.8%` |
| **13** | **EFB → MEM2 Copy DMA** | `32.91 ms` | `2279.2 MiB/s` | **`2.39 GB/s`** | `3.90 GB/s` | `61.3%` |
| **14** | **16-Stage Fillrate** | `1309.80 ms` | `60.0 MPix/s` | **`960.67 MPix/s`** | `972.0 MPix/s` | `98.8%` |
| **15** | **Non-Raw Shaded Fillrate** | `1322.96 ms` | `237.8 MPix/s` | **`951.12 MPix/s`** | `972.0 MPix/s` | `97.9%` |
| **16** | **Full Dual-ALU Saturate (`Color+Alpha`)** | `1309.80 ms` | `60.0 MPix/s` | **`122.97 GOPS`** | `124.42 GOPS` | `98.8%` |

## Build & Run

```sh
make -j\$(nproc)
wiiload tev_gops_bench.dol
```
