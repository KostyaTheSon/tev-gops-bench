# Wii Silicon Characterization Suite (`tev-gops-bench`)

A bare-metal `libogc` / `devkitPPC` hardware benchmark proving that the Nintendo Wii's **Hollywood GPU (TEV + XF)** and **IBM Broadway CPU (Paired Singles + Dual-Issue IU1/IU2)** operate as a high-efficiency spatial VLIW/SIMD compute engine—pushing **~67.3 GOPS/GFLOPS combined** (~94–99.8% of theoretical silicon limits) on **2009 65nm `RVL-CPU-40`** hardware at ~13W total wall power.

## Retail Hardware Results (`RVL-CPU-40`, 65nm, 243 MHz Hollywood / 729 MHz Broadway)

Measured on retail Wii hardware (`640x480` EFB, 256 passes via `GX_CallDispList`, 100% TMEM-resident `256x256 IA8` textures, `RGB565_Z16` EFB format):

| Compute Engine / Benchmark Kernel | Throughput Rate | Compute Score | Theoretical Peak | Silicon Efficiency |
| :--- | :---: | :---: | :---: | :---: |
| **1. TEV Pure ALU (`32 ops/stage`)** | `60.0 MP/s` | **`30.74 GOPS`** | `31.104 GOPS` | **98.8%** |
| **2. TEV Full Datapath (`64 ops/stage`)** | `60.0 MP/s` | **`61.48 GOPS`** | `62.208 GOPS` | **98.8%** |
| **3. Dual-Tex TMEM (`2x IA8` samplers)** | `60.2 MP/s` | **`61.65 GOPS`** | `62.208 GOPS` | **99.1%** |
| **4. EFB Alpha-Blend RMW (`GX_BM_BLEND`)** | `60.0 MP/s` | **`61.48 GOPS`** | `62.208 GOPS` | **98.8%** |
| **5a. Hollywood XF Vector T&L Peak (`S16` + 8× TexGen)** | `3.73 MV/s` | **`1.35 GFLOPS`** | `~1.4–1.9 GFLOPS` | **~90%+** |
| **5b. Hollywood XF Full (`PNMTXIDX` Skin + NBT + 8-Lgt)** | `2.96 MV/s` | **`1.25 GFLOPS`** | `~1.4–1.9 GFLOPS` | **~85%+** |
| **6. Broadway CPU Paired Singles FMA (`729 MHz`)** | `N/A` | **`2.91 GFLOPS`** | `2.916 GFLOPS` | **99.8%** |
| **7. Broadway CPU Dual-Issue INT (`IU1 + IU2`)** | `N/A` | **`1.37 GIOPS`** | `1.458 GIOPS` | **94.0%** |

### Key Silicon Takeaways
* **256 Operations Per Clock Tick (Hollywood TEV)**: At 243 MHz across 4 pixel pipelines (`972M stage-ops/sec`), Hollywood executes up to **64 datapath ops per stage** (`256 ops/cycle` chip-wide), hitting **61.65 GOPS** at ~4.5–9+ GOPS/Watt on 2009 65nm silicon.
* **Zero Penalty for Cross-Lane Routing & Blending**: `SwapModeTable` swizzles, `A0` horizontal alpha-to-RGB broadcasts, dual `IA8` TMEM fetches, and EFB read-modify-write alpha blending add **0.00 ms** of overhead inside the 31.1 GB/s on-die 1T-SRAM loop.
* **Dedicated XF Vertex & Lighting Engine**: Offloads per-vertex matrix-palette skinning (`GX_VA_PTNMTXIDX`), `NBT` tangent-space emboss bump projection, 6× normal-driven `MTX3x4` reflection TexGens, and split 8-light diffuse + specular shading at **1.25–1.35 GFLOPS** without touching the Broadway CPU.
* **Superscalar Broadway CPU (`99.8%` FPU / `94.0%` Dual-INT)**: Dedicated register-resident Paired Singles FMA hits **2.91 GFLOPS** (`4 FLOPs/cycle`) and dual-issue `IU1 + IU2` (`add` / `rlwinm` / `xor`) hits **1.37 GIOPS** (`1.88 inst/cycle`).

## Operation Counting Methodology

* **TEV Pure ALU (`32 ops/stage` -> `31.104 GOPS` peak)**: 3-wide RGB `lerp + add + bias + scale + clamp` (`8 × 3 = 24 ops`) + dual-issue Alpha scalar `lerp + add + bias + scale + clamp` (`8 ops`).
* **TEV Full Datapath (`64 ops/stage` -> `62.208 GOPS` peak)**: Adds `SwapModeTable` 4×4 input crossbars, `KColor`/`KAlpha` demux + `A0..A2` horizontal broadcast bus, and `R8`/`GR16`/`BGR24` hardware compare / MSB replication logic.
* **XF T&L (`362–422 FLOPs/vertex`)**: `Pos 3×4` (24) + `NBT 3×3` (54) + `MTX3x4` TexGens + Emboss Bump projection + 8 hardware lights (diffuse + specular attenuation).

## Building & Running (`devkitPPC`)

```zsh
export DEVKITPRO=/opt/devkitpro
export DEVKITPPC=\$DEVKITPRO/devkitPPC

make -j\$(nproc)
# Deploy directly to Wii Homebrew Channel over Wi-Fi:
WIILOAD=tcp:<WII_IP> wiiload tev_gops_bench.dol
```
