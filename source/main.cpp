#include <gccore.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h>
#include <malloc.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define BENCH_W 640
#define BENCH_H 480
#define PIXELS_PER_PASS (BENCH_W * BENCH_H)
#define BATCH_PASSES 256
#define VTX_PER_BATCH 32766
#define TNL_BATCHES 64

static void* xfb = nullptr;
static GXRModeObj* rmode = nullptr;
static u8* gp_fifo = nullptr;
static u8* tmem_tex = nullptr;
static void* quad_dl = nullptr;
static u32 quad_dl_sz = 0;
static void* tnl_dl = nullptr;
static u32 tnl_dl_sz = 0;

struct BenchResult { const char* name; double ms; double rate; const char* r_unit; double gops; const char* unit; };
struct OpSpec {
    const char* name;
    const char* unit_name;
    const char* ops_desc;
    double ops_per_elem;
};

// Decoupled hardware operation reference (Hollywood 243MHz / Broadway 729MHz)
static const OpSpec kOpSpecs[19] = {
    { "1. TEV Pure ALU (No Tex)",   "TEV RGB ALU",   "16x(3ch lerp+bias+scale) = 512 ops/px",   512.0 },
    { "2. TEV 1-Tex + Swap/Konst",  "TEV + 1xTMEM",  "16x(TMEM fetch+swap+RGB ALU)=1024 ops/px",1024.0},
    { "3. Dual-Tex TMEM (2x IA8)",  "TEV + 2xTMEM",  "16x(2-ch TMEM+lerp+scale) = 1024 ops/px", 1024.0},
    { "4. EFB Alpha-Blend RMW",     "TEV + eDRAM",   "16xRGB ALU + eDRAM RMW blend=1024 ops/px",1024.0},
    { "5. XF Raw Strip Peak",       "XF Clip/Vp",    "21 Mtx3x4 + 4 Div + 6 Vp = 31 FLOP/vtx",    31.0  },
    { "6. XF Skin + 8 HW Lights",   "XF Light Unit", "31 Pos + 54 NBT + 176 (8 Lgt)=261 FLOP/vtx",261.0 },
    { "7. XF Skin+NBT+8 TexGens",   "XF TexGen Unit","31 Pos + 54 NBT + 168 (8 TG)=253 FLOP/vtx", 253.0 },
    { "8. XF All Combined (T&L)",   "XF Full VLIW",  "31+54+168+176 (Full T&L) = 429 FLOP/vtx",   429.0 },
    { "9. Broadway PS FMA Peak",    "PPC Dual-PS",   "16x ps_madd unroll (4 FLOP/inst) = 64/it",  64.0  },
    { "10. Broadway Dual-INT",      "PPC IU1 + IU2", "16x add/rlwinm/xor (2 inst/cyc) = 16/it",   16.0  },
    { "11. Raw 1-Stage Fillrate",   "Hollywood ROP", "1x PassClr -> eDRAM (4 pipes @ 243MHz)",    1.0   },
    { "12. TEV + 4x IndTex Warp",   "IndTex + TEV",  "4x(6 Mtx2x3+2 UV) + 16xTEV = 112 ops/px",   112.0 },
    { "13. EFB->MEM1 Copy DMA",     "eDRAM -> MEM1", "640x480x4B 4x4 tiled GX_CopyTex (B/s)",     1.0   },
    { "14. Broadway PSQ Quantized", "PPC PSQ + L1",  "psq_l s16->f32 HW unpack (8B + 2 FLOP/it)", 8.0   },
    { "15. Non-Raw Shaded MPix",    "Z+Lgt+Tex+Bld", "Z-test + 1xLgt + 4xTex + EFB Alpha Blend",  4.0   },
    { "16. Full Dual-ALU Saturate", "TEV RGB+Alpha", "16x(3ch RGB + 1ch Alpha ALU)=2048 ops/px",2048.0},
    { "17. MEM1 1T-SRAM Stream",    "MEM1 64b Bus",  "2MB L2-bypass lfd/stfd + dcbz (32B line)",  32.0  },
    { "18. MEM2 DDR3 CPU Stream",   "MEM2 DDR3 Bus", "2MB Arena2 lfd/stfd + dcbz (32B line)",     32.0  },
    { "19. EFB->MEM2 Copy DMA",     "eDRAM -> DDR3", "640x480x4B 4x4 tiled GX_CopyTex to MEM2",   1.0   }
};

static void *raw_tnl_dl = NULL;
static u32 raw_tnl_dl_sz = 0;

