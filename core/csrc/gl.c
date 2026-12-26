// The hardware renderer's hands: an OpenGL context and the few operations `gl.blood` asks for. What to
// draw and the shaders are decided there. Everything is loaded at run time, so nothing has to be linked:
// OpenGL 4.1 on macOS, OpenGL ES 3 through EGL on Android. With GEKKO_GLES=DIR, a directory holding
// ANGLE's libEGL and libGLESv2, macOS uses OpenGL ES too, which is how that path is tested.
//
// All calls come from the machine's thread. The embedded framebuffer is kept with its top row first.
#if defined(__APPLE__)
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#else
#include <GLES3/gl3.h>
#endif
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define EFB_W 640
#define EFB_H 528
#define SMALL_H 1024  // a copy to the screen can be stretched past the framebuffer's height
#ifndef GL_SAMPLES_PASSED
#define GL_SAMPLES_PASSED 0x8914
#endif
#ifndef GL_COLOR_LOGIC_OP
#define GL_COLOR_LOGIC_OP 0x0BF2
#endif
#define DEPTH_CLAMP 0x864F

// Return type, name, parameters.
#define GL_FUNCS(F) \
  F(void, ActiveTexture, (GLenum)) F(void, AttachShader, (GLuint, GLuint)) F(void, BeginQuery, (GLenum, GLuint)) \
  F(void, BindAttribLocation, (GLuint, GLuint, const char *)) F(void, BindBuffer, (GLenum, GLuint)) \
  F(void, BindBufferRange, (GLenum, GLuint, GLuint, GLintptr, GLsizeiptr)) F(void, BindFramebuffer, (GLenum, GLuint)) \
  F(void, BindSampler, (GLuint, GLuint)) F(void, BindTexture, (GLenum, GLuint)) F(void, BindVertexArray, (GLuint)) \
  F(void, BlendEquationSeparate, (GLenum, GLenum)) F(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
  F(void, BufferData, (GLenum, GLsizeiptr, const void *, GLenum)) F(GLenum, CheckFramebufferStatus, (GLenum)) \
  F(void, ClearBufferfv, (GLenum, GLint, const GLfloat *)) F(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
  F(void, CompileShader, (GLuint)) F(GLuint, CreateProgram, (void)) F(GLuint, CreateShader, (GLenum)) \
  F(void, DeleteProgram, (GLuint)) F(void, DeleteShader, (GLuint)) F(void, DeleteTextures, (GLsizei, const GLuint *)) \
  F(void, DepthFunc, (GLenum)) F(void, DepthMask, (GLboolean)) F(void, Disable, (GLenum)) \
  F(void, DrawArrays, (GLenum, GLint, GLsizei)) F(void, Enable, (GLenum)) F(void, EnableVertexAttribArray, (GLuint)) \
  F(void, EndQuery, (GLenum)) F(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
  F(void, GenBuffers, (GLsizei, GLuint *)) F(void, GenFramebuffers, (GLsizei, GLuint *)) F(void, GenQueries, (GLsizei, GLuint *)) \
  F(void, GenSamplers, (GLsizei, GLuint *)) F(void, GenTextures, (GLsizei, GLuint *)) F(void, GenVertexArrays, (GLsizei, GLuint *)) \
  F(GLenum, GetError, (void)) F(void, GetIntegerv, (GLenum, GLint *)) F(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, char *)) \
  F(void, GetProgramiv, (GLuint, GLenum, GLint *)) F(void, GetQueryObjectuiv, (GLuint, GLenum, GLuint *)) \
  F(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(void, GetShaderiv, (GLuint, GLenum, GLint *)) \
  F(const GLubyte *, GetString, (GLenum)) F(const GLubyte *, GetStringi, (GLenum, GLuint)) \
  F(GLuint, GetUniformBlockIndex, (GLuint, const char *)) F(GLint, GetUniformLocation, (GLuint, const char *)) \
  F(void, LinkProgram, (GLuint)) F(void *, MapBufferRange, (GLenum, GLintptr, GLsizeiptr, GLbitfield)) \
  F(void, PixelStorei, (GLenum, GLint)) F(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
  F(void, SamplerParameteri, (GLuint, GLenum, GLint)) F(void, SamplerParameterf, (GLuint, GLenum, GLfloat)) \
  F(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) F(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) \
  F(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
  F(void, TexParameteri, (GLenum, GLenum, GLint)) \
  F(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
  F(void, Uniform1i, (GLint, GLint)) F(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
  F(void, Uniform4i, (GLint, GLint, GLint, GLint, GLint)) F(void, UniformBlockBinding, (GLuint, GLuint, GLuint)) \
  F(GLboolean, UnmapBuffer, (GLenum)) F(void, UseProgram, (GLuint)) \
  F(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
  F(void, Viewport, (GLint, GLint, GLsizei, GLsizei))
#define DECLARE(r, n, p) static r(*x##n) p;
GL_FUNCS(DECLARE)
static void (*xLogicOp)(GLenum);
static void (*xTextureBarrier)(void);
static void (*xGetProgramBinary)(GLuint, GLsizei, GLsizei *, GLenum *, void *);
static void (*xProgramBinary)(GLuint, GLenum, const void *, GLsizei);
static void (*xProgramParameteri)(GLuint, GLenum, GLint);

// Writes a line to the game's log and the terminal, or Android's log.
extern void host_log_line(const uint8_t *s, size_t n);
static void tell(const char *f, ...) {
  char b[8192];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  host_log_line((const uint8_t *)b, strlen(b));
#if defined(__ANDROID__)
  static int (*write)(int, const char *, const char *);
  if (!write) write = (int (*)(int, const char *, const char *))dlsym(dlopen("liblog.so", RTLD_NOW), "__android_log_write");
  if (write) write(4, "dolphin-blood", b);
#else
  fprintf(stderr, "%s\n", b);
#endif
}

// ---- Context ----------------------------------------------------------------------------------------

#define CAP_ES 1       // OpenGL ES: another shader dialect, no logic operations
#define CAP_FETCH 2    // a shader can read the pixel it is about to write
#define CAP_DUAL 4     // a shader can give the blender a second colour
#define CAP_LOGIC 8
#define CAP_CLAMP 16   // depth can be clamped instead of clipped
#define CAP_BINARY 32  // compiled programs can be saved
#define CAP_COUNT 64   // queries count pixels instead of only noticing them
#define CAP_BARRIER 128 // CAP_FETCH by way of a texture, one triangle at a time
static uint32_t caps;
static int hidden;  // the context is one made here

typedef void *(*loader)(const char *);
static void *(*egl_proc)(const char *);
static void *gl_lib;
static void *load(const char *name) {
  void *p = gl_lib ? dlsym(gl_lib, name) : 0;
  return p || !egl_proc ? p : egl_proc(name);
}

static void *edpy, *econf, *ectx, *esurf, *ewin;
static void *(*eCreateWindowSurface)(void *, void *, void *, const int32_t *);
static unsigned (*eMakeCurrent)(void *, void *, void *, void *), (*eSwapBuffers)(void *, void *), (*eDestroySurface)(void *, void *);
static unsigned (*eQuerySurface)(void *, void *, int32_t, int32_t *), (*eSwapInterval)(void *, int32_t);

// Makes an OpenGL ES 3 context that draws nowhere yet.
static int open_egl(const char *dir) {
  char name[1100];
#if defined(__APPLE__)
  snprintf(name, sizeof name, "%s/libEGL.dylib", dir);
  void *lib = dlopen(name, RTLD_NOW);
  snprintf(name, sizeof name, "%s/libGLESv2.dylib", dir);
#else
  (void)dir;
  void *lib = dlopen("libEGL.so", RTLD_NOW);
  snprintf(name, sizeof name, "libGLESv3.so");
#endif
  gl_lib = dlopen(name, RTLD_NOW);
  if (!lib || !gl_lib) return 0;
  egl_proc = (void *(*)(const char *))dlsym(lib, "eglGetProcAddress");
  void *(*getDisplay)(void *) = (void *(*)(void *))dlsym(lib, "eglGetDisplay");
  unsigned (*init)(void *, int32_t *, int32_t *) = (unsigned (*)(void *, int32_t *, int32_t *))dlsym(lib, "eglInitialize");
  unsigned (*choose)(void *, const int32_t *, void **, int32_t, int32_t *) =
      (unsigned (*)(void *, const int32_t *, void **, int32_t, int32_t *))dlsym(lib, "eglChooseConfig");
  void *(*context)(void *, void *, void *, const int32_t *) = (void *(*)(void *, void *, void *, const int32_t *))dlsym(lib, "eglCreateContext");
  void *(*pbuffer)(void *, void *, const int32_t *) = (void *(*)(void *, void *, const int32_t *))dlsym(lib, "eglCreatePbufferSurface");
  eCreateWindowSurface = (void *(*)(void *, void *, void *, const int32_t *))dlsym(lib, "eglCreateWindowSurface");
  eMakeCurrent = (unsigned (*)(void *, void *, void *, void *))dlsym(lib, "eglMakeCurrent");
  eSwapBuffers = (unsigned (*)(void *, void *))dlsym(lib, "eglSwapBuffers");
  eDestroySurface = (unsigned (*)(void *, void *))dlsym(lib, "eglDestroySurface");
  eQuerySurface = (unsigned (*)(void *, void *, int32_t, int32_t *))dlsym(lib, "eglQuerySurface");
  eSwapInterval = (unsigned (*)(void *, int32_t))dlsym(lib, "eglSwapInterval");
#if defined(__APPLE__)
  void *(*platform)(int32_t, void *, const int32_t *) = (void *(*)(int32_t, void *, const int32_t *))egl_proc("eglGetPlatformDisplayEXT");
  static const int32_t metal[] = {0x3203, 0x3489, 0x3038};
  edpy = platform ? platform(0x3202, 0, metal) : getDisplay(0);
#else
  edpy = getDisplay(0);
#endif
  int32_t major, minor, n = 0;
  if (!edpy || !init(edpy, &major, &minor)) return 0;
  // Window and off-screen surfaces, OpenGL ES 3, 8 bits per colour.
  static const int32_t want[] = {0x3033, 5, 0x3040, 0x40, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3038};
  static const int32_t version[] = {0x3098, 3, 0x3038}, small[] = {0x3057, 16, 0x3056, 16, 0x3038};
  // The deepest come first, but the picture has 8 bits per colour.
  unsigned (*attribute)(void *, void *, int32_t, int32_t *) = (unsigned (*)(void *, void *, int32_t, int32_t *))dlsym(lib, "eglGetConfigAttrib");
  void *all[64];
  if (!choose(edpy, want, all, 64, &n) || n < 1) return 0;
  econf = all[0];
  for (int k = n - 1; k >= 0; k--) {
    int32_t red = 0, samples = 0;
    attribute(edpy, all[k], 0x3024, &red), attribute(edpy, all[k], 0x3031, &samples);
    if (red == 8 && samples == 0) econf = all[k];
  }
  ectx = context(edpy, econf, 0, version);
  esurf = pbuffer(edpy, econf, small);
  return ectx && eMakeCurrent(edpy, esurf, esurf, ectx);
}

static int has(const char *name) {
  GLint n = 0;
  xGetIntegerv(GL_NUM_EXTENSIONS, &n);
  for (GLint i = 0; i < n; i++)
    if (!strcmp((const char *)xGetStringi(GL_EXTENSIONS, (GLuint)i), name)) return 1;
  return 0;
}

// Draws the next pictures to an ANativeWindow, or nowhere if it is 0.
void gl_window(uint64_t window) {
  if (!edpy || ewin == (void *)window) return;
  void *next = window ? eCreateWindowSurface(edpy, econf, (void *)window, 0) : 0;
  void *was = ewin ? esurf : 0;
  static void *nowhere;
  if (!nowhere) nowhere = esurf;
  esurf = next ? next : nowhere;
  ewin = next ? (void *)window : 0;
  eMakeCurrent(edpy, esurf, esurf, ectx);
  if (was) eDestroySurface(edpy, was);
  // The machine keeps time itself.
  if (next) eSwapInterval(edpy, 0);
}

// ---- Objects ----------------------------------------------------------------------------------------

static int scale = 1, W = EFB_W, H = EFB_H;
static GLuint color_tex[2], depth_tex, mask_tex, efb_fbo[2], mask_fbo;  // the framebuffer has a spare colour half for conversions
static int cur;
static GLuint copy_fbo, ram_tex, small_fbo, small_tex, load_tex[2];  // one pixel per console pixel, for reading back and loading
static GLuint vbo, ubo, empty_vao, vaos[3][9][2];
static size_t vbo_at, ubo_at;
static GLint ubo_align;
#define VBO_SIZE (8u << 20)
#define UBO_SIZE (2u << 20)

static GLuint texture(GLenum inner, int w, int h, GLenum fmt, GLenum type) {
  GLuint t;
  xGenTextures(1, &t);
  xActiveTexture(GL_TEXTURE0);
  xBindTexture(GL_TEXTURE_2D, t);
  xTexImage2D(GL_TEXTURE_2D, 0, (GLint)inner, w, h, 0, fmt, type, 0);
  xTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  xTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  xTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  xTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return t;
}
static GLuint framebuffer(GLuint color, GLuint depth) {
  GLuint f;
  xGenFramebuffers(1, &f);
  xBindFramebuffer(GL_FRAMEBUFFER, f);
  xFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
  if (depth) xFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
  if (xCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) tell("gl: framebuffer %x", xCheckFramebufferStatus(GL_FRAMEBUFFER));
  return f;
}

// State that is often set to what it already is.
static GLuint now_prog, now_tex[9], now_samp[9];
static void forget(void) {
  now_prog = ~0u;
  memset(now_tex, 255, sizeof now_tex);
  memset(now_samp, 255, sizeof now_samp);
}
static void use(GLuint p) { if (now_prog != p) xUseProgram(now_prog = p); }
static void bind(int unit, GLuint tex, GLuint samp) {
  if (now_tex[unit] != tex) {
    xActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    xBindTexture(GL_TEXTURE_2D, now_tex[unit] = tex);
  }
  if (now_samp[unit] != samp) xBindSampler((GLuint)unit, now_samp[unit] = samp);
}

// ---- Programs ---------------------------------------------------------------------------------------

struct program { GLuint id; GLint at; };
static struct program *programs;
static uint32_t program_count, program_room;
static char cache_dir[1024], failure[4096];

static int quietly;  // trying what a driver can do
static GLuint compile(GLenum kind, const char *src, GLint n) {
  GLuint s = xCreateShader(kind);
  GLint ok;
  xShaderSource(s, 1, &src, &n);
  xCompileShader(s);
  xGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (ok) return s;
  if (quietly) return xDeleteShader(s), 0;
  xGetShaderInfoLog(s, sizeof failure, 0, failure);
  tell("gl: shader failed\n%s\n%.*s", failure, (int)n, src);
  xDeleteShader(s);
  return 0;
}
static uint64_t mix(uint64_t h, const void *p, size_t n) {
  for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 0x100000001B3ull;
  return h;
}
static void cache_name(char *out, size_t n, uint64_t h) { snprintf(out, n, "%s/%016llx.glp", cache_dir, (unsigned long long)h); }
static GLuint cached(uint64_t h) {
  char name[1100];
  cache_name(name, sizeof name, h);
  FILE *f = fopen(name, "rb");
  if (!f) return 0;
  struct stat st;
  GLuint p = 0;
  uint8_t *b = fstat(fileno(f), &st) == 0 && st.st_size > 4 ? malloc((size_t)st.st_size) : 0;
  if (b && fread(b, 1, (size_t)st.st_size, f) == (size_t)st.st_size) {
    GLint ok = 0;
    uint32_t fmt;
    memcpy(&fmt, b, 4);
    p = xCreateProgram();
    xProgramBinary(p, fmt, b + 4, (GLsizei)st.st_size - 4);
    xGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) xDeleteProgram(p), p = 0;
    while (xGetError()) {}
  }
  free(b);
  fclose(f);
  return p;
}
static void keep(uint64_t h, GLuint p) {
  GLint n = 0;
  xGetProgramiv(p, 0x8741, &n);  // GL_PROGRAM_BINARY_LENGTH
  uint8_t *b = n > 0 ? malloc((size_t)n + 4) : 0;
  if (!b) return;
  GLenum fmt = 0;
  xGetProgramBinary(p, n, &n, &fmt, b + 4);
  uint32_t word = fmt;
  memcpy(b, &word, 4);
  char name[1100], tmp[1110];
  cache_name(name, sizeof name, h);
  snprintf(tmp, sizeof tmp, "%s.new", name);
  FILE *f = xGetError() == 0 ? fopen(tmp, "wb") : 0;
  if (f) {
    int ok = fwrite(b, 1, (size_t)n + 4, f) == (size_t)n + 4;
    if (fclose(f) == 0 && ok) rename(tmp, name);
  }
  free(b);
}
static GLuint link_program(const char *vs, size_t vn, const char *fs, size_t fn) {
  uint64_t h = 0;
  if (cache_dir[0] && (caps & CAP_BINARY)) {
    // A driver update makes old programs useless, so its version is part of the name.
    h = mix(mix(0xCBF29CE484222325ull, vs, vn), fs, fn);
    for (int k = 0; k < 2; k++) { const char *s = (const char *)xGetString(k ? GL_VERSION : GL_RENDERER); h = mix(h, s, strlen(s)); }
    GLuint p = cached(h);
    if (p) return p;
  }
  GLuint v = compile(GL_VERTEX_SHADER, vs, (GLint)vn), f = compile(GL_FRAGMENT_SHADER, fs, (GLint)fn);
  if (!v || !f) return 0;
  GLuint p = xCreateProgram();
  xAttachShader(p, v);
  xAttachShader(p, f);
  if (h) xProgramParameteri(p, 0x8257, 1);  // GL_PROGRAM_BINARY_RETRIEVABLE_HINT
  xLinkProgram(p);
  xDeleteShader(v);
  xDeleteShader(f);
  GLint ok;
  xGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    xGetProgramInfoLog(p, sizeof failure, 0, failure);
    tell("gl: link failed\n%s\n%.*s", failure, (int)fn, fs);
    return xDeleteProgram(p), 0;
  }
  if (h) keep(h, p);
  return p;
}

// Whether the driver takes a fragment shader with an extension it says it has.
static int takes(const char *extension, const char *rest) {
  char fs[512];
  static const char vs[] = "#version 300 es\nvoid main(){gl_Position=vec4(0.0,0.0,0.0,1.0);}\n";
  snprintf(fs, sizeof fs, "#version 300 es\n#extension %s : require\nprecision highp float;\n%s\n", extension, rest);
  if (!has(extension)) return 0;
  quietly = 1;
  GLuint v = compile(GL_VERTEX_SHADER, vs, sizeof vs - 1), f = compile(GL_FRAGMENT_SHADER, fs, (GLint)strlen(fs));
  quietly = 0;
  GLint ok = 0;
  if (v && f) {
    GLuint p = xCreateProgram();
    xAttachShader(p, v), xAttachShader(p, f);
    xLinkProgram(p);
    xGetProgramiv(p, GL_LINK_STATUS, &ok);
    xDeleteProgram(p);
  }
  if (v) xDeleteShader(v);
  if (f) xDeleteShader(f);
  if (!ok) tell("gl: %s is announced but refused", extension);
  return ok;
}

// Returns the program's number, from 1, or 0 if the driver refuses it.
uint32_t gl_program(const uint8_t *vs, size_t vn, const uint8_t *fs, size_t fn) {
  GLuint p = link_program((const char *)vs, vn, (const char *)fs, fn);
  if (!p) return 0;
  use(p);
  for (int k = 0; k < 9; k++) {
    char name[3] = {'s', (char)('0' + k), 0};
    GLint at = xGetUniformLocation(p, name);
    if (at >= 0) xUniform1i(at, k);
  }
  GLuint block = xGetUniformBlockIndex(p, "U");
  if (block != GL_INVALID_INDEX) xUniformBlockBinding(p, block, 0);
  if (program_count == program_room) programs = realloc(programs, (program_room = program_room * 2 + 64) * sizeof *programs);
  programs[program_count++] = (struct program){p, xGetUniformLocation(p, "at")};
  return program_count;
}

// Small programs that cover a rectangle: `body` computes `o` from the pixel `p`.
struct pass { GLuint id; GLint a, b, c; };
static struct pass make_pass(const char *body) {
  char fs[4096], vs[512];
  const char *head = caps & CAP_ES ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n" : "#version 410 core\n";
  snprintf(vs, sizeof vs, "%svoid main(){gl_Position=vec4(gl_VertexID==1?3.0:-1.0,gl_VertexID==2?3.0:-1.0,0.0,1.0);}\n", head);
  snprintf(fs, sizeof fs, "%suniform sampler2D s0,s1;uniform ivec4 a,b;uniform vec4 c;layout(location=0) out vec4 o;\n"
           "void main(){ivec2 p=ivec2(gl_FragCoord.xy);\n%s}\n", head, body);
  struct pass q = {link_program(vs, strlen(vs), fs, strlen(fs)), 0, 0, 0};
  use(q.id);
  xUniform1i(xGetUniformLocation(q.id, "s0"), 0);
  xUniform1i(xGetUniformLocation(q.id, "s1"), 1);
  q.a = xGetUniformLocation(q.id, "a"), q.b = xGetUniformLocation(q.id, "b"), q.c = xGetUniformLocation(q.id, "c");
  return q;
}
static struct pass p_color, p_depth, p_load, p_format, p_copy, p_screen, p_show, p_yuyv;
static GLuint plain_sampler, smooth_sampler;

static void quiet(void) {
  xDisable(GL_BLEND);
  xDisable(GL_DEPTH_TEST);
  if (caps & CAP_LOGIC) xDisable(GL_COLOR_LOGIC_OP);
  xColorMask(1, 1, 1, 1);
  xBindVertexArray(empty_vao);
}
static void cover(GLuint fbo, int x, int y, int w, int h, int fw, int fh) {
  xBindFramebuffer(GL_FRAMEBUFFER, fbo);
  xViewport(0, 0, fw, fh);
  xScissor(x, y, w, h);
  xDrawArrays(GL_TRIANGLES, 0, 3);
}

// Starts the renderer: how 0 makes its own hidden context, 1 uses the calling thread's current one.
// Returns the capabilities, or 0 if there is no usable OpenGL.
uint32_t gl_open(uint32_t how, uint32_t times, const uint8_t *dir, size_t dir_len) {
  hidden = how == 0;
#if defined(__APPLE__)
  const char *angle = getenv("GEKKO_GLES");
  if (angle && how == 0) {
    if (!open_egl(angle)) return 0;
  } else {
    gl_lib = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_NOW);
    if (!gl_lib) return 0;
    if (how == 0) {
      CGLError (*choose)(const CGLPixelFormatAttribute *, CGLPixelFormatObj *, GLint *) =
          (CGLError (*)(const CGLPixelFormatAttribute *, CGLPixelFormatObj *, GLint *))dlsym(gl_lib, "CGLChoosePixelFormat");
      CGLError (*create)(CGLPixelFormatObj, CGLContextObj, CGLContextObj *) =
          (CGLError (*)(CGLPixelFormatObj, CGLContextObj, CGLContextObj *))dlsym(gl_lib, "CGLCreateContext");
      CGLError (*current)(CGLContextObj) = (CGLError (*)(CGLContextObj))dlsym(gl_lib, "CGLSetCurrentContext");
      static const CGLPixelFormatAttribute want[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core, kCGLPFAAccelerated, 0};
      CGLPixelFormatObj fmt;
      CGLContextObj ctx;
      GLint n;
      if (choose(want, &fmt, &n) || !fmt || create(fmt, 0, &ctx) || current(ctx)) return 0;
    }
  }
#else
  if (how == 0 && !open_egl("")) return 0;
#endif
#define LOAD(r, n, p) \
  if (!(x##n = (r(*) p)load("gl" #n))) return tell("gl: no gl%s", #n), 0;
  GL_FUNCS(LOAD)
  if (dir_len < sizeof cache_dir) memcpy(cache_dir, dir, dir_len), cache_dir[dir_len] = 0;
  caps = 0;
  GLint n = 0;
  if (strstr((const char *)xGetString(GL_VERSION), "OpenGL ES")) caps |= CAP_ES;
  if (caps & CAP_ES) {
    if (takes("GL_EXT_shader_framebuffer_fetch", "layout(location=0) inout vec4 o;void main(){o=o*0.5;}")) caps |= CAP_FETCH;
    if (takes("GL_EXT_blend_func_extended", "layout(location=0,index=0) out vec4 o;layout(location=0,index=1) out vec4 p;void main(){o=vec4(0.0);p=vec4(1.0);}")) caps |= CAP_DUAL;
    if (has("GL_EXT_depth_clamp")) caps |= CAP_CLAMP;
    if (has("GL_NV_occlusion_query_samples")) caps |= CAP_COUNT;
    if (getenv("GEKKO_PLAIN")) caps &= ~(uint32_t)(CAP_FETCH | CAP_DUAL | CAP_CLAMP);
  } else {
    xLogicOp = (void (*)(GLenum))load("glLogicOp");
    caps |= CAP_DUAL | CAP_LOGIC | CAP_CLAMP | CAP_COUNT;
    // Runs the programs meant for GPUs that can read the framebuffer: slow, but blends exactly.
    xTextureBarrier = (void (*)(void))load("glTextureBarrierNV");
    if (getenv("GEKKO_FETCH") && has("GL_NV_texture_barrier") && xTextureBarrier) caps |= CAP_FETCH | CAP_BARRIER;
  }
  xGetProgramBinary = (void (*)(GLuint, GLsizei, GLsizei *, GLenum *, void *))load("glGetProgramBinary");
  xProgramBinary = (void (*)(GLuint, GLenum, const void *, GLsizei))load("glProgramBinary");
  xProgramParameteri = (void (*)(GLuint, GLenum, GLint))load("glProgramParameteri");
  xGetIntegerv(0x87FE, &n);  // GL_NUM_PROGRAM_BINARY_FORMATS
  if (n > 0 && xGetProgramBinary && xProgramBinary && xProgramParameteri) caps |= CAP_BINARY;
  scale = times < 1 ? 1 : times > 8 ? 8 : (int)times;
  xGetIntegerv(GL_MAX_TEXTURE_SIZE, &n);
  while (scale > 1 && EFB_W * scale > n) scale--;
  W = EFB_W * scale, H = EFB_H * scale;
  xGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &ubo_align);
  forget();
  for (int k = 0; k < 2; k++) color_tex[k] = texture(GL_RGBA8, W, H, GL_RGBA, GL_UNSIGNED_BYTE);
  depth_tex = texture(GL_DEPTH_COMPONENT32F, W, H, GL_DEPTH_COMPONENT, GL_FLOAT);
  small_tex = texture(GL_RGBA8, EFB_W, SMALL_H, GL_RGBA, GL_UNSIGNED_BYTE);
  for (int k = 0; k < 2; k++) load_tex[k] = texture(GL_RGBA8, EFB_W, EFB_H, GL_RGBA, GL_UNSIGNED_BYTE);
  for (int k = 0; k < 2; k++) efb_fbo[k] = framebuffer(color_tex[k], depth_tex);
  small_fbo = framebuffer(small_tex, 0);
  xGenBuffers(1, &vbo);
  xBindBuffer(GL_ARRAY_BUFFER, vbo);
  xBufferData(GL_ARRAY_BUFFER, VBO_SIZE, 0, GL_STREAM_DRAW);
  xGenBuffers(1, &ubo);
  xBindBuffer(GL_UNIFORM_BUFFER, ubo);
  xBufferData(GL_UNIFORM_BUFFER, UBO_SIZE, 0, GL_STREAM_DRAW);
  xGenVertexArrays(1, &empty_vao);
  xGenSamplers(1, &plain_sampler);
  xSamplerParameteri(plain_sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  xSamplerParameteri(plain_sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  xGenSamplers(1, &smooth_sampler);
  xSamplerParameteri(smooth_sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  xSamplerParameteri(smooth_sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  xSamplerParameteri(smooth_sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  xSamplerParameteri(smooth_sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  // a.x is the scale. Colours are averaged and depths taken from the middle.
  p_color = make_pass("vec4 t=vec4(0);for(int y=0;y<a.x;y++)for(int x=0;x<a.x;x++)t+=texelFetch(s0,p*a.x+ivec2(x,y),0);o=t/float(a.x*a.x);");
  p_depth = make_pass("int z=min(int(texelFetch(s0,p*a.x+a.x/2,0).r*16777216.0),16777215);"
                      "o=vec4(ivec4(z>>16,z>>8,z,0)&255)/255.0;");
  p_load = make_pass("p/=a.x;ivec4 z=ivec4(texelFetch(s1,p,0)*255.0+0.5);"
                     "o=texelFetch(s0,p,0);gl_FragDepth=float(z.r<<16|z.g<<8|z.b)/16777216.0;");
  // The same 24 bits read as the other pixel format: a.x is 1 when going to 6 bits per channel.
  p_format = make_pass("ivec4 v=ivec4(texelFetch(s0,p,0)*255.0+0.5);\n"
                       "if(a.x==1){int k=v.r<<16|v.g<<8|v.b;v=ivec4(k>>18,k>>12,k>>6,k)&63;v=v<<2|v>>4;}\n"
                       "else{v=v>>2;int k=v.r<<18|v.g<<12|v.b<<6|v.a;v=ivec4(k>>16&255,k>>8&255,k&255,255);}o=vec4(v)/255.0;");
  // A copy to a texture, as the texture would be decoded: a is where from and the scale, b the kind of copy,
  // what the pixels are (0 colour, 1 with 6 bits a channel, 3 depth), whether to halve and to take the brightness.
  p_copy = make_pass("ivec4 v=ivec4(0);p=a.xy+p*(b.z+1);\n"
                     "for(int k=0;k<(b.z==1?4:1);k++){ivec2 q=min(p+ivec2(k&1,k>>1),a.zw);\n"
                     "if(b.y==3){int z=min(int(texelFetch(s1,q,0).r*16777216.0),16777215);v+=ivec4(z>>16,z>>8&255,z&255,255);}\n"
                     "else{ivec4 t=ivec4(texelFetch(s0,q,0)*255.0+0.5);v+=b.y==1&&b.z==1?t>>2:t;}}\n"
                     "if(b.z==1)v=b.y==1?v+(v>>6)&255:v>>2;if(b.y!=1)v.a=255;\n"
                     "if(b.w==1)v.r=(4096+66*v.r+129*v.g+25*v.b)>>8&255;int i=v.r,l=v.r;\n"
                     "if(b.x==0)i=l=(v.r>>4)*17;else if(b.x==2){i=(v.r>>4)*17;l=(v.a>>4)*17;}else if(b.x==3)l=v.a;\n"
                     "else if(b.x==7)i=l=v.a;else if(b.x==9)i=l=v.g;else if(b.x==10)i=l=v.b;else if(b.x==11)l=v.g;else if(b.x==12){i=v.g;l=v.b;}\n"
                     "ivec4 w=ivec4(i,i,i,l);if(b.x==6)w=v;\n"
                     "if(b.x==4){v=v>>ivec4(3,2,3,0);w=ivec4(v.r<<3|v.r>>2,v.g<<2|v.g>>4,v.b<<3|v.b>>2,255);}\n"
                     "if(b.x==5){int A=v.a>>5;if(A==7){v=v>>3;w=v<<3|v>>2;w.a=255;}else{w=(v>>4)*17;w.a=A<<5|A<<2|A>>1;}}\n"
                     "o=vec4(w)/255.0;");
  // A copy to the screen: a is where from, the scale and the lowest line, b the weights of the lines above,
  // here and below and the highest line, c the lines per line and the exponent.
  p_screen = make_pass("int y=min(a.y+int(floor(float(p.y)*c.x+0.5)),b.w);int x=a.x+p.x;\n"
                       "vec3 h=floor(texelFetch(s0,ivec2(x,y),0).rgb*255.0+0.5);vec3 u=h*float(b.x+b.y+b.z);\n"
                       "if(a.z==1)u=h*float(b.y)+floor(texelFetch(s0,ivec2(x,max(y-1,a.w)),0).rgb*255.0+0.5)*float(b.x)"
                       "+floor(texelFetch(s0,ivec2(x,min(y+1,int(c.z))),0).rgb*255.0+0.5)*float(b.z);\n"
                       "u=min(floor(u/64.0),255.0);if(c.y!=1.0)u=floor(pow(u/255.0,vec3(c.y))*255.0+0.001);o=vec4(u/255.0,1.0);");
  // Pictures on the window: c is the rectangle's left and top edge and size, upside down when a.x is 1.
  p_show = make_pass("vec2 q=(gl_FragCoord.xy-c.xy)/c.zw;if(a.x==1)q.y=1.0-q.y;o=vec4(texture(s0,q).rgb,1.0);");
  p_yuyv = make_pass("vec2 q=(gl_FragCoord.xy-c.xy)/c.zw;if(a.x==1)q.y=1.0-q.y;ivec2 z=textureSize(s0,0)*ivec2(2,1);\n"
                     "q=q*vec2(z)-0.5;ivec2 f=ivec2(floor(q));q-=vec2(f);vec3 d=vec3(0);\n"
                     "for(int k=0;k<4;k++){ivec2 e=ivec2(k&1,k>>1),t=clamp(f+e,ivec2(0),z-1);vec4 v=texelFetch(s0,ivec2(t.x>>1,t.y),0)*255.0;\n"
                     "float y=1.164*((t.x&1)==0?v.r-16.0:v.b-16.0),u=v.g-128.0,w=v.a-128.0;vec2 m=mix(1.0-q,q,vec2(e));\n"
                     "d+=m.x*m.y*clamp(vec3(y+1.596*w,y-0.391*u-0.813*w,y+2.018*u)/255.0,0.0,1.0);}o=vec4(d,1.0);");
  xGenFramebuffers(1, &copy_fbo);
  xEnable(GL_SCISSOR_TEST);
  if (caps & CAP_CLAMP) xEnable(DEPTH_CLAMP);
  xDisable(0x0BD0);  // GL_DITHER
  xPixelStorei(GL_PACK_ALIGNMENT, 4);
  xPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  while ((n = (GLint)xGetError())) tell("gl: error %x while starting", n);
  tell("gl: %s, %s, capabilities %x, %dx", xGetString(GL_RENDERER), xGetString(GL_VERSION), caps, scale);
  return caps | 1u << 31;
}
uint32_t gl_scale(void) { return (uint32_t)scale; }

// ---- Textures ---------------------------------------------------------------------------------------

// Numbers below 4096 are images from the decoded image cache, those from there on copies of the framebuffer.
struct image { GLuint id; int w, h, levels; };
#define IMAGES 4096
#define COPIES 256
static struct image images[IMAGES + COPIES];

static void size_image(struct image *m, int w, int h, int levels) {
  if (m->id && m->w == w && m->h == h && m->levels == levels) return;
  if (m->id) {
    for (int k = 0; k < 9; k++) if (now_tex[k] == m->id) now_tex[k] = ~0u;
    xDeleteTextures(1, &m->id);
  }
  xGenTextures(1, &m->id);
  m->w = w, m->h = h, m->levels = levels;
  bind(0, m->id, plain_sampler);
  xActiveTexture(GL_TEXTURE0);
  xTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels);
  for (int l = 0; l <= levels; l++) {
    int lw = w >> l > 0 ? w >> l : 1, lh = h >> l > 0 ? h >> l : 1;
    xTexImage2D(GL_TEXTURE_2D, l, GL_RGBA8, lw, lh, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
  }
}

// Takes a decoded image: a table of offsets for each level, then RGBA texels. `w` and `h` are one less than
// the size, and a level is as much smaller as the console makes it, which for odd sizes is not what OpenGL
// expects; such images are given room up to a power of two and only `texelFetch` can read them.
void gl_image(uint32_t n, uint32_t w, uint32_t h, uint32_t levels, uint64_t pixels) {
  const uint32_t *p = (const uint32_t *)pixels;
  uint32_t rw = w + 1, rh = h + 1;
  while (levels && ((w >> levels) == 0 && (h >> levels) == 0) && ((w >> (levels - 1)) == 0 && (h >> (levels - 1)) == 0)) levels--;
  if (levels) for (rw = 1; rw < w + 1;) rw *= 2;
  if (levels) for (rh = 1; rh < h + 1;) rh *= 2;
  struct image *m = &images[n];
  size_image(m, (int)rw, (int)rh, (int)levels);
  bind(0, m->id, plain_sampler);
  xActiveTexture(GL_TEXTURE0);
  for (uint32_t l = 0; l <= levels; l++)
    xTexSubImage2D(GL_TEXTURE_2D, (GLint)l, 0, 0, (GLsizei)(w >> l) + 1, (GLsizei)(h >> l) + 1, GL_RGBA, GL_UNSIGNED_BYTE, p + p[l]);
}

// Samplers by the packed word `gl.blood` makes: wrap s and t, magnify, minify, between levels, least and
// most level of detail.
static struct { uint32_t word; GLuint id; } samplers[1024];
static GLuint sampler(uint32_t w) {
  if (w >> 31) return plain_sampler;
  uint32_t k = (w * 0x9E3779B1u) >> 22;
  while (samplers[k].id && samplers[k].word != w) k = (k + 1) & 1023;
  if (samplers[k].id) return samplers[k].id;
  static const GLint wraps[] = {GL_CLAMP_TO_EDGE, GL_REPEAT, GL_MIRRORED_REPEAT, GL_CLAMP_TO_EDGE};
  static const GLint mins[] = {GL_NEAREST, GL_LINEAR, GL_NEAREST_MIPMAP_NEAREST, GL_LINEAR_MIPMAP_NEAREST, GL_NEAREST_MIPMAP_LINEAR, GL_LINEAR_MIPMAP_LINEAR};
  GLuint s;
  xGenSamplers(1, &s);
  xSamplerParameteri(s, GL_TEXTURE_WRAP_S, wraps[w & 3]);
  xSamplerParameteri(s, GL_TEXTURE_WRAP_T, wraps[w >> 2 & 3]);
  xSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, w >> 4 & 1 ? GL_LINEAR : GL_NEAREST);
  xSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, mins[(w >> 6 & 3) % 3 * 2 + (w >> 5 & 1)]);
  xSamplerParameterf(s, GL_TEXTURE_MIN_LOD, (float)(w >> 8 & 255) / 16);
  xSamplerParameterf(s, GL_TEXTURE_MAX_LOD, (float)(w >> 16 & 255) / 16);
  samplers[k].word = w, samplers[k].id = s;
  return s;
}

// ---- Drawing ----------------------------------------------------------------------------------------

// Words of the record `gl.blood` fills in; see there.
enum { R_PROG, R_LAYOUT, R_BLEND, R_EQ, R_SRC, R_DST, R_SRCA, R_DSTA, R_MASK, R_DEPTH, R_LOGIC, R_RECTS, R_RECT, R_TEX = 68, R_BOX = 84, R_GROUP, R_EQA, R_ALPHA = 88, R_UNI = 96 };

static GLuint layout(uint32_t w) {
  int nc = w & 15, nt = w >> 4 & 15;
  GLuint *v = &vaos[nc][nt][0];
  if (*v) return xBindVertexArray(*v), *v;
  xGenVertexArrays(1, v);
  xBindVertexArray(*v);
  xBindBuffer(GL_ARRAY_BUFFER, vbo);
  GLsizei stride = 4 * (3 + 4 * nc + 3 * nt);
  size_t at = 12;
  xEnableVertexAttribArray(0);
  xVertexAttribPointer(0, 3, GL_FLOAT, 0, stride, 0);
  for (int k = 0; k < nc; k++, at += 16) xEnableVertexAttribArray(1 + (GLuint)k), xVertexAttribPointer(1 + (GLuint)k, 4, GL_FLOAT, 0, stride, (void *)at);
  for (int k = 0; k < nt; k++, at += 12) xEnableVertexAttribArray(3 + (GLuint)k), xVertexAttribPointer(3 + (GLuint)k, 3, GL_FLOAT, 0, stride, (void *)at);
  return *v;
}

// Copies `n` bytes into a ring buffer at a multiple of `unit` and returns where.
static size_t stream(GLenum kind, GLuint buf, size_t *at, size_t room, size_t unit, const void *p, size_t n) {
  size_t to = (*at + unit - 1) / unit * unit;
  xBindBuffer(kind, buf);
  if (to + n > room) xBufferData(kind, (GLsizeiptr)room, 0, GL_STREAM_DRAW), to = 0;
  void *d = xMapBufferRange(kind, (GLintptr)to, (GLsizeiptr)n, GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT | GL_MAP_INVALIDATE_RANGE_BIT);
  if (d) memcpy(d, p, n), xUnmapBuffer(kind);
  *at = to + n;
  return to;
}

static struct { GLuint id; int group; } counts[64];
static uint32_t count_next, count_done;
static uint64_t counted[3];
static void count_take(void) {
  uint32_t k = count_done++ & 63;
  GLuint v = 0;
  xGetQueryObjectuiv(counts[k].id, GL_QUERY_RESULT, &v);
  // Without exact counts, any pixel at all reads as a screenful.
  counted[counts[k].group] += caps & CAP_COUNT ? v / (GLuint)(scale * scale) : v ? EFB_W * EFB_H : 0;
}
uint64_t gl_counted(uint32_t group) {
  while (count_done != count_next) count_take();
  uint64_t v = counted[group];
  counted[group] = 0;
  return v;
}

static void rects(const uint32_t *r, GLint at, int n) {
  for (uint32_t k = 0; k < r[R_RECTS]; k++) {
    const int32_t *q = (const int32_t *)r + R_RECT + k * 6, *first = (const int32_t *)r + R_RECT;
    xUniform4f(at, (float)(first[0] - q[0]), (float)(first[1] - q[1]), 1.0f / (float)scale, 0);
    xScissor(q[2] * scale, q[3] * scale, (q[4] - q[2]) * scale, (q[5] - q[3]) * scale);
    if (caps & CAP_BARRIER) {
      for (int t = 0; t < n; t += 3) xTextureBarrier(), xDrawArrays(GL_TRIANGLES, (GLint)(vbo_at / 4) + t, 3);
    } else xDrawArrays(GL_TRIANGLES, (GLint)(vbo_at / 4), n);
  }
}
void gl_draw(uint64_t rec, uint64_t vertices, uint32_t n, uint32_t uniform_bytes) {
  const uint32_t *r = (const uint32_t *)rec;
  if (!r[R_PROG] || !n) return;
  size_t stride = 4 * (3 + 4 * (r[R_LAYOUT] & 15) + 3 * (r[R_LAYOUT] >> 4 & 15));
  size_t at = stream(GL_ARRAY_BUFFER, vbo, &vbo_at, VBO_SIZE, stride, (const void *)vertices, n * stride), end = vbo_at;
  size_t un = stream(GL_UNIFORM_BUFFER, ubo, &ubo_at, UBO_SIZE, (size_t)ubo_align, r + R_UNI, uniform_bytes);
  xBindBufferRange(GL_UNIFORM_BUFFER, 0, ubo, (GLintptr)un, (GLsizeiptr)uniform_bytes);
  layout(r[R_LAYOUT]);
  for (int k = 0; k < 8; k++) if (r[R_TEX + k * 2]) bind(k, images[r[R_TEX + k * 2] - 1].id, sampler(r[R_TEX + k * 2 + 1]));
  if (caps & CAP_BARRIER) bind(8, color_tex[cur], plain_sampler);
  xViewport(0, 0, W, H);
  if (r[R_DEPTH] & 1) xEnable(GL_DEPTH_TEST), xDepthFunc(GL_NEVER + (r[R_DEPTH] >> 4 & 7)); else xDisable(GL_DEPTH_TEST);
  vbo_at = at / stride * 4;  // `rects` wants the number of the first vertex
  if (r[R_BOX] && mask_fbo) {
    // Marks where anything will be drawn, for the bounding box. Comes first, while depths are as they were.
    xBindFramebuffer(GL_FRAMEBUFFER, mask_fbo);
    xDisable(GL_BLEND);
    if (caps & CAP_LOGIC) xDisable(GL_COLOR_LOGIC_OP);
    xColorMask(1, 1, 1, 1);
    xDepthMask(0);
    use(programs[r[R_BOX] - 1].id);
    rects(r, programs[r[R_BOX] - 1].at, (int)n);
  }
  xBindFramebuffer(GL_FRAMEBUFFER, efb_fbo[cur]);
  xDepthMask((GLboolean)(r[R_DEPTH] >> 8 & 1));
  GLboolean rgb = r[R_MASK] & 1, a = r[R_MASK] >> 1 & 1;
  if (r[R_ALPHA]) {
    // A pixel gets the constant alpha if any triangle passes, which is known before depths change.
    xColorMask(0, 0, 0, 1);
    xDisable(GL_BLEND);
    if (caps & CAP_LOGIC) xDisable(GL_COLOR_LOGIC_OP);
    xDepthMask(0);
    use(programs[r[R_PROG] - 1].id);
    rects(r, programs[r[R_PROG] - 1].at, (int)n);
    xDepthMask((GLboolean)(r[R_DEPTH] >> 8 & 1));
    a = 0;
  }
  xColorMask(rgb, rgb, rgb, a);
  if (r[R_BLEND]) xEnable(GL_BLEND), xBlendEquationSeparate(r[R_EQ], r[R_EQA]), xBlendFuncSeparate(r[R_SRC], r[R_DST], r[R_SRCA], r[R_DSTA]); else xDisable(GL_BLEND);
  if (caps & CAP_LOGIC) { if (r[R_LOGIC]) xEnable(GL_COLOR_LOGIC_OP), xLogicOp(0x1500 + r[R_LOGIC] - 1); else xDisable(GL_COLOR_LOGIC_OP); }
  GLenum target = caps & CAP_COUNT ? GL_SAMPLES_PASSED : GL_ANY_SAMPLES_PASSED;
  if (r[R_GROUP]) {
    if (count_next - count_done == 64) count_take();
    uint32_t k = count_next++ & 63;
    if (!counts[k].id) xGenQueries(1, &counts[k].id);
    counts[k].group = (int)r[R_GROUP];
    xBeginQuery(target, counts[k].id);
  }
  use(programs[r[R_PROG] - 1].id);
  rects(r, programs[r[R_PROG] - 1].at, (int)n);
  if (r[R_GROUP]) xEndQuery(target);
  vbo_at = end;
}

// ---- Framebuffer ------------------------------------------------------------------------------------

// Writes the framebuffer's rectangle as 24-bit words of the console's pixel format to 640-wide arrays;
// either can be 0. `six` means 6 bits for each of four channels.
static uint32_t pixels[EFB_W * SMALL_H];
void gl_fetch(uint64_t color, uint64_t depth, uint32_t six, int32_t x, int32_t y, int32_t w, int32_t h) {
  quiet();
  for (int k = 0; k < 2; k++) {
    uint32_t *out = (uint32_t *)(k ? depth : color);
    if (!out) continue;
    struct pass *p = k ? &p_depth : &p_color;
    bind(0, k ? depth_tex : color_tex[cur], plain_sampler);
    use(p->id);
    xUniform4i(p->a, scale, 0, 0, 0);
    cover(small_fbo, x, y, w, h, EFB_W, EFB_H);
    xReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (int j = 0; j < h; j++) {
      uint32_t *d = out + (y + j) * EFB_W + x;
      const uint32_t *s = pixels + j * w;
      if (six && !k) for (int i = 0; i < w; i++) d[i] = (s[i] >> 2 & 63) << 18 | (s[i] >> 10 & 63) << 12 | (s[i] >> 18 & 63) << 6 | s[i] >> 26;
      else for (int i = 0; i < w; i++) d[i] = (s[i] & 255) << 16 | (s[i] & 0xFF00) | (s[i] >> 16 & 255);
    }
  }
}

// The other way round, for the whole framebuffer.
void gl_store(uint64_t color, uint64_t depth, uint32_t six) {
  const uint32_t *c = (const uint32_t *)color, *z = (const uint32_t *)depth;
  for (int k = 0; k < 2; k++) {
    for (int i = 0; i < EFB_W * EFB_H; i++) {
      uint32_t v = k ? z[i] : c[i];
      if (six && !k) {
        uint32_t r = v >> 18 & 63, g = v >> 12 & 63, b = v >> 6 & 63, a = v & 63;
        pixels[i] = (r << 2 | r >> 4) | (g << 2 | g >> 4) << 8 | (b << 2 | b >> 4) << 16 | (a << 2 | a >> 4) << 24;
      } else pixels[i] = (v >> 16 & 255) | (v & 0xFF00) | (v & 255) << 16 | 0xFF000000u;
    }
    bind(k, load_tex[k], plain_sampler);
    xActiveTexture(GL_TEXTURE0 + (GLenum)k);
    xTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, EFB_W, EFB_H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  }
  quiet();
  xEnable(GL_DEPTH_TEST);
  xDepthFunc(GL_ALWAYS);
  xDepthMask(1);
  use(p_load.id);
  xUniform4i(p_load.a, scale, 0, 0, 0);
  cover(efb_fbo[cur], 0, 0, W, H, W, H);
}

// Reads the framebuffer's bits as the other pixel format.
void gl_reformat(uint32_t six) {
  quiet();
  bind(0, color_tex[cur], plain_sampler);
  use(p_format.id);
  xUniform4i(p_format.a, (GLint)six, 0, 0, 0);
  cur ^= 1;
  cover(efb_fbo[cur], 0, 0, W, H, W, H);
}

// Fills a rectangle: colour as RRGGBBAA. Bits of `what`: 1 colour, 2 alpha, 4 depth.
void gl_clear(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t z, uint32_t what) {
  xBindFramebuffer(GL_FRAMEBUFFER, efb_fbo[cur]);
  xScissor(x * scale, y * scale, w * scale, h * scale);
  if (what & 3) {
    GLboolean rgb = what & 1, a = what >> 1 & 1;
    xColorMask(rgb, rgb, rgb, a);
    const float v[4] = {(float)(color >> 24) / 255, (float)(color >> 16 & 255) / 255, (float)(color >> 8 & 255) / 255, (float)(color & 255) / 255};
    xClearBufferfv(GL_COLOR, 0, v);
  }
  if (what & 4) {
    const float d = (float)z / 16777216.0f;
    xDepthMask(1);
    xClearBufferfv(GL_DEPTH, 0, &d);
  }
}

// ---- Copies that stay here ----------------------------------------------------------------------------

static void draw_copy(uint32_t n, int w, int h) {
  size_image(&images[n], w * scale, h * scale, 0);
  xBindFramebuffer(GL_FRAMEBUFFER, copy_fbo);
  xFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images[n].id, 0);
  quiet();
  bind(0, color_tex[cur], plain_sampler);
  bind(1, depth_tex, plain_sampler);
}
// Copies from (x, y) to image `n`, `w` by `h` of the console's pixels afterwards. `how`: kind, contents of the
// framebuffer << 4, halve << 8, brightness << 9.
void gl_copy_texture(uint32_t n, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t how) {
  draw_copy(n, w, h);
  use(p_copy.id);
  xUniform4i(p_copy.a, x * scale, y * scale, W - 1, H - 1);
  xUniform4i(p_copy.b, how & 15, how >> 4 & 15, how >> 8 & 1, how >> 9 & 1);
  cover(copy_fbo, 0, 0, w * scale, h * scale, w * scale, h * scale);
}
// Copies `h` lines as `lines`. `weights` has 8 bits each for the line above, this one and the one below, which
// stay between lines `first` and `last`; `ratio` is lines per line and `power` the exponent, both as floats' bits.
void gl_copy_screen(uint32_t n, int32_t x, int32_t y, int32_t w, int32_t h, int32_t lines, uint32_t weights, int32_t first, int32_t last, float ratio, float power) {
  draw_copy(n, w, lines);
  use(p_screen.id);
  xUniform4i(p_screen.a, x * scale, y * scale, scale, first);
  xUniform4i(p_screen.b, weights & 255, weights >> 8 & 255, weights >> 16 & 255, (y + h) * scale - 1);
  xUniform4f(p_screen.c, ratio, power, (float)last, 0);
  cover(copy_fbo, 0, 0, w * scale, lines * scale, w * scale, lines * scale);
}
// Writes image `n` at the console's size to `to`, one u32 for each pixel with red lowest.
void gl_grab(uint32_t n, uint64_t to) {
  int w = images[n].w / scale, h = images[n].h / scale;
  quiet();
  bind(0, images[n].id, plain_sampler);
  use(p_color.id);
  xUniform4i(p_color.a, scale, 0, 0, 0);
  cover(small_fbo, 0, 0, w, h, EFB_W, SMALL_H);
  xReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, (void *)to);
}

// ---- The window ---------------------------------------------------------------------------------------

static int win_x, win_y, win_w, win_h;
static GLuint win_fbo;  // stands in for the window of a hidden context
// Starts a picture for the window, 4:3 in the middle of `w` by `h`; 0 asks the window for its size.
int32_t gl_show_start(int32_t w, int32_t h) {
#if !defined(__APPLE__)
  if (hidden && !ewin && w == 0) return 0;
  if (w == 0) eQuerySurface(edpy, esurf, 0x3057, &w), eQuerySurface(edpy, esurf, 0x3056, &h);
#endif
  if (w <= 0 || h <= 0) return 0;
  if (hidden && !ewin && !win_fbo) win_fbo = framebuffer(texture(GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE), 0), forget();
  win_w = w * 3 > h * 4 ? h * 4 / 3 : w, win_h = w * 3 > h * 4 ? h : w * 3 / 4;
  win_x = (w - win_w) / 2, win_y = (h - win_h) / 2;
  quiet();
  xBindFramebuffer(GL_FRAMEBUFFER, win_fbo);
  xViewport(0, 0, w, h);
  xScissor(0, 0, w, h);
  static const float black[4] = {0, 0, 0, 1};
  xClearBufferfv(GL_COLOR, 0, black);
  return 1;
}
static void show(struct pass *p, int top, int bottom, int of) {
  int y0 = win_h * top / of, y1 = win_h * bottom / of;
  use(p->id);
  xUniform4i(p->a, 1, 0, 0, 0);
  xUniform4f(p->c, (float)win_x, (float)(win_y + win_h - y1), (float)win_w, (float)(y1 - y0));
  xScissor(win_x, win_y + win_h - y1, win_w, y1 - y0);
  xDrawArrays(GL_TRIANGLES, 0, 3);
}
// Shows image `n` in lines `top` to `bottom` of a picture of `of` lines.
void gl_show(uint32_t n, int32_t top, int32_t bottom, int32_t of) {
  bind(0, images[n].id, smooth_sampler);
  show(&p_show, top, bottom, of);
}
// Shows a picture from memory: YUYV as the console keeps it, or RGBA if `rgba`.
void gl_show_memory(uint64_t at, uint32_t w, uint32_t h, uint32_t stride, uint32_t rgba) {
  static uint32_t have_w, have_h;
  if (!rgba) w /= 2;
  if (!ram_tex) xGenTextures(1, &ram_tex);
  bind(0, ram_tex, rgba ? smooth_sampler : plain_sampler);
  xActiveTexture(GL_TEXTURE0);
  xPixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)stride / 4);
  if (have_w != w || have_h != h) {
    xTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    xTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, (const void *)at);
  } else xTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)w, (GLsizei)h, GL_RGBA, GL_UNSIGNED_BYTE, (const void *)at);
  have_w = w, have_h = h;
  xPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  show(rgba ? &p_show : &p_yuyv, 0, 1, 1);
}
// Puts the picture on an Android window. Elsewhere the front end does it.
void gl_show_end(void) {
  static uint32_t shown, told;
  if (ewin) eSwapBuffers(edpy, esurf);
  GLenum e = shown++ % 64 ? 0 : xGetError();
  if (e && told++ < 8) tell("gl: error %x", e);
}
// Reads what the window will show, RGBA with the bottom row first.
void gl_show_read(uint64_t to, int32_t w, int32_t h) { xReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, (void *)to); }

// ---- Bounding box -----------------------------------------------------------------------------------

void gl_box_start(void) {
  if (!mask_fbo) mask_tex = texture(GL_RGBA8, W, H, GL_RGBA, GL_UNSIGNED_BYTE), now_tex[0] = ~0u, mask_fbo = framebuffer(mask_tex, depth_tex);
  xBindFramebuffer(GL_FRAMEBUFFER, mask_fbo);
  xScissor(0, 0, W, H);
  xColorMask(1, 1, 1, 1);
  static const float none[4];
  xClearBufferfv(GL_COLOR, 0, none);
}
// Leftmost, rightmost, highest and lowest marked pixel; left is past right if there is none.
void gl_box(uint64_t out) {
  int32_t *b = (int32_t *)out;
  b[0] = b[2] = 0xFFFF, b[1] = b[3] = 0;
  if (!mask_fbo) return;
  quiet();
  bind(0, mask_tex, plain_sampler);
  use(p_color.id);
  xUniform4i(p_color.a, scale, 0, 0, 0);
  cover(small_fbo, 0, 0, EFB_W, EFB_H, EFB_W, EFB_H);
  xReadPixels(0, 0, EFB_W, EFB_H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  for (int y = 0; y < EFB_H; y++)
    for (int x = 0; x < EFB_W; x++)
      if (pixels[y * EFB_W + x]) {
        if (x < b[0]) b[0] = x;
        if (x > b[1]) b[1] = x;
        if (y < b[2]) b[2] = y;
        if (y > b[3]) b[3] = y;
      }
}

// ---- Comparing with the software renderer -----------------------------------------------------------

static void picture(const char *name, const uint32_t *p, int x, int y, int w, int h, int stride, int six, int depth) {
  FILE *f = fopen(name, "wb");
  if (!f) return;
  fprintf(f, "P6 %d %d 255\n", w, h);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      uint32_t v = p[(y + j) * stride + x + i];
      (void)depth;
      if (six) v = (v >> 18 & 63) << 18 | (v >> 12 & 63) << 10 | (v >> 6 & 63) << 2;
      const uint8_t b[3] = {(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
      fwrite(b, 1, 3, f);
    }
  fclose(f);
}
// Prints how a rectangle of the GPU's framebuffer differs from the arrays at `color` and `depth`: how many
// pixels are more than 0, 2, 8 and 32 off in some channel (of 255), or 0, 4, 256 and 65536 in depth. `about`
// is the end of the last program's key, to tell what kind of drawing went wrong.
void gl_compare(uint64_t color, uint64_t depth, uint32_t six, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t note, uint64_t about) {
  static uint32_t mine[2][EFB_W * EFB_H], n;
  gl_fetch((uint64_t)mine[0], (uint64_t)mine[1], six, x, y, w, h);
  const uint32_t *c = (const uint32_t *)color, *z = (const uint32_t *)depth;
  uint32_t off[4] = {0}, deep[4] = {0}, worst = 0, deepest = 0;
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) {
      uint32_t a = c[j * EFB_W + i], b = mine[0][j * EFB_W + i], most = 0;
      for (int k = 0; k < (six ? 4 : 3); k++) {
        int s = six ? k * 6 : k * 8, m = six ? 63 : 255;
        int d = abs((int)(a >> s & (uint32_t)m) - (int)(b >> s & (uint32_t)m)) * (six ? 4 : 1);
        if ((uint32_t)d > most) most = (uint32_t)d;
      }
      off[0] += most > 0, off[1] += most > (six ? 4u : 2u), off[2] += most > 8, off[3] += most > 32;
      if (most > worst) worst = most;
      uint32_t e = (uint32_t)abs((int)z[j * EFB_W + i] - (int)mine[1][j * EFB_W + i]);
      deep[0] += e > 0, deep[1] += e > 4, deep[2] += e > 256, deep[3] += e > 65536;
      if (e > deepest) deepest = e;
    }
  printf("GLCMP %u %d %d color %u %u %u %u %u depth %u %u %u %u %u note %u", n, w, h, off[0], off[1], off[2], off[3], worst, deep[0], deep[1], deep[2], deep[3], deepest, note);
  for (const uint32_t *k = (const uint32_t *)about; k < (const uint32_t *)about + 20; k++) printf(" %x", *k);
  printf("\n");
  const char *dir = getenv("GEKKO_PICTURES"), *only = getenv("GEKKO_ONLY");
  char want[16];
  snprintf(want, sizeof want, ",%u,", (n - 1) / 5);
  if (dir && (only ? strstr(only, want) != 0 : off[2] * 200 > (uint32_t)(w * h))) {
    char name[1100];
    for (int k = 0; k < 4; k++) {
      snprintf(name, sizeof name, "%s/%05u-%s-%s.ppm", dir, n, k & 2 ? "depth" : "color", k & 1 ? "gl" : "software");
      picture(name, k == 0 ? c : k == 1 ? mine[0] : k == 2 ? z : mine[1], x, y, w, h, EFB_W, six && k < 2, k & 2);
    }
  }
  n++;
}
