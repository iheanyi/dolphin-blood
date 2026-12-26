/* Shows what each controller port reports, and how often each button was pressed. */
#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
  static const struct { u16 bit; const char *name; } keys[] = {
    {PAD_BUTTON_A, "A"}, {PAD_BUTTON_B, "B"}, {PAD_BUTTON_X, "X"}, {PAD_BUTTON_Y, "Y"}, {PAD_BUTTON_START, "START"}, {PAD_TRIGGER_Z, "Z"},
    {PAD_TRIGGER_L, "L"}, {PAD_TRIGGER_R, "R"}, {PAD_BUTTON_UP, "UP"}, {PAD_BUTTON_DOWN, "DOWN"}, {PAD_BUTTON_LEFT, "LEFT"}, {PAD_BUTTON_RIGHT, "RIGHT"}};
  static int count[4][12];
  VIDEO_Init();
  PAD_Init();
  GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
  void *fb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
  console_init(fb, 20, 20, mode->fbWidth, mode->xfbHeight, mode->fbWidth * VI_DISPLAY_PIX_SZ);
  VIDEO_Configure(mode);
  VIDEO_SetNextFramebuffer(fb);
  VIDEO_SetBlack(FALSE);
  VIDEO_Flush();
  VIDEO_WaitVSync();
  for (;;) {
    u32 there = PAD_ScanPads();
    printf("\x1b[2;0H");
    for (int p = 0; p < 4; p++) {
      if (!(there & 1 << p)) { printf("Port %d: nothing connected%40s\n\n\n\n", p + 1, ""); continue; }
      printf("Port %d: stick %4d %4d  C %4d %4d  L %3d  R %3d\n", p + 1, PAD_StickX(p), PAD_StickY(p), PAD_SubStickX(p), PAD_SubStickY(p), PAD_TriggerL(p), PAD_TriggerR(p));
      u16 down = PAD_ButtonsDown(p), held = PAD_ButtonsHeld(p);
      for (int k = 0; k < 12; k++) {
        if (down & keys[k].bit) count[p][k]++;
        printf("%s%s:%-3d%s", held & keys[k].bit ? "[" : " ", keys[k].name, count[p][k], held & keys[k].bit ? "]" : " ");
        if (k == 5) printf("\n");
      }
      printf("\n\n");
      if (down & PAD_BUTTON_A) PAD_ControlMotor(p, PAD_MOTOR_RUMBLE);
      if (PAD_ButtonsUp(p) & PAD_BUTTON_A) PAD_ControlMotor(p, PAD_MOTOR_STOP);
    }
    VIDEO_WaitVSync();
  }
}
