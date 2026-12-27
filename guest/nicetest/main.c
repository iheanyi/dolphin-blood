// Scenes for the settings that make pictures nicer than the console's. Each stays for 40 fields:
//   0 a slope in each of the twelve ways of filtering
//   1 the same slopes, all as `--filter nearest` should make them
//   2 the same slopes, all as `--filter linear` should make them
//   3 a floor to the horizon, for anisotropic filtering
//   4 a floor and a flat sign, made for a screen of 4:3
//   5 the same made for 16:9
//   6 one colour behind a turned square of another, for antialiasing
//   7 the same with half of a third colour over the edges
//   8 depths of the same, copied to a texture and shown
#include <gccore.h>
#include <malloc.h>
#include <string.h>

#define SIZE 128
static u8 *image;
static u32 base[SIZE * SIZE];

// An RGBA8 texture of squares, lines and dots with all of its smaller versions.
static void paint(void) {
  u32 seed = 1;
  for (int y = 0; y < SIZE; y++)
    for (int x = 0; x < SIZE; x++) {
      seed = seed * 1103515245 + 12345;
      u32 v = ((x >> 4 ^ y >> 4) & 1) ? 0xE0C080FF : 0x204060FF;
      if ((x & 15) == 0 || (y & 31) == 0) v = 0xFFFFFFFF;
      if ((seed >> 16 & 15) == 0) v = 0xD02020FF;
      base[y * SIZE + x] = v;
    }
  u8 *p = image;
  for (int n = SIZE; n; n /= 2) {
    for (int ty = 0; ty < n; ty += 4)
      for (int tx = 0; tx < n; tx += 4, p += 64)
        for (int k = 0; k < 16; k++) {
          u32 v = base[((ty + k / 4) % n) * n + (tx + k % 4) % n];
          p[k * 2] = v; p[k * 2 + 1] = v >> 24; p[k * 2 + 32] = v >> 16; p[k * 2 + 33] = v >> 8;
        }
    for (int y = 0; y < n / 2; y++)
      for (int x = 0; x < n / 2; x++) {
        u32 v = 0;
        for (int b = 0; b < 32; b += 8) {
          u32 s = 2;
          for (int k = 0; k < 4; k++) s += base[(y * 2 + k / 2) * n + x * 2 + k % 2] >> b & 255;
          v |= s / 4 << b;
        }
        base[y * n / 2 + x] = v;
      }
  }
  DCFlushRange(image, p - image);
}

static void use(int min, int mag) {
  GXTexObj t;
  int mips = min >= GX_NEAR_MIP_NEAR;
  GX_InitTexObj(&t, image, SIZE, SIZE, GX_TF_RGBA8, GX_REPEAT, GX_MIRROR, mips);
  GX_InitTexObjLOD(&t, min, mag, 0, mips ? 6 : 0, mips ? -0.25f : 0, GX_DISABLE, GX_DISABLE, GX_ANISO_1);
  GX_LoadTexObj(&t, GX_TEXMAP0);
}
// A plane that goes from the bottom near the viewer to the horizon.
static void slope(int x, int y, int w, int h, float shape, float turn, float far, float times) {
  GX_SetViewport(x, y, w, h, 0, 1); GX_SetScissor(x, y, w, h);
  Mtx44 p; guPerspective(p, 60, shape, 0.5f, 200); GX_LoadProjectionMtx(p, GX_PERSPECTIVE);
  Mtx m, r; guMtxRotDeg(r, 'z', turn); guMtxTrans(m, 0, -1, 0); guMtxConcat(r, m, m); GX_LoadPosMtxImm(m, GX_PNMTX0);
  GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
  GX_Position3f32(-far, 0, -far); GX_TexCoord2f32(-times, times);
  GX_Position3f32(far, 0, -far); GX_TexCoord2f32(times, times);
  GX_Position3f32(far, 0, -0.6f); GX_TexCoord2f32(times, 0);
  GX_Position3f32(-far, 0, -0.6f); GX_TexCoord2f32(-times, 0);
  GX_End();
}
static void sign(void) {
  Mtx44 p; guOrtho(p, 0, 480, 0, 640, 0, 10); GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
  Mtx m; guMtxIdentity(m); GX_LoadPosMtxImm(m, GX_PNMTX0);
  GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
  for (int k = 0; k < 4; k++) { int r = k == 1 || k == 2, b = k > 1; GX_Position3f32(40 + r * 96, 40 + b * 96, -1); GX_TexCoord2f32(r, b); }
  GX_End();
}