static void buildDisplayLists() {
    u32 q_sz = 128 * 1024;
    quad_dl = memalign(32, q_sz);
    DCInvalidateRange(quad_dl, q_sz);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_BeginDispList(quad_dl, q_sz);
    for (int p = 0; p < BATCH_PASSES; p++) {
        GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
            GX_Position2f32(0, 0);             GX_TexCoord2f32(0, 0);
            GX_Position2f32(BENCH_W, 0);       GX_TexCoord2f32(1, 0);
            GX_Position2f32(BENCH_W, BENCH_H); GX_TexCoord2f32(1, 1);
            GX_Position2f32(0, BENCH_H);       GX_TexCoord2f32(0, 1);
        GX_End();
    }
    quad_dl_sz = GX_EndDispList();
    DCFlushRange(quad_dl, quad_dl_sz);

    // Full XF saturation: Per-vertex Matrix Index + S16 Pos + S16 NBT (Normal/Binormal/Tangent) + S16 UV
    u32 t_sz = 2 * 1024 * 1024;
    tnl_dl = memalign(32, t_sz);
    DCInvalidateRange(tnl_dl, t_sz);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_PTNMTXIDX, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_NBT, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_BeginDispList(tnl_dl, t_sz);
    GX_Begin(GX_TRIANGLESTRIP, GX_VTXFMT1, VTX_PER_BATCH);
    for (u32 v = 0; v < VTX_PER_BATCH; v++) {
        u8 mtx_idx = (u8)((v % 10) * 3); // cycles GX_PNMTX0..9 per vertex!
        s16 ox = (s16)((v & 1) ? 1 : 0);
        s16 oy = (s16)((v & 2) ? 1 : 0);
        GX_MatrixIndex1x8(mtx_idx);
        GX_Position3s16(160 + ox, 160 + oy, -16);
        GX_Normal3s16(0, 0, 16384);     // N
        GX_Normal3s16(16384, 0, 0);     // B
        GX_Normal3s16(0, 16384, 0);     // T
        GX_TexCoord2s16(128, 128);
    }
    GX_End();
    tnl_dl_sz = GX_EndDispList();
    DCFlushRange(tnl_dl, tnl_dl_sz);

    u32 rt_sz = 512 * 1024;
    raw_tnl_dl = memalign(32, rt_sz);
    DCInvalidateRange(raw_tnl_dl, rt_sz);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_BeginDispList(raw_tnl_dl, rt_sz);
    GX_Begin(GX_TRIANGLESTRIP, GX_VTXFMT1, VTX_PER_BATCH);
    for (u32 v = 0; v < VTX_PER_BATCH; v++) {
        s16 ox = (s16)((v & 1) ? 1 : 0);
        s16 oy = (s16)((v & 2) ? 1 : 0);
        GX_Position3s16(160 + ox, 160 + oy, -16);
    }
    GX_End();
    raw_tnl_dl_sz = GX_EndDispList();
    DCFlushRange(raw_tnl_dl, raw_tnl_dl_sz);
}

