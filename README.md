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
| **5** | **XF Skin + NBT + 8 Lights** | `707.64 ms` | `3.0 MV/s` | **`1.25 GFLOPS`** | `1.35 GFLOPS` | `92.6%` |
| **6** | **Broadway PS FMA Peak** | `0.36 ms` | `N/A` | **`2.91 GFLOPS`** | `2.92 GFLOPS` | `99.8%` |
| **7** | **Broadway Dual-INT (`IU1+2`)** | `0.77 ms` | `N/A` | **`1.36 GIOPS`** | `1.46 GIOPS` | `93.3%` |
| **8** | **Raw 1-Stage Fillrate** | `1465.46 ms` | `429.3 MPix/s` | **`429.32 MPix/s`** | `972.0 MPix/s` | `44.2%` |
| **9** | **TEV + 4× IndTex Warp** | `2131.95 ms` | `36.9 MPix/s` | **`4.13 GOPS`** | `4.18 GOPS` | `98.8%` |
| **10** | **EFB → MEM2 Copy DMA** | `32.91 ms` | `2279.1 MB/s` | **`2.39 GB/s`** | `3.90 GB/s` | `61.3%` |
| **11** | **16-Stage Fillrate** | `1309.80 ms` | `60.0 MPix/s` | **`960.67 MPix/s`** | `972.0 MPix/s` | `98.8%` |
| **12** | **Non-Raw Shaded Fillrate** | `1322.96 ms` | `237.8 MPix/s` | **`951.12 MPix/s`** | `972.0 MPix/s` | `97.9%` |
| **13** | **Full Dual-ALU Saturate (`Color+Alpha`)** | `1309.80 ms` | `60.0 MPix/s` | **`122.97 GOPS`** | `124.42 GOPS` | `98.8%` |

## Build & Run

```sh
make -j\$(nproc)
wiiload tev_gops_bench.dol
```