// A square turned a little, or everything, in one colour.
static void flat(int all, float z, u32 color) {
  static const s16 at[8] = {150, 70, 530, 130, 470, 410, 90, 350}, over[8] = {0, 0, 640, 0, 640, 480, 0, 480};
  Mtx44 p; guOrtho(p, 0, 480, 0, 640, 0, 10); GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
  Mtx m; guMtxIdentity(m); GX_LoadPosMtxImm(m, GX_PNMTX0);
  GX_SetTevColor(GX_TEVREG0, (GXColor){color >> 24, color >> 16, color >> 8, color});
  GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
  for (int k = 0; k < 4; k++) { const s16 *q = (all ? over : at) + k * 2; GX_Position3f32(q[0], q[1], z); GX_TexCoord2f32(0, 0); }
  GX_End();
}
static void edges(int scene) {
  static u8 *copy;
  GX_SetViewport(0, 0, 640, 480, 0, 1); GX_SetScissor(0, 0, 640, 480);
  GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0); GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
  flat(1, -8, 0x203040FF);
  flat(0, -4, 0xE0A060FF);
  if (scene == 7) {
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    flat(1, -2, 0x20FF2080);
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
  }
  GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
  if (scene == 8) {
    if (!copy) copy = memalign(32, GX_GetTexBufferSize(640, 480, GX_TF_Z24X8, GX_FALSE, 0));
    GX_SetTexCopySrc(0, 0, 640, 480); GX_SetTexCopyDst(640, 480, GX_TF_Z24X8, GX_FALSE); GX_CopyTex(copy, GX_FALSE); GX_PixModeSync();
    DCInvalidateRange(copy, 640 * 480 * 4);
    GXTexObj t; GX_InitTexObj(&t, copy, 640, 480, GX_TF_Z24X8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjLOD(&t, GX_NEAR, GX_NEAR, 0, 0, 0, GX_DISABLE, GX_DISABLE, GX_ANISO_1); GX_InvalidateTexAll(); GX_LoadTexObj(&t, GX_TEXMAP0);
    Mtx44 p; guOrtho(p, 0, 480, 0, 640, 0, 10); GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
    for (int k = 0; k < 4; k++) { int r = k == 1 || k == 2, b = k > 1; GX_Position3f32(r * 640, b * 480, -1); GX_TexCoord2f32(r, b); }
    GX_End();
    GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
  }
}

int main(void) {
  VIDEO_Init();
  GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
  void *fb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
  VIDEO_Configure(mode); VIDEO_SetNextFramebuffer(fb); VIDEO_SetBlack(FALSE); VIDEO_Flush();
  void *fifo = memalign(32, 256 * 1024); memset(fifo, 0, 256 * 1024);
  GX_Init(fifo, 256 * 1024);
  GX_SetDispCopySrc(0, 0, 640, 480); GX_SetDispCopyDst(640, 480); GX_SetDispCopyYScale(1); GX_SetCopyFilter(GX_FALSE, 0, GX_FALSE, 0);
  GX_SetCopyClear((GXColor){0x40, 0x60, 0x90, 0xFF}, 0xFFFFFF);
  GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
  GX_SetCurrentMtx(GX_PNMTX0);
  GX_ClearVtxDesc(); GX_SetVtxDesc(GX_VA_POS, GX_DIRECT); GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0); GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  GX_SetNumChans(0); GX_SetNumTexGens(1); GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY); GX_SetNumTevStages(1);
  GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE); GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
  GX_SetCullMode(GX_CULL_NONE); GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE); GX_SetColorUpdate(GX_TRUE);
  image = memalign(32, SIZE * SIZE * 6);
  paint();
  GX_CopyDisp(fb, GX_TRUE);
  for (int field = 0; field < 360; field++) {
    int scene = field / 40;
    if (scene < 3) {
      for (int k = 0; k < 12; k++) {
        int min = k % 6, mag = k / 6, mips = min >= GX_NEAR_MIP_NEAR;
        if (scene == 1) min = mips ? GX_NEAR_MIP_NEAR : GX_NEAR, mag = GX_NEAR;
        if (scene == 2) min = mips ? GX_LIN_MIP_LIN : GX_LINEAR, mag = GX_LINEAR;
        use(min, mag);
        slope(k % 4 * 160, k / 4 * 160, 160, 160, 1, k * 9 - 50, 20, 8);
      }
    } else if (scene > 5) {
      edges(scene);
    } else {
      use(GX_LIN_MIP_LIN, GX_LINEAR);
      slope(0, 0, 640, 480, scene == 5 ? 16 / 9.f : 4 / 3.f, 20, 60, 24);
      if (scene > 3) sign();
    }
    GX_DrawDone();
    GX_CopyDisp(fb, GX_TRUE); GX_DrawDone();
    VIDEO_WaitVSync();
  }
  *(vu32 *)0xCC003024 = 0;
  for (;;);
}
