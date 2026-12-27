// Reading the framebuffer with the processor, between anything else that may change it: draws of colours, depths or
// both, copies with and without a clear, changes of the pixel format and writes by the processor, in random order.
// Renderers that ask for squares before the game reads them have to give what one that never does gives.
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
// Depths have the top bit of their number set, as they may be a step off where the hardware makes them.
static void say(int depth, u32 v) {
  char b[24] = "BENCH d";
  u32 n = count | depth << 15;
  for (int k = 0; k < 4; k++) b[7 + k] = "0123456789abcdef"[n >> (12 - k * 4) & 15];
  b[11] = ' ';
  for (int k = 0; k < 8; k++) b[12 + k] = "0123456789abcdef"[v >> (28 - k * 4) & 15];
  count++;
  uart(b);
}
static u32 seed = 1;
static u32 below(u32 n) { seed = seed * 1103515245 + 12345; return (seed >> 16 & 0x7FFF) % n; }
static vu32 *pixel(int x, int y, int depth) { return (vu32 *)(0xC8000000 | depth << 22 | y << 12 | x << 2); }
static void rect(f32 x, f32 y, f32 w, f32 h, f32 z, u32 color) {
  GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
  for (int k = 0; k < 4; k++) {
    GX_Position3f32(x + (k == 1 || k == 2) * w, y + (k > 1) * h, -z);
    GX_Color1u32(color);
  }
  GX_End();
}
// Waits for the GPU without its telling, or with a signal, when a renderer may look ahead.
static void drain(int how) {
  if (how == 0) { GX_DrawDone(); return; }
  if (how == 1) GX_SetDrawSync(below(0x10000));
  GX_Flush();
  u8 over, under, idle, done, stop;
  do GX_GetGPStatus(&over, &under, &idle, &done, &stop); while (!idle || !done);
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
  GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
  GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  GX_SetNumChans(1); GX_SetNumTexGens(0); GX_SetNumTevStages(1);
  GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
  GX_SetCullMode(GX_CULL_NONE); GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE); GX_SetColorUpdate(GX_TRUE); GX_SetAlphaUpdate(GX_TRUE);
  GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_COPY); GX_SetFieldMode(GX_FALSE, GX_FALSE);
  GX_SetPixelFmt(GX_PF_RGBA6_Z24, GX_ZC_LINEAR); GX_SetDither(GX_FALSE);
  GX_SetCopyClear((GXColor){0x10, 0x20, 0x30, 0x40}, 0xFFFFFF);
  GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
  u32 *tex = memalign(32, 0x10000);
  GX_SetTexCopySrc(0, 0, 128, 128); GX_SetTexCopyDst(128, 128, GX_TF_RGBA8, GX_FALSE);
  GX_CopyDisp(fb, GX_TRUE); GX_DrawDone();
  uart("BENCH start");
  int six = 1, wx = 0, wy = 0; // where the processor last wrote
  for (int k = 0; k < 256; k++) {
    // Reads keep to a few squares, others after every 64 pictures.
    for (int p = 0; p < 4; p++) {
      int left = 40 + k / 16 % 8 * 64, top = 40 + k / 16 / 8 * 192;
      for (int n = 4 + below(12); n--;) {
        int x = left + below(56), y = top + below(56);
        u32 color = below(0x8000) << 17 | below(0x8000) << 2 | below(4);
        switch (below(12)) {
        case 0: case 1: rect(x - 32, y - 32, 40, 40, 1 + below(1000), color); break;
        case 2:
          GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_FALSE); rect(x - 32, y - 32, 40, 40, 1, color); GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE); break;
        case 3:
          GX_SetColorUpdate(GX_FALSE); GX_SetAlphaUpdate(GX_FALSE); rect(x - 32, y - 32, 40, 40, 1 + below(1000), color);
          GX_SetColorUpdate(GX_TRUE); GX_SetAlphaUpdate(GX_TRUE); break;
        case 4: case 5: GX_CopyTex(tex, GX_FALSE); break;
        case 6:
          GX_SetTexCopySrc(left & ~1, top & ~1, 32, 32); GX_SetTexCopyDst(32, 32, GX_TF_RGBA8, GX_FALSE);
          GX_SetCopyClear((GXColor){color >> 24, color >> 16, color >> 8, color}, color & 0xFFFFFF); GX_CopyTex(tex, GX_TRUE);
          GX_SetTexCopySrc(0, 0, 128, 128); GX_SetTexCopyDst(128, 128, GX_TF_RGBA8, GX_FALSE); break;
        case 7:
          six = !six; GX_SetPixelFmt(six ? GX_PF_RGBA6_Z24 : GX_PF_RGB8_Z24, GX_ZC_LINEAR); GX_PixModeSync(); break;
        case 8: case 9:
          drain(2); wx = x; wy = y;
          if (below(2)) *pixel(x, y, 0) = color; else *pixel(x, y, 1) = color & 0xFFFFFF;
          // The GPU goes on elsewhere, with colours or depths alone.
          if (below(2)) GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_FALSE); else { GX_SetColorUpdate(GX_FALSE); GX_SetAlphaUpdate(GX_FALSE); }
          rect(0, 0, 8, 8, 1, color);
          GX_SetZMode(GX_TRUE, GX_ALWAYS, GX_TRUE); GX_SetColorUpdate(GX_TRUE); GX_SetAlphaUpdate(GX_TRUE); break;
        default: break;
        }
        if (below(3) == 0) {
          drain(below(3));
          for (int q = 1 + below(3); q--;) {
            int again = below(2) && wx >= left && wx < left + 56 && wy >= top && wy < top + 56, rx = left + below(56), ry = top + below(56);
            int depth = below(2);
            say(depth, *pixel(again ? wx : rx, again ? wy : ry, depth));
          }
        }
      }
      GX_CopyDisp(fb, below(8) ? GX_TRUE : GX_FALSE);
      if (below(2)) GX_DrawDone();
    }
  }
  uart("BENCH end");
  *(vu32 *)0xCC003024 = 0;
  for (;;);
}
