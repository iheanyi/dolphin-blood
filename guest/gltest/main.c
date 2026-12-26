// What a hardware renderer has to hand back to the processor: single pixels read and written, pixel
// counters, the framebuffer read as another pixel format, and textures made from it. Everything is drawn
// with flat rectangles on whole pixels, so every renderer has to give the same numbers.
#include <gccore.h>
#include <malloc.h>
#include <string.h>

#define EXI ((vu32 *)0xCC006800)
static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static void uart(const char *s) {
  EXI[0] = (2 << 7) | (3 << 4);
  exi_imm(0xA0010000, 4);
  for (; *s; s++) exi_imm((u32)(u8)*s << 24, 1);
  exi_imm((u32)'\r' << 24, 1);
  EXI[0] = 0;
}
static u32 count;
static void say(u32 v) {
  char b[24] = "BENCH d";
  for (int k = 0; k < 4; k++) b[7 + k] = "0123456789abcdef"[count >> (12 - k * 4) & 15];
  b[11] = ' ';
  for (int k = 0; k < 8; k++) b[12 + k] = "0123456789abcdef"[v >> (28 - k * 4) & 15];
  count++;
  uart(b);
}

#define load_bp(v) (*(vu8 *)0xCC008000 = 0x61, *(vu32 *)0xCC008000 = (v))
static u32 argb(int x, int y) { return *(vu32 *)(0xC8000000 | y << 12 | x << 2); }
static u32 depth(int x, int y) { return *(vu32 *)(0xC8400000 | y << 12 | x << 2); }
static void look(void) {
  static const s16 at[][2] = {{5, 5}, {30, 20}, {60, 40}, {90, 60}, {120, 80}, {150, 100}, {639, 463}};
  GX_DrawDone();
  for (int k = 0; k < 7; k++) say(argb(at[k][0], at[k][1])), say(depth(at[k][0], at[k][1]));
}
static void rect(int x, int y, int w, int h, float z, u32 color) {
  GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
  for (int k = 0; k < 4; k++) {
    int r = k == 1 || k == 2, b = k > 1;
    GX_Position3f32(x + r * w, y + b * h, z);
    GX_Color1u32(color);
    GX_TexCoord2f32(r, b);
  }
  GX_End();
}
static void plain(void) { GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP_NULL, GX_COLOR0A0); }
static void textured(void *p, int w, int h, int fmt) {
  GXTexObj t;
  GX_InitTexObj(&t, p, w, h, fmt, GX_CLAMP, GX_CLAMP, GX_FALSE);
  GX_InitTexObjFilterMode(&t, GX_NEAR, GX_NEAR);
  GX_LoadTexObj(&t, GX_TEXMAP0);
  GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
  GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
}

