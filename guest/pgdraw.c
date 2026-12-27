// What the settings about graphics are for: flat pictures that have to meet at a higher resolution, copies of the
// framebuffer read by the processor, mipmaps that hold something else on purpose, vertices without a colour. The box
// around what was drawn is here too.
// With the settings on, any renderer at any resolution has to give what the console's resolution gives.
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
static u32 argb(int x, int y) { return *(vu32 *)(0xC8000000 | y << 12 | x << 2); }
static u32 hash(const void *p, u32 n) { u32 h = 2166136261u; for (u32 k = 0; k < n / 4; k++) h = (h ^ ((const u32 *)p)[k]) * 16777619; return h; }
static void rect(f32 x, f32 y, f32 w, f32 h, u32 color, int colored) {
  GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
  for (int k = 0; k < 4; k++) {
    int r = k == 1 || k == 2, b = k > 1;
    GX_Position3f32(x + r * w, y + b * h, -10);
    if (colored) GX_Color1u32(color);
    GX_TexCoord2f32(r, b);
  }
  GX_End();
}
static void plain(void) { GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP_NULL, GX_COLOR0A0); }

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
  GX_SetCullMode(GX_CULL_NONE); GX_SetZMode(GX_FALSE, GX_LEQUAL, GX_FALSE); GX_SetColorUpdate(GX_TRUE); GX_SetAlphaUpdate(GX_TRUE);
  GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_COPY); GX_SetFieldMode(GX_FALSE, GX_FALSE);
  GX_SetPixelFmt(GX_PF_RGBA6_Z24, GX_ZC_LINEAR); GX_SetDither(GX_FALSE);
  GX_SetCopyClear((GXColor){0x10, 0x20, 0x30, 0x40}, 0xFFFFFF);
  u32 *screen = SYS_AllocateFramebuffer(mode);
  u32 *tex = memalign(32, 0x10000), *own = memalign(32, 0x8000), *like = memalign(32, 0x8000);
  plain();
  GX_CopyDisp(screen, GX_TRUE); GX_CopyDisp(screen, GX_TRUE);
  uart("BENCH start");

  // Tiles that meet between pixels, over the clear colour; the copy shows a mixture wherever they miss one.
  f32 y = 8.3f;
  for (int j = 0; j < 12; j++) {
    f32 x = 8.7f, h = 5.0f + j * 0.37f;
    for (int i = 0; i < 12; i++) {
      f32 w = 4.0f + i * 0.61f;
      rect(x, y, w, h, i + j & 1 ? 0xF0C00CFF : 0x0C30C0A8, 1);
      x += w;
    }
    y += h;
  }
  GX_SetTexCopySrc(0, 0, 112, 112); GX_SetTexCopyDst(112, 112, GX_TF_RGBA8, GX_FALSE);
  memset(tex, 0x5A, 0x10000); DCFlushRange(tex, 0x10000);
  GX_CopyTex(tex, GX_FALSE); GX_PixModeSync(); GX_DrawDone();
  DCInvalidateRange(tex, 0x10000);
  for (int k = 0; k < 28; k++) say(hash(tex + k * 448, 1792));
  for (int k = 0; k < 24; k++) say(argb(8 + k * 4, 60));

  // The finished picture, in the form for the screen.
  count = 0x100;
  memset(screen, 0x5A, 640 * 480 * 2); DCFlushRange(screen, 640 * 480 * 2);
  GX_CopyDisp(screen, GX_FALSE); GX_DrawDone();
  DCInvalidateRange(screen, 640 * 480 * 2);
  for (int k = 0; k < 16; k++) say(hash(screen + k * 7 * 320, 640));

  // A colour of its own for each level, then nearly the same: only the first has to stay at its distance.
  count = 0x200;
  static const u32 mine[] = {0xFFFF, 0xFF00, 0x00FF, 0x8040, 0x2010}, a[] = {0xFFFF, 0xFFFF, 0x0000, 0xFFFF, 0x0000};
  for (int t = 0; t < 2; t++) {
    u16 *q = (u16 *)(t ? like : own);
    for (int l = 0; l < 5; l++) for (int b = 0; b < (64 >> l) * (64 >> l) / 16; b++) {
      u16 ar = t ? 0xFF80 + l * 6 : a[l] & 0xFF00 | mine[l] >> 8, gb = t ? 0x8080 : (mine[l] & 0xFF) * 0x0101;
      for (int k = 0; k < 16; k++) *q++ = ar;
      for (int k = 0; k < 16; k++) *q++ = gb;
    }
    DCFlushRange(t ? like : own, 0x8000);
    GX_InvalidateTexAll();
    GXTexObj o;
    GX_InitTexObj(&o, t ? like : own, 64, 64, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_TRUE);
    GX_InitTexObjLOD(&o, GX_NEAR_MIP_NEAR, GX_NEAR, 0, 4, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
    GX_LoadTexObj(&o, GX_TEXMAP0);
    GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    static const u8 size[] = {100, 60, 30, 15, 8, 4};
    int x = 8;
    for (int k = 0; k < 6; k++) { rect(x, 200 + t * 110, size[k], size[k], 0, 1); x += size[k] + 8; }
    GX_DrawDone();
    count = 0x200 + t * 0x10; x = 8;
    for (int k = 0; k < 6; k++) { say(argb(x + size[k] / 2, 200 + t * 110 + size[k] / 2)); x += size[k] + 8; }
  }

  // One texel of a large texture changes, which only a look at all of it can tell.
  count = 0x400;
  u8 *big = memalign(32, 0x10000);
  memset(big, 0x20, 0x10000); DCFlushRange(big, 0x10000);
  for (int t = 0; t < 4; t++) {
    // In blocks of 8 by 4: texel (8 t + 3, 100) of 256 by 256.
    if (t) { big[25 * 0x400 + t * 32 + 3] = 0x20 + t * 0x40; DCFlushRange(big, 0x10000); }
    GX_InvalidateTexAll();
    GXTexObj o;
    GX_InitTexObj(&o, big, 256, 256, GX_TF_I8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjFilterMode(&o, GX_NEAR, GX_NEAR);
    GX_LoadTexObj(&o, GX_TEXMAP0);
    rect(300, 100, 256, 256, 0, 1);
    GX_DrawDone();
    for (int k = 0; k < 4; k++) say(argb(300 + k * 8 + 3, 200));
  }

  // The box around what was drawn: nothing, one shape, two, one cut by the scissors, one behind another, one whose alpha
  // fails, and one between pixels.
  count = 0x500;
  plain();
  // -1 isn't told: Dolphin overlooks the first zeros that a program sets, so there the box still holds all until now.
  for (int t = -1; t < 7; t++) {
    GX_DrawDone(); GX_ClearBoundingBox();
    if (t == 3) GX_SetScissor(420, 310, 21, 33);
    if (t == 4) GX_SetZMode(GX_TRUE, GX_NEVER, GX_FALSE);
    if (t == 5) GX_SetAlphaCompare(GX_GREATER, 0x80, GX_AOP_AND, GX_ALWAYS, 0);
    if (t) rect(t == 6 ? 401.4f : 401, t == 6 ? 301.7f : 301, 53, 47, 0x40506070, 1);
    if (t == 2) rect(500, 280, 7, 9, 0x40506070, 1);
    GX_SetScissor(0, 0, 640, 480); GX_SetZMode(GX_FALSE, GX_LEQUAL, GX_FALSE); GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GX_DrawDone();
    u16 top, bottom, left, right;
    GX_ReadBoundingBox(&top, &bottom, &left, &right);
    if (t >= 0) { say(left << 16 | right); say(top << 16 | bottom); }
  }

  // No colour in the vertices.
  count = 0x300;
  plain();
  GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR); GX_PixModeSync();
  GX_SetVtxDesc(GX_VA_CLR0, GX_NONE);
  rect(300, 20, 20, 20, 0, 0);
  GX_DrawDone(); say(argb(310, 30));
  uart("BENCH end");
  *(vu32 *)0xCC003024 = 0;
  for (;;);
}