static BenchResult runTevProbe(int spec_idx, bool use_tex, bool use_alpha, bool dual_tex, bool efb_blend) {
    GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
    GX_SetNumChans(1);
    GX_SetNumTexGens(dual_tex ? 2 : 1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    if (dual_tex) GX_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetNumIndStages(0); GX_SetNumTevStages(16);
    GX_SetZMode(GX_DISABLE, GX_ALWAYS, GX_FALSE);
    GX_SetBlendMode(efb_blend ? GX_BM_BLEND : GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_NOOP);
    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_SetCullMode(GX_CULL_NONE);

    GX_SetTevSwapModeTable(GX_TEV_SWAP1, GX_CH_BLUE, GX_CH_RED, GX_CH_GREEN, GX_CH_ALPHA);
    GX_SetTevKColor(0, { 0x80, 0x40, 0xC0, 0x60 });
    GX_SetTevKColor(1, { 0x29, 0x11, 0x05, 0x35 });

    for (u8 s = 0; s < 16; s++) {
        GX_SetTevDirect(s);
        GX_SetTevSwapMode(s, GX_TEV_SWAP0, GX_TEV_SWAP1);
        GX_SetTevKColorSel(s, GX_TEV_KCSEL_K0 + (s & 1));
        GX_SetTevKAlphaSel(s, GX_TEV_KASEL_K0_A + (s & 1));
        bool t1 = use_tex && dual_tex && (s & 1);
        GX_SetTevOrder(s, !use_tex ? GX_TEXCOORDNULL : (t1 ? GX_TEXCOORD1 : GX_TEXCOORD0),
                         !use_tex ? GX_TEXMAP_NULL  : (t1 ? GX_TEXMAP1   : GX_TEXMAP0), GX_COLORNULL);
        u8 dst = (s & 1) ? GX_TEVREG0 : GX_TEVPREV;
        if (use_tex) {
            u8 rc = (s == 0) ? GX_CC_TEXA : GX_CC_A0;
            GX_SetTevColorIn(s, GX_CC_CPREV, GX_CC_KONST, rc, GX_CC_TEXC);
        } else {
            u8 rc = (s == 0) ? GX_CC_KONST : GX_CC_A0;
            GX_SetTevColorIn(s, GX_CC_CPREV, GX_CC_KONST, rc, GX_CC_C0);
        }
        GX_SetTevColorOp(s, GX_TEV_ADD, GX_TB_SUBHALF, GX_CS_SCALE_2, GX_TRUE, dst);
        if (use_alpha) {
            u8 ra = use_tex ? GX_CA_TEXA : GX_CA_KONST;
            GX_SetTevAlphaIn(s, GX_CA_APREV, GX_CA_KONST, ra, GX_CA_A0);
            GX_SetTevAlphaOp(s, GX_TEV_ADD, GX_TB_SUBHALF, GX_CS_SCALE_2, GX_TRUE, dst);
        } else {
            GX_SetTevAlphaIn(s, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO);
            GX_SetTevAlphaOp(s, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
        }
    }

    GX_DrawDone(); u64 t0 = gettime();
    GX_CallDispList(quad_dl, quad_dl_sz);
    GX_DrawDone(); u64 t1 = gettime();
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double px = (double)PIXELS_PER_PASS * BATCH_PASSES;
    return { kOpSpecs[spec_idx].name, sec * 1000.0, (px / sec) / 1e6, "MPix/s", (px * kOpSpecs[spec_idx].ops_per_elem / sec) / 1e9, "GOPS" };
}
static BenchResult benchXfStage(int mode) {
    GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
    GX_SetColorUpdate(GX_FALSE);
    GX_SetZMode(GX_DISABLE, GX_ALWAYS, GX_FALSE);
    GX_SetNumIndStages(0);
    GX_SetNumTevStages(1);
    GX_SetTevDirect(0);
    GX_SetTevOrder(0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GX_SetTevOp(0, GX_PASSCLR);

    if (mode == 0) {
        GX_ClearVtxDesc();
        GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
        GX_SetNumChans(1);
        GX_SetNumTexGens(0);
        GX_SetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
    } else {
        GX_ClearVtxDesc();
        GX_SetVtxDesc(GX_VA_PTNMTXIDX, GX_DIRECT);
        GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
        GX_SetVtxDesc(GX_VA_NBT, GX_DIRECT);
        GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
        if (mode == 1) {
            GX_SetNumChans(2);
            GX_SetNumTexGens(0);
            for (int l = 0; l < 8; l++) {
                GXLightObj lobj;
                GX_InitLightPos(&lobj, (f32)(l * 10 - 35), 20.0f, 30.0f);
                GX_InitLightDir(&lobj, 0.0f, -0.5f, -0.86f);
                GX_InitLightColor(&lobj, { 0xFF, 0xE0, 0xC0, 0xFF });
                GX_InitLightAttn(&lobj, 1.0f, 0.01f, 0.001f, 1.0f, 0.0f, 0.0f);
                GX_LoadLightObj(&lobj, (1 << l));
            }
            GX_SetChanCtrl(GX_COLOR0A0, GX_TRUE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT0|GX_LIGHT1|GX_LIGHT2|GX_LIGHT3, GX_DF_CLAMP, GX_AF_NONE);
            GX_SetChanCtrl(GX_COLOR1A1, GX_TRUE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT4|GX_LIGHT5|GX_LIGHT6|GX_LIGHT7, GX_DF_CLAMP, GX_AF_SPEC);
        } else {
            GX_SetNumChans(1);
            GX_SetNumTexGens(8);
            GX_SetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
            for (u8 tg = 0; tg < 6; tg++) GX_SetTexCoordGen(GX_TEXCOORD0 + tg, GX_TG_MTX3x4, GX_TG_NRM, GX_TEXMTX0 + (tg * 3));
            GX_SetTexCoordGen(GX_TEXCOORD6, GX_TG_BUMP0, GX_TG_TEXCOORD0, GX_IDENTITY);
            GX_SetTexCoordGen(GX_TEXCOORD7, GX_TG_BUMP1, GX_TG_TEXCOORD0, GX_IDENTITY);
        }
    }

    GX_DrawDone(); u64 t0 = gettime();
    for (int b = 0; b < TNL_BATCHES; b++) {
        if (mode == 0) GX_CallDispList(raw_tnl_dl, raw_tnl_dl_sz);
        else GX_CallDispList(tnl_dl, tnl_dl_sz);
    }
    GX_DrawDone(); u64 t1 = gettime();

    GX_SetColorUpdate(GX_TRUE);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double verts = (double)VTX_PER_BATCH * TNL_BATCHES;
    if (mode == 0) {
        double polys = (double)(VTX_PER_BATCH - 2) * TNL_BATCHES;
        return { kOpSpecs[4].name, sec * 1000.0, (polys / sec) / 1e6, "MPoly/s", (verts * kOpSpecs[4].ops_per_elem / sec) / 1e9, "GFLOPS" };
    } else if (mode == 1) {
        double r6_gf = (verts * kOpSpecs[5].ops_per_elem / sec) / 1e9;
        return { kOpSpecs[5].name, sec * 1000.0, (verts / sec) / 1e6, "MV/s", r6_gf < 1.0 ? r6_gf * 1000.0 : r6_gf, r6_gf < 1.0 ? "MFLOPS" : "GFLOPS" };
    }
    return { kOpSpecs[6].name, sec * 1000.0, (verts / sec) / 1e6, "MV/s", (verts * kOpSpecs[6].ops_per_elem / sec) / 1e9, "GFLOPS" };
}

// Full XF Engine: PNMTXIDX Skinning + NBT Bump + NRM Reflection TexGens + Split Diffuse/Spec 8-Light
static BenchResult benchFullXFEngine() {
    GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_PTNMTXIDX, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_NBT, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);

    GX_SetNumChans(2);
    GX_SetNumTexGens(8);
    // 6x Normal-driven MTX3x4 reflection TexGens + 2x Hardware Emboss Bump-Map TexGens
    for (u8 tg = 0; tg < 6; tg++) {
        GX_SetTexCoordGen(GX_TEXCOORD0 + tg, GX_TG_MTX3x4, GX_TG_NRM, GX_TEXMTX0 + (tg * 3));
    }
    GX_SetTexCoordGen(GX_TEXCOORD6, GX_TG_BUMP0, GX_TG_TEXCOORD0, GX_IDENTITY);
    GX_SetTexCoordGen(GX_TEXCOORD7, GX_TG_BUMP1, GX_TG_TEXCOORD0, GX_IDENTITY);

    GX_SetNumIndStages(0);
    GX_SetNumTevStages(1);
    GX_SetTevDirect(0);
    GX_SetTevOrder(0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GX_SetTevOp(0, GX_PASSCLR);

    for (int l = 0; l < 8; l++) {
        GXLightObj lobj;
        GX_InitLightPos(&lobj, (f32)(l * 10 - 35), 20.0f, 30.0f);
        GX_InitLightDir(&lobj, 0.0f, -0.5f, -0.86f);
        GX_InitLightColor(&lobj, { 0xFF, 0xE0, 0xC0, 0xFF });
        GX_InitLightAttn(&lobj, 1.0f, 0.01f, 0.001f, 1.0f, 0.0f, 0.0f);
        GX_LoadLightObj(&lobj, (1 << l));
    }
    // COLOR0 = 4 Diffuse Lights, COLOR1 = 4 Specular Lights
    GX_SetChanCtrl(GX_COLOR0A0, GX_TRUE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT0|GX_LIGHT1|GX_LIGHT2|GX_LIGHT3, GX_DF_CLAMP, GX_AF_NONE);
    GX_SetChanCtrl(GX_COLOR1A1, GX_TRUE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT4|GX_LIGHT5|GX_LIGHT6|GX_LIGHT7, GX_DF_CLAMP, GX_AF_SPEC);

    GX_DrawDone(); u64 t0 = gettime();
    for (int b = 0; b < TNL_BATCHES; b++) GX_CallDispList(tnl_dl, tnl_dl_sz);
    GX_DrawDone(); u64 t1 = gettime();

    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double verts = (double)VTX_PER_BATCH * TNL_BATCHES;
    // Pos(24) + NBT(54) + 6x NRM MTX3x4(144) + 2x Bump(24) + 4 Diffuse(64) + 4 Specular(112) = 422 FLOPs/vtx
    return { kOpSpecs[7].name, sec * 1000.0, (verts / sec) / 1e6, "MV/s", (verts * kOpSpecs[7].ops_per_elem / sec) / 1e9, "GFLOPS" };
}

static BenchResult benchBroadwayInt() {
    u64 t0 = gettime();
    asm volatile(
        "lis 3, 1; mtctr 3;"
        "li 4, 1; li 5, 2; li 6, 3; li 7, 4; li 8, 5; li 9, 6; li 10, 7; li 11, 8;"
        "1:"
        "add 4,4,5; rlwinm 5,5,1,0,31; add 6,6,7; xor 7,7,8;"
        "add 8,8,9; rlwinm 9,9,3,0,31; add 10,10,11; xor 11,11,4;"
        "add 4,4,6; rlwinm 5,5,5,0,31; add 6,6,8; xor 7,7,9;"
        "add 8,8,10; rlwinm 9,9,7,0,31; add 10,10,11; xor 11,11,5;"
        "bdnz 1b" ::: "ctr","r3","r4","r5","r6","r7","r8","r9","r10","r11"
    );
    u64 t1 = gettime();
    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    return { kOpSpecs[9].name, sec * 1000.0, 0.0, "N/A ", (65536.0 * kOpSpecs[9].ops_per_elem / sec) / 1e9, "GIOPS" };
}

static BenchResult benchBroadwayPeakPS() {
    u64 t0 = gettime();
    asm volatile(
        "li 3, 16384; mtctr 3; 1:"
        "ps_madd 0,1,2,0; ps_madd 3,4,5,3; ps_madd 6,7,8,6; ps_madd 9,10,11,9;"
        "ps_madd 12,1,2,12; ps_madd 13,4,5,13; ps_madd 14,7,8,14; ps_madd 15,10,11,15;"
        "ps_madd 0,1,2,0; ps_madd 3,4,5,3; ps_madd 6,7,8,6; ps_madd 9,10,11,9;"
        "ps_madd 12,1,2,12; ps_madd 13,4,5,13; ps_madd 14,7,8,14; ps_madd 15,10,11,15;"
        "bdnz 1b" : : : "ctr", "r3", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "fr10", "fr11", "fr12", "fr13", "fr14", "fr15"
    );
    u64 t1 = gettime();
    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    return { kOpSpecs[8].name, sec * 1000.0, 0.0, "N/A ", (16384.0 * kOpSpecs[8].ops_per_elem / sec) / 1e9, "GFLOPS" };
}

// 8. Peak 1-Stage Fillrate Ceiling (972 MP/s @ 243 MHz)
static BenchResult benchRawFillrate() {
    GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
    GX_SetNumChans(1); GX_SetNumTexGens(1); GX_SetNumIndStages(0);
    GX_SetNumTevStages(1); GX_SetTevDirect(0);
    GX_SetTevOrder(0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLORNULL);
    GX_SetTevColorIn(0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_KONST);
    GX_SetTevColorOp(0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GX_SetZMode(GX_DISABLE, GX_ALWAYS, GX_FALSE);
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_NOOP);
    GX_SetColorUpdate(GX_FALSE);

    GX_DrawDone(); u64 t0 = gettime();
    for (int i = 0; i < 8; i++) GX_CallDispList(quad_dl, quad_dl_sz);
    GX_DrawDone(); u64 t1 = gettime();
    GX_SetColorUpdate(GX_TRUE);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double px = (double)PIXELS_PER_PASS * BATCH_PASSES * 8.0;
    double r8_mp = (px / sec) / 1e6; return { "11. Raw 1-Stage Fillrate", sec * 1000.0, r8_mp, "MPix/s", r8_mp >= 1000.0 ? r8_mp / 1000.0 : r8_mp, r8_mp >= 1000.0 ? "GPix/s" : "MPix/s" };
}

// 9. Indirect Texture Engine (4x IndStages + 16-Stage TEV)
static BenchResult benchIndirectWarp() {
    GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
    GX_SetNumChans(0); GX_SetNumTexGens(2);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);

    GX_SetNumIndStages(4);
    f32 ind_mtx[2][3] = { { 0.5f, 0.0f, 0.0f }, { 0.0f, 0.5f, 0.0f } };
    for (u8 i = 0; i < 4; i++) {
        GX_SetIndTexOrder(i, GX_TEXCOORD0, GX_TEXMAP0);
        GX_SetIndTexCoordScale(i, GX_ITS_1, GX_ITS_1);
        GX_SetIndTexMatrix(GX_ITM_0 + i, ind_mtx, 0);
    }

    GX_SetNumTevStages(16);
    for (u8 s = 0; s < 16; s++) {
        GX_SetTevIndirect(s, s & 3, GX_ITF_8, GX_ITB_STU, GX_ITM_0 + (s & 3), GX_ITW_OFF, GX_ITW_OFF, GX_FALSE, GX_FALSE, GX_ITBA_OFF);
        GX_SetTevOrder(s, GX_TEXCOORD1, GX_TEXMAP1, GX_COLORNULL);
        GX_SetTevColorIn(s, GX_CC_CPREV, GX_CC_KONST, GX_CC_TEXA, GX_CC_TEXC);
        GX_SetTevColorOp(s, GX_TEV_ADD, GX_TB_SUBHALF, GX_CS_SCALE_2, GX_TRUE, GX_TEVPREV);
    }

    GX_DrawDone(); u64 t0 = gettime();
    GX_CallDispList(quad_dl, quad_dl_sz);
    GX_DrawDone(); u64 t1 = gettime();
    GX_SetNumIndStages(0);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double px = (double)PIXELS_PER_PASS * BATCH_PASSES;
    return { kOpSpecs[11].name, sec * 1000.0, (px / sec) / 1e6, "MPix/s", (px * kOpSpecs[11].ops_per_elem / sec) / 1e9, "GOPS" };
}

// 10. EFB -> MEM2 Copy DMA Bandwidth
static BenchResult benchEfbCopyBandwidth() {
    GX_SetPixelFmt(GX_PF_RGBA6_Z24, GX_ZC_LINEAR);
    GX_SetTexCopySrc(0, 0, BENCH_W, BENCH_H);
    GX_SetTexCopyDst(BENCH_W, BENCH_H, GX_TF_RGBA8, GX_FALSE);
    u32 copy_sz = GX_GetTexBufferSize(BENCH_W, BENCH_H, GX_TF_RGBA8, GX_FALSE, 0);
    void* copy_dst = memalign(32, copy_sz);

    GX_DrawDone(); u64 t0 = gettime();
    for (int i = 0; i < 64; i++) GX_CopyTex(copy_dst, GX_FALSE);
    GX_DrawDone(); u64 t1 = gettime();
    free(copy_dst);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double bytes = (double)copy_sz * 64.0;
    return { kOpSpecs[12].name, sec * 1000.0, (bytes / sec) / (1024.0 * 1024.0), "MiB/s", (bytes / sec) / 1e9, "GB/s" };
}

static void updateProgress(int step, int total, const char* label) {
    GX_DrawDone();
    VIDEO_SetNextFramebuffer(xfb);
    

    int width = 30;
    int filled = (step * width) / total;
    char bar[32];
    for (int i = 0; i < width; i++) bar[i] = (i < filled) ? '#' : '-';
    bar[width] = '\0';

    printf("\x1b[2;2H=== WII FULL SILICON SUITE (RUNNING) ===");
    printf("\x1b[4;2HProgress: [%s] %2d/%2d (%3d%%)", bar, step, total, (step * 100) / total);
    printf("\x1b[5;2HStatus:   %-42s", label);
    fflush(stdout);

    VIDEO_Flush();
    VIDEO_WaitVSync();
}

static BenchResult benchBroadwayPSQ() {
    s16* qbuf = (s16*)memalign(32, 65536 * sizeof(s16));
    for (int i = 0; i < 65536; i++) qbuf[i] = (s16)(i & 0x3FFF);
    DCFlushRange(qbuf, 65536 * sizeof(s16));
    u64 t0 = gettime();
    for (int pass = 0; pass < 256; pass++) {
        s16* ptr = qbuf;
        float q0, q1;
        asm volatile(
            "li 3, 16384; mtctr 3; 1:"
            "psq_l %[q0], 0(%[p]), 0, 0;"
            "psq_l %[q1], 4(%[p]), 0, 0;"
            "ps_add %[q0], %[q0], %[q1];"
            "psq_st %[q0], 0(%[p]), 0, 0;"
            "addi %[p], %[p], 8;"
            "bdnz 1b"
            : [p]"+b"(ptr), [q0]"=f"(q0), [q1]"=f"(q1)
            : : "ctr", "r3", "memory"
        );
    }
    u64 t1 = gettime();
    free(qbuf);
    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double iters = 256.0 * 16384.0;
    double gbps = (iters * kOpSpecs[13].ops_per_elem / sec) / 1e9;
    double gflops = (iters * 2.0 / sec) / 1e9;
    return { kOpSpecs[13].name, sec * 1000.0, gflops, "GFLOPS", gbps, "GB/s" };
}

static BenchResult benchMem1Bandwidth() {
    const u32 sz = 2 * 1024 * 1024;
    u8* src_buf = (u8*)memalign(32, sz);
    u8* dst_buf = (u8*)memalign(32, sz);
    memset(src_buf, 0x77, sz);
    DCFlushRange(src_buf, sz);
    DCFlushRange(dst_buf, sz);

    u64 t0 = gettime();
    for (int pass = 0; pass < 32; pass++) {
        u8* s = src_buf;
        u8* d = dst_buf;
        u32 lines = sz / 32;
        asm volatile(
            "mtctr %[n]; 1:"
            "dcbz 0, %[d];"
            "lfd 0, 0(%[s]); lfd 1, 8(%[s]); lfd 2, 16(%[s]); lfd 3, 24(%[s]);"
            "stfd 0, 0(%[d]); stfd 1, 8(%[d]); stfd 2, 16(%[d]); stfd 3, 24(%[d]);"
            "addi %[s], %[s], 32;"
            "addi %[d], %[d], 32;"
            "bdnz 1b"
            : [s]"+b"(s), [d]"+b"(d)
            : [n]"r"(lines)
            : "ctr", "fr0", "fr1", "fr2", "fr3", "memory"
        );
    }
    u64 t1 = gettime();
    free(src_buf);
    free(dst_buf);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double bytes = (double)sz * 2.0 * 32.0; // read + write
    return { kOpSpecs[16].name, sec * 1000.0, (bytes / sec) / (1024.0 * 1024.0), "MiB/s", (bytes / sec) / 1e9, "GB/s" };
}

static BenchResult benchMem2Bandwidth() {
    const u32 sz = 2 * 1024 * 1024;
    void* orig_a2 = SYS_GetArena2Lo();
    uintptr_t base = ((uintptr_t)orig_a2 + 31) & ~31;
    if (base + sz * 2 > (uintptr_t)SYS_GetArena2Hi()) {
        return { kOpSpecs[17].name, 0.0, 0.0, "ERR ", 0.0, "N/A" };
    }
    u8* src_buf = (u8*)base;
    u8* dst_buf = (u8*)(base + sz);
    SYS_SetArena2Lo((void*)(base + sz * 2));
    memset(src_buf, 0x33, sz);
    DCFlushRange(src_buf, sz);
    DCFlushRange(dst_buf, sz);

    u64 t0 = gettime();
    for (int pass = 0; pass < 32; pass++) {
        u8* s = src_buf;
        u8* d = dst_buf;
        u32 lines = sz / 32;
        asm volatile(
            "mtctr %[n]; 1:"
            "dcbz 0, %[d];"
            "lfd 0, 0(%[s]); lfd 1, 8(%[s]); lfd 2, 16(%[s]); lfd 3, 24(%[s]);"
            "stfd 0, 0(%[d]); stfd 1, 8(%[d]); stfd 2, 16(%[d]); stfd 3, 24(%[d]);"
            "addi %[s], %[s], 32;"
            "addi %[d], %[d], 32;"
            "bdnz 1b"
            : [s]"+b"(s), [d]"+b"(d)
            : [n]"r"(lines)
            : "ctr", "fr0", "fr1", "fr2", "fr3", "memory"
        );
    }
    u64 t1 = gettime();
    SYS_SetArena2Lo(orig_a2);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double bytes = (double)sz * 2.0 * 32.0;
    return { kOpSpecs[17].name, sec * 1000.0, (bytes / sec) / (1024.0 * 1024.0), "MiB/s", (bytes / sec) / 1e9, "GB/s" };
}

static BenchResult benchEfbToMem2Bandwidth() {
    GX_SetPixelFmt(GX_PF_RGBA6_Z24, GX_ZC_LINEAR);
    GX_SetTexCopySrc(0, 0, BENCH_W, BENCH_H);
    GX_SetTexCopyDst(BENCH_W, BENCH_H, GX_TF_RGBA8, GX_FALSE);
    u32 copy_sz = GX_GetTexBufferSize(BENCH_W, BENCH_H, GX_TF_RGBA8, GX_FALSE, 0);
    void* orig_a2 = SYS_GetArena2Lo();
    uintptr_t base = ((uintptr_t)orig_a2 + 31) & ~31;
    void* copy_dst = (void*)base;
    SYS_SetArena2Lo((void*)(base + copy_sz));

    GX_DrawDone(); u64 t0 = gettime();
    for (int i = 0; i < 64; i++) GX_CopyTex(copy_dst, GX_FALSE);
    GX_DrawDone(); u64 t1 = gettime();
    SYS_SetArena2Lo(orig_a2);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double bytes = (double)copy_sz * 64.0;
    return { kOpSpecs[18].name, sec * 1000.0, (bytes / sec) / (1024.0 * 1024.0), "MiB/s", (bytes / sec) / 1e9, "GB/s" };
}

// 12. Non-Raw Shaded Fillrate (Z-Test + Lit + Textured + EFB Blend in GPix/s)
static BenchResult benchNonRawGPixels() {
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetNumChans(1);
    GX_SetChanCtrl(GX_COLOR0A0, GX_ENABLE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT0, GX_DF_CLAMP, GX_AF_NONE);
    GX_SetChanMatColor(GX_COLOR0A0, (GXColor){ 0xC0, 0x80, 0xFF, 0x80 });
    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetNumIndStages(0);
    GX_SetNumTevStages(4);
    for (u8 s = 0; s < 4; s++) {
        GX_SetTevDirect(s);
        GX_SetTevOrder(s, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
        GX_SetTevColorIn(s, s == 0 ? GX_CC_RASC : GX_CC_CPREV, GX_CC_TEXC, GX_CC_TEXA, GX_CC_ZERO);
        GX_SetTevColorOp(s, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    }
    GX_SetZMode(GX_ENABLE, GX_ALWAYS, GX_TRUE);
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_NOOP);

    GX_DrawDone(); u64 t0 = gettime();
    for (int i = 0; i < 4; i++) GX_CallDispList(quad_dl, quad_dl_sz);
    GX_DrawDone(); u64 t1 = gettime();

    GX_SetZMode(GX_DISABLE, GX_ALWAYS, GX_FALSE);
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_NOOP);

    double sec = (double)ticks_to_nanosecs(t1 - t0) * 1e-9;
    double px = (double)PIXELS_PER_PASS * BATCH_PASSES * 4.0;
    double r12_eff = (px * 4.0 / sec) / 1e9;
    return { "15. Non-Raw Shaded MPix", sec * 1000.0, (px / sec) / 1e6, "MPix/s", r12_eff < 1.0 ? r12_eff * 1000.0 : r12_eff, r12_eff < 1.0 ? "MPix/s" : "GPix/s" };
}

int main() {
    VIDEO_Init(); WPAD_Init(); PAD_Init();
    rmode = VIDEO_GetPreferredMode(nullptr);
    xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
    console_init(xfb, 20, 20, rmode->fbWidth, rmode->xfbHeight, rmode->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(rmode); VIDEO_SetNextFramebuffer(xfb); VIDEO_SetBlack(FALSE); VIDEO_Flush(); VIDEO_WaitVSync();

    gp_fifo = (u8*)memalign(32, 256 * 1024); memset(gp_fifo, 0, 256 * 1024); GX_Init(gp_fifo, 256 * 1024);
    GX_SetViewport(0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1); GX_SetScissor(0, 0, rmode->fbWidth, rmode->efbHeight);
    Mtx44 ortho; guOrtho(ortho, 0, BENCH_H, 0, BENCH_W, 0, 1); GX_LoadProjectionMtx(ortho, GX_ORTHOGRAPHIC);
    Mtx mv; guMtxIdentity(mv);
    for (u8 m = 0; m < 10; m++) {
        GX_LoadPosMtxImm(mv, GX_PNMTX0 + m * 3);
        GX_LoadNrmMtxImm(mv, GX_PNMTX0 + m * 3);
        GX_LoadTexMtxImm(mv, GX_TEXMTX0 + m * 3, GX_MTX3x4);
    }
    GX_SetCurrentMtx(GX_PNMTX0);

    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_PTNMTXIDX, GX_POS_XYZ, GX_U8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XYZ, GX_S16, 4);
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_NBT, GX_NRM_NBT, GX_S16, 14);
    GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_TEX0, GX_TEX_ST, GX_S16, 8);

    u32 bytes = GX_GetTexBufferSize(256, 256, GX_TF_IA8, GX_FALSE, 0);
    tmem_tex = (u8*)memalign(32, bytes); memset(tmem_tex, 0x5A, bytes); DCFlushRange(tmem_tex, bytes);
    GXTexObj tex; GX_InitTexObj(&tex, tmem_tex, 256, 256, GX_TF_IA8, GX_REPEAT, GX_REPEAT, GX_FALSE);
    GX_InitTexObjFilterMode(&tex, GX_NEAR, GX_NEAR);
    GX_LoadTexObj(&tex, GX_TEXMAP0); GX_LoadTexObj(&tex, GX_TEXMAP1);

    buildDisplayLists();
    GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);

    BenchResult r[19];
    updateProgress(0, 19, "Running 1. TEV Pure ALU (No Tex)...");
    r[0] = runTevProbe(0, false, false, false, false);
    updateProgress(1, 19, "Running 2. TEV Color-Only ALU...");
    r[1] = runTevProbe(1, true,  false, false, false);
    updateProgress(2, 19, "Running 3. Dual-Tex TMEM (2x IA8)...");
    r[2] = runTevProbe(2, true,  false, true,  false);
    updateProgress(3, 19, "Running 4. EFB Alpha-Blend RMW...");
    r[3] = runTevProbe(3, true,  false, false, true);
    updateProgress(4, 19, "Running 5. XF Raw Strip Peak...");
    r[4] = benchXfStage(0);
    updateProgress(5, 19, "Running 6. XF Skin + 8 HW Lights...");
    r[5] = benchXfStage(1);
    updateProgress(6, 19, "Running 7. XF Skin+NBT+8 TexGens...");
    r[6] = benchXfStage(2);
    updateProgress(7, 19, "Running 8. XF All Combined (T&L)...");
    r[7] = benchFullXFEngine();
    updateProgress(8, 19, "Running 9. Broadway Paired Singles...");
    r[8] = benchBroadwayPeakPS();
    updateProgress(9, 19, "Running 10. Broadway Integer ALU...");
    r[9] = benchBroadwayInt();
    updateProgress(10, 19, "Running 11. Raw 1-Stage Fillrate...");
    r[10] = benchRawFillrate();
    updateProgress(11, 19, "Running 12. TEV + 4x IndTex Warp...");
    r[11] = benchIndirectWarp();
    updateProgress(12, 19, "Running 13. EFB->MEM1 Copy DMA...");
    r[12] = benchEfbCopyBandwidth();
    updateProgress(13, 19, "Running 14. Broadway PSQ Stream...");
    r[13] = benchBroadwayPSQ();
    updateProgress(14, 19, "Running 15. Non-Raw Shaded MPix...");
    r[14] = benchNonRawGPixels();
    updateProgress(15, 19, "Running 16. Full Dual-ALU Saturate...");
    r[15] = runTevProbe(15, true,  true,  false, false);
    updateProgress(16, 19, "Running 17. MEM1 1T-SRAM Stream...");
    r[16] = benchMem1Bandwidth();
    updateProgress(17, 19, "Running 18. MEM2 DDR3 CPU Stream...");
    r[17] = benchMem2Bandwidth();
    updateProgress(18, 19, "Running 19. EFB->MEM2 Copy DMA...");
    r[18] = benchEfbToMem2Bandwidth();
    updateProgress(19, 19, "Done! Rendering results...");
    printf("\x1b[2J\x1b[1;1H");

    VIDEO_SetNextFramebuffer(xfb); VIDEO_Flush(); VIDEO_WaitVSync();
    int page = 0;
    auto drawPage = [&](int p) {
        printf("\x1b[2J\x1b[1;1H");
        if (p == 0) {
            printf("\x1b[1;2H=== WII SILICON SUITE [1/2: MEASURED SCORES] ===");
            for (int i = 0; i < 19; i++) {
                printf("\x1b[%d;2H%-26s | %7.2f ms | %5.1f %s | %6.2f %s", 2 + i, r[i].name, r[i].ms, r[i].rate, r[i].r_unit, r[i].gops, r[i].unit);
            }
        } else {
            printf("\x1b[1;2H=== WII SILICON SUITE [2/2: HARDWARE OPS SPEC] ===");
            for (int i = 0; i < 19; i++) {
                printf("\x1b[%d;2H%-24s | %-13s | %s", 2 + i, kOpSpecs[i].name, kOpSpecs[i].unit_name, kOpSpecs[i].ops_desc);
            }
        }
        printf("\x1b[22;2H[A] Toggle Scores / Ops Spec   [HOME/START] Exit");
    };
    drawPage(page);
    while (1) {
        WPAD_ScanPads(); PAD_ScanPads();
        u32 wd = WPAD_ButtonsDown(0), pd = PAD_ButtonsDown(0);
        if ((wd & WPAD_BUTTON_HOME) || (pd & PAD_BUTTON_START)) exit(0);
        if ((wd & WPAD_BUTTON_A) || (pd & PAD_BUTTON_A)) { page ^= 1; drawPage(page); }
        VIDEO_WaitVSync();
    }
    return 0;
}