int main(void) {
  VIDEO_Init();
  GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
  void *fb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
  VIDEO_Configure(mode); VIDEO_SetNextFramebuffer(fb); VIDEO_SetBlack(FALSE); VIDEO_Flush();
  void *fifo = memalign(32, 256 * 1024); memset(fifo, 0, 256 * 1024);
  GX_Init(fifo, 256 * 1024);
  GX_SetViewport(0, 0, 640, 480, 0, 1); GX_SetScissor(0, 0, 640, 480);
  GX_SetDispCopySrc(0, 0, 640, 480); GX_SetDispCopyDst(640, 480); GX_SetDispCopyYScale(1); GX_SetCopyFilter(GX_FALSE, 0, GX_FALSE, 0);
  Mtx44 p; guOrtho(p, 0, 480, 0, 640, 0, 1024); GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
  Mtx m; guMtxIdentity(m); GX_LoadPosMtxImm(m, GX_PNMTX0); GX_SetCurrentMtx(GX_PNMTX0);
  GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT); GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  GX_SetNumChans(1); GX_SetNumTexGens(1); GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY); GX_SetNumTevStages(1);
  GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
  GX_SetCullMode(GX_CULL_NONE); GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE); GX_SetColorUpdate(GX_TRUE); GX_SetAlphaUpdate(GX_TRUE);
  GX_SetZCompLoc(GX_TRUE); GX_SetFieldMode(GX_FALSE, GX_FALSE);
  void *fb2 = SYS_AllocateFramebuffer(mode);
  u8 *tex = memalign(32, 0x40000);
  uart("BENCH start");
  static const u8 formats[] = {GX_PF_RGB8_Z24, GX_PF_RGBA6_Z24};
  for (int f = 0; f < 2; f++) {
    GX_SetPixelFmt(formats[f], GX_ZC_LINEAR);
    GX_SetCopyClear((GXColor){0x11, 0x22, 0x33, 0x44}, 0xFFFFFF);
    plain();
    GX_CopyDisp(fb2, GX_TRUE);
    GX_CopyDisp(fb2, GX_TRUE);
    GX_ClearGPMetric(); load_bp(0x57000AAA);
    look();
    rect(0, 0, 100, 70, -512, 0xFF804020);
    rect(50, 30, 100, 70, -256, 0x3060C0A0);
    rect(20, 10, 60, 40, -768, 0x00FF00FF);  // hidden where the first is
    look();
    vu16 *counts = (vu16 *)0xCC001018;  // in, out of the early and late depth test, blended, copied
    for (int k = 0; k < 6; k++) say((u32)counts[k * 2 + 1] << 16 | counts[k * 2]);
    // Written by the processor, then drawn against.
    for (int k = 0; k < 4; k++) {
      *(vu32 *)(0xC8000000 | (20 + k) << 12 | 30 << 2) = 0x80112233 + k * 0x01010101;
      *(vu32 *)(0xC8400000 | (40 + k) << 12 | 60 << 2) = k * 0x100000;
    }
    for (int k = 0; k < 4; k++) say(argb(30, 20 + k)), say(depth(60, 40 + k));
    rect(58, 38, 4, 8, -900, 0xFFFFFFFF);
    rect(58, 38, 4, 8, -128, 0x123456FF);
    look();
    for (int k = 0; k < 4; k++) say(argb(60, 40 + k)), say(depth(60, 40 + k));
    // A texture from the framebuffer in several formats, drawn back beside it.
    static const u32 copies[][2] = {{GX_TF_RGBA8, GX_TF_RGBA8}, {GX_TF_RGB565, GX_TF_RGB565}, {GX_TF_RGB5A3, GX_TF_RGB5A3}, {GX_CTF_R8, GX_TF_I8},
                                    {GX_CTF_RA8, GX_TF_IA8}, {GX_TF_IA4, GX_TF_IA4}, {GX_TF_I4, GX_TF_I4}, {GX_TF_Z24X8, GX_TF_RGBA8}, {GX_TF_Z16, GX_TF_IA8}};
    for (int k = 0; k < 9; k++) {
      GX_SetTexCopySrc(0, 0, 160, 112); GX_SetTexCopyDst(k & 1 ? 80 : 160, k & 1 ? 56 : 112, copies[k][0], k & 1);
      GX_CopyTex(tex, GX_FALSE); GX_PixModeSync();
      GX_InvalidateTexAll();
      textured(tex, k & 1 ? 80 : 160, k & 1 ? 56 : 112, copies[k][1]);
      GX_SetZMode(GX_FALSE, GX_LEQUAL, GX_FALSE);
      rect(200, 120, 160, 112, -1, 0);
      GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
      GX_DrawDone();
      static const s16 at[][2] = {{10, 10}, {70, 50}, {140, 90}, {158, 110}};
      for (int j = 0; j < 4; j++) say(argb(200 + at[j][0], 120 + at[j][1]));
      // The same memory as a texture of another shape, then written over by the processor.
      if (k == 0) {
        textured(tex + 64, 4, 4, GX_TF_RGB565);
        rect(400, 120, 16, 16, -1, 0);
        GX_DrawDone(); say(argb(402, 122)); say(argb(414, 134));
        memset(tex, 0x5A, 0x1000); DCFlushRange(tex, 0x1000); GX_InvalidateTexAll();
        textured(tex, 160, 112, GX_TF_RGBA8);
        rect(400, 200, 160, 112, -1, 0);
        GX_DrawDone(); say(argb(402, 202)); say(argb(402, 202 + 60));
      }
      plain();
    }
    // The same bits read as the other format.
    GX_SetPixelFmt(formats[1 - f], GX_ZC_LINEAR); GX_PixModeSync();
    rect(140, 90, 20, 20, -64, 0xA0B0C0D0);
    look();
  }
  uart("BENCH end");
  *(vu32 *)0xCC003024 = 0;
  for (;;);
}
