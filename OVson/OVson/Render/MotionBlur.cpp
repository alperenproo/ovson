#include "MotionBlur.h"

#include "../Config/Config.h"
#include "../Java.h"
#include "../Logic/StatsTracker.h"
#include "../Utils/GlGuard.h"
#include "../Utils/SafeGuard.h"
#include "Shader.h"

#include <Windows.h>
#include <gl/GL.h>

#include <algorithm>
#include <atomic>
#include <cmath>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_MAX
#define GL_MAX 0x8008
#endif
#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD 0x8006
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_ACTIVE_TEXTURE
#define GL_ACTIVE_TEXTURE 0x84E0
#endif
#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif
#define MB_FRAMEBUFFER 0x8D40
#define MB_FRAMEBUFFER_BINDING 0x8CA6
#define MB_COLOR_ATTACHMENT0 0x8CE0
#define MB_FRAMEBUFFER_COMPLETE 0x8CD5

namespace MotionBlur {
namespace {


const char *kVert = R"glsl(
#version 120
varying vec2 v_uv;
void main() {
    v_uv = gl_MultiTexCoord0.xy;
    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
}
)glsl";

const char *kCameraFrag = R"glsl(
#version 120
varying vec2 v_uv;
uniform sampler2D u_frame;
uniform vec2 u_motion;
uniform int u_samples;

float grain(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

void main() {
    float n = float(u_samples);
    float offset = grain(gl_FragCoord.xy) - 0.5;
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < 32; ++i) {
        if (i >= u_samples) break;
        float t = (float(i) + 0.5 + offset) / n - 0.5;
        float w = 1.0 - abs(t) * 1.2;
        vec2 uv = clamp(v_uv + u_motion * t, vec2(0.0), vec2(1.0));
        sum += texture2D(u_frame, uv).rgb * w;
        total += w;
    }
    gl_FragColor = vec4(sum / total, 1.0);
}
)glsl";

const char *kSoftFrag = R"glsl(
#version 120
varying vec2 v_uv;
uniform sampler2D u_cur;
uniform sampler2D u_trail;
uniform float u_keep;
void main() {
    vec3 cur = pow(texture2D(u_cur, v_uv).rgb, vec3(2.2));
    vec3 old = pow(texture2D(u_trail, v_uv).rgb, vec3(2.2));
    gl_FragColor = vec4(pow(mix(cur, old, u_keep), vec3(1.0 / 2.2)), 1.0);
}
)glsl";

const char *kHandCompositeFrag = R"glsl(
#version 120
varying vec2 v_uv;
uniform sampler2D u_cur;
uniform sampler2D u_trail;
uniform float u_keep;
void main() {
    vec3 cur = texture2D(u_cur, v_uv).rgb;
    vec4 trail = texture2D(u_trail, v_uv);
    gl_FragColor = vec4(mix(cur, trail.rgb, trail.a * u_keep), 1.0);
}
)glsl";

const char *kHandTrailFrag = R"glsl(
#version 120
varying vec2 v_uv;
uniform sampler2D u_cur;
uniform sampler2D u_pre;
uniform sampler2D u_trail;
uniform float u_keep;
void main() {
    vec3 cur = texture2D(u_cur, v_uv).rgb;
    vec3 d = abs(cur - texture2D(u_pre, v_uv).rgb);
    float hand = step(0.006, max(d.r, max(d.g, d.b)));
    vec4 trail = texture2D(u_trail, v_uv);
    gl_FragColor = mix(vec4(trail.rgb, trail.a * u_keep), vec4(cur, 1.0), hand);
}
)glsl";


typedef void(APIENTRY *BlendEquationFn)(GLenum);
typedef void(APIENTRY *ActiveTextureFn)(GLenum);
typedef void(APIENTRY *UseProgramFn)(GLuint);
typedef void(APIENTRY *GenFramebuffersFn)(GLsizei, GLuint *);
typedef void(APIENTRY *BindFramebufferFn)(GLenum, GLuint);
typedef void(APIENTRY *FramebufferTexture2DFn)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef GLenum(APIENTRY *CheckFramebufferStatusFn)(GLenum);

struct Gl {
  bool loaded = false;
  BlendEquationFn blendEquation = nullptr;
  ActiveTextureFn activeTexture = nullptr;
  UseProgramFn useProgram = nullptr;
  GenFramebuffersFn genFramebuffers = nullptr;
  BindFramebufferFn bindFramebuffer = nullptr;
  FramebufferTexture2DFn framebufferTexture2D = nullptr;
  CheckFramebufferStatusFn checkFramebufferStatus = nullptr;

  template <class F> static F get(const char *a, const char *b) {
    F f = (F)wglGetProcAddress(a);
    return f ? f : (F)wglGetProcAddress(b);
  }
  void load() {
    if (loaded) return;
    loaded = true;
    blendEquation = get<BlendEquationFn>("glBlendEquation", "glBlendEquationEXT");
    activeTexture = get<ActiveTextureFn>("glActiveTexture", "glActiveTextureARB");
    useProgram = get<UseProgramFn>("glUseProgram", "glUseProgramObjectARB");
    genFramebuffers = get<GenFramebuffersFn>("glGenFramebuffers", "glGenFramebuffersEXT");
    bindFramebuffer = get<BindFramebufferFn>("glBindFramebuffer", "glBindFramebufferEXT");
    framebufferTexture2D = get<FramebufferTexture2DFn>("glFramebufferTexture2D", "glFramebufferTexture2DEXT");
    checkFramebufferStatus = get<CheckFramebufferStatusFn>("glCheckFramebufferStatus", "glCheckFramebufferStatusEXT");
  }
  bool hasFramebuffers() const {
    return genFramebuffers && bindFramebuffer && framebufferTexture2D && checkFramebufferStatus;
  }
} g_gl;


std::atomic<bool> g_shutdown{false};

Shader g_camera, g_soft, g_handComposite, g_handTrailShader;
bool g_shadersTried = false;

GLuint g_frameTex = 0;
GLuint g_trailTex = 0;
GLuint g_preHandTex = 0;
GLuint g_handTrail[2] = {0, 0};
GLuint g_fbo = 0;
int g_handCur = 0;
int g_texW = 0, g_texH = 0;
bool g_trailValid = false;
bool g_preHandValid = false;
bool g_handTrailValid = false;

float g_lastYaw = 0.f, g_lastPitch = 0.f;
bool g_haveLastRot = false;
LARGE_INTEGER g_lastTime{};
float g_dt = 1.f / 60.f;

unsigned long long g_frameId = 0;
unsigned long long g_hookedFrame = ~0ULL;

void makeTexture(GLuint &tex, int w, int h, GLint format) {
  if (!tex) glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format == GL_RGBA ? GL_RGBA : GL_RGB, GL_UNSIGNED_BYTE,
               nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void fullscreenQuad(int w, int h) {
  glBegin(GL_QUADS);
  glTexCoord2f(0, 0); glVertex2f(0, 0);
  glTexCoord2f(1, 0); glVertex2f((float)w, 0);
  glTexCoord2f(1, 1); glVertex2f((float)w, (float)h);
  glTexCoord2f(0, 1); glVertex2f(0, (float)h);
  glEnd();
}

struct View {
  bool ok = false;
  bool screenOpen = false;
  float yaw = 0.f, pitch = 0.f, fov = 70.f;
};

View readView() {
  View v;
  SafeGuard::run("MotionBlur::readView", [&]() {
    JNIEnv *env = lc ? lc->getEnv() : nullptr;
    if (!env) return;
    jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
    if (!mcCls) return;
    jobject mc = lc->GetStaticObjectField(mcCls, "theMinecraft", "Lnet/minecraft/client/Minecraft;",
                                          "field_71432_P", "S", "Lave;");
    if (!mc) return;
    jobject screen = lc->GetObjectField(mc, "currentScreen", "Lnet/minecraft/client/gui/GuiScreen;",
                                        "field_71462_r", "m", "Laxu;");
    if (screen) {
      v.screenOpen = true;
      env->DeleteLocalRef(screen);
    }
    jobject settings = lc->GetObjectField(mc, "gameSettings", "Lnet/minecraft/client/settings/GameSettings;",
                                          "field_71474_y", "t", "Lavh;");
    if (settings) {
      jclass gsCls = env->GetObjectClass(settings);
      jfieldID fFov = lc->GetFieldID(gsCls, "fovSetting", "F", "field_74334_X", "aI");
      if (env->ExceptionCheck()) env->ExceptionClear();
      if (fFov) {
        const float f = env->GetFloatField(settings, fFov);
        if (f >= 30.f && f <= 120.f) v.fov = f;
      }
      env->DeleteLocalRef(gsCls);
      env->DeleteLocalRef(settings);
    }
    jobject player = lc->GetObjectField(mc, "thePlayer", "Lnet/minecraft/client/entity/EntityPlayerSP;",
                                        "field_71439_g", "h", "Lbew;");
    if (player) {
      jclass entityCls = lc->GetClass("net.minecraft.entity.Entity");
      jfieldID fYaw = entityCls ? lc->GetFieldID(entityCls, "rotationYaw", "F", "field_70177_z", "y") : nullptr;
      jfieldID fPitch = entityCls ? lc->GetFieldID(entityCls, "rotationPitch", "F", "field_70125_A", "z") : nullptr;
      if (env->ExceptionCheck()) env->ExceptionClear();
      if (fYaw && fPitch) {
        v.yaw = env->GetFloatField(player, fYaw);
        v.pitch = env->GetFloatField(player, fPitch);
        v.ok = true;
      }
      env->DeleteLocalRef(player);
    }
    env->DeleteLocalRef(mc);
  });
  return v;
}

void cameraMotion(const View &v, float dt, float amount, int w, int h, float &mx, float &my) {
  float dYaw = v.yaw - g_lastYaw;
  float dPitch = v.pitch - g_lastPitch;
  while (dYaw > 180.f) dYaw -= 360.f;
  while (dYaw < -180.f) dYaw += 360.f;
  const float exposure = amount * (1.0f / 30.0f);
  const float yawAngle = dYaw / dt * exposure;
  const float pitchAngle = dPitch / dt * exposure;
  const float vFov = v.fov;
  const float aspect = h > 0 ? (float)w / (float)h : 1.f;
  const float hFov = 2.f * std::atan(std::tan(vFov * 0.5f * 3.14159265f / 180.f) * aspect) * 180.f / 3.14159265f;
  mx = -yawAngle / hFov;
  my = pitchAngle / vFov;
  const float len = std::sqrt(mx * mx + my * my);
  const float maxLen = 0.25f;
  if (len > maxLen) {
    mx *= maxLen / len;
    my *= maxLen / len;
  }
}

struct ScreenSpace {
  GLint program = 0;
  ScreenSpace(int w, int h) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT |
                 GL_TRANSFORM_BIT | GL_CURRENT_BIT);
    if (g_gl.activeTexture) g_gl.activeTexture(GL_TEXTURE0);
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, w, 0, h, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
  }
  ~ScreenSpace() {
    if (g_gl.useProgram) g_gl.useProgram((GLuint)program);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glPopAttrib();
  }
};

void bindUnit(int unit, GLuint tex) {
  if (g_gl.activeTexture) g_gl.activeTexture(GL_TEXTURE0 + unit);
  glBindTexture(GL_TEXTURE_2D, tex);
}

void cameraPass(int w, int h, float mx, float my, int samples) {
  glBindTexture(GL_TEXTURE_2D, g_frameTex);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
  g_camera.use();
  g_camera.setUniform1i("u_frame", 0);
  g_camera.setUniform2f("u_motion", mx, my);
  g_camera.setUniform1i("u_samples", samples);
  glColor4f(1, 1, 1, 1);
  fullscreenQuad(w, h);
  g_camera.unuse();
}

void trailPass(int w, int h, float keep, int blend) {
  const bool bright = blend == 1;
  glBindTexture(GL_TEXTURE_2D, g_trailTex);
  if (!g_trailValid) {
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    g_trailValid = true;
    return;
  }
  if (blend == 2 && g_soft.getProgramId() != 0 && g_gl.activeTexture) {
    bindUnit(0, g_frameTex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    bindUnit(1, g_trailTex);
    bindUnit(0, g_frameTex);
    g_soft.use();
    g_soft.setUniform1i("u_cur", 0);
    g_soft.setUniform1i("u_trail", 1);
    g_soft.setUniform1f("u_keep", keep);
    glColor4f(1, 1, 1, 1);
    fullscreenQuad(w, h);
    g_soft.unuse();
    glBindTexture(GL_TEXTURE_2D, g_trailTex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    return;
  }
  glEnable(GL_BLEND);
  if (bright && g_gl.blendEquation) {
    g_gl.blendEquation(GL_MAX);
    glBlendFunc(GL_ONE, GL_ONE);
    glColor4f(keep, keep, keep, 1.f);
    fullscreenQuad(w, h);
    g_gl.blendEquation(GL_FUNC_ADD);
  } else {
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.f, 1.f, 1.f, keep);
    fullscreenQuad(w, h);
  }
  glDisable(GL_BLEND);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
}

float keepFor(float amount, float dt) {
  const float keepAt60 = 0.35f + 0.57f * amount;
  return std::pow(keepAt60, dt * 60.f);
}

bool handBlurWanted() {
  return !Config::isMotionBlurKeepHandSharp() && Config::getMotionBlurHandAmount() > 0.01f;
}

bool prepare(View &view, int &w, int &h) {
  if (g_shutdown.load() || !Config::isMotionBlurEnabled()) {
    reset();
    return false;
  }
  const float amount = Config::getMotionBlurAmount();
  if ((amount < 0.01f && !handBlurWanted()) || OVson::isChatOpen()) {
    reset();
    return false;
  }
  LARGE_INTEGER now, freq;
  QueryPerformanceCounter(&now);
  QueryPerformanceFrequency(&freq);
  float dt = g_lastTime.QuadPart ? (float)(now.QuadPart - g_lastTime.QuadPart) / (float)freq.QuadPart : 1.f / 60.f;
  g_lastTime = now;
  g_dt = std::clamp(dt, 1.f / 1000.f, 0.1f);

  view = readView();
  if (!view.ok || view.screenOpen) {
    reset();
    return false;
  }
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  w = vp[2];
  h = vp[3];
  if (w <= 0 || h <= 0) return false;

  g_gl.load();
  if (!g_shadersTried) {
    g_shadersTried = true;
    g_camera.compile(kVert, kCameraFrag);
    g_soft.compile(kVert, kSoftFrag);
    g_handComposite.compile(kVert, kHandCompositeFrag);
    g_handTrailShader.compile(kVert, kHandTrailFrag);
  }
  if (!g_frameTex || g_texW != w || g_texH != h) {
    GlGuard::GlTextureGuard guard;
    makeTexture(g_frameTex, w, h, GL_RGB);
    makeTexture(g_trailTex, w, h, GL_RGB);
    makeTexture(g_preHandTex, w, h, GL_RGB);
    makeTexture(g_handTrail[0], w, h, GL_RGBA);
    makeTexture(g_handTrail[1], w, h, GL_RGBA);
    g_texW = w;
    g_texH = h;
    g_trailValid = g_preHandValid = g_handTrailValid = false;
  }
  return true;
}

void blurFrame(const View &view, int w, int h) {
  const float amount = std::clamp(Config::getMotionBlurAmount(), 0.f, 1.f);
  const int mode = Config::getMotionBlurMode();

  float mx = 0.f, my = 0.f;
  if (g_haveLastRot) cameraMotion(view, g_dt, amount, w, h, mx, my);
  g_lastYaw = view.yaw;
  g_lastPitch = view.pitch;
  g_haveLastRot = true;
  if (amount < 0.01f) return;

  if (mode != 1 && g_camera.getProgramId() != 0 && std::sqrt(mx * mx + my * my) > 0.0008f) {
    static const int kSamples[] = {8, 16, 32};
    cameraPass(w, h, mx, my, kSamples[std::clamp(Config::getMotionBlurQuality(), 0, 2)]);
  }
  if (mode != 0) trailPass(w, h, keepFor(amount, g_dt), std::clamp(Config::getMotionBlurTrailBlend(), 0, 2));
  else g_trailValid = false;
}

void handPass(int w, int h) {
  if (!g_gl.hasFramebuffers() || !g_gl.activeTexture || g_handComposite.getProgramId() == 0 ||
      g_handTrailShader.getProgramId() == 0)
    return;
  if (!g_fbo) g_gl.genFramebuffers(1, &g_fbo);

  const float keep = keepFor(std::clamp(Config::getMotionBlurHandAmount(), 0.f, 1.f), g_dt);
  const int prev = g_handCur, next = 1 - g_handCur;

  bindUnit(0, g_frameTex);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);

  GLint gameFbo = 0;
  glGetIntegerv(MB_FRAMEBUFFER_BINDING, &gameFbo);

  if (!g_handTrailValid) {
    g_gl.bindFramebuffer(MB_FRAMEBUFFER, g_fbo);
    g_gl.framebufferTexture2D(MB_FRAMEBUFFER, MB_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_handTrail[prev], 0);
    if (g_gl.checkFramebufferStatus(MB_FRAMEBUFFER) == MB_FRAMEBUFFER_COMPLETE) {
      glClearColor(0.f, 0.f, 0.f, 0.f);
      glClear(GL_COLOR_BUFFER_BIT);
    }
    g_gl.bindFramebuffer(MB_FRAMEBUFFER, (GLuint)gameFbo);
    g_handTrailValid = true;
  }

  bindUnit(1, g_handTrail[prev]);
  bindUnit(0, g_frameTex);
  g_handComposite.use();
  g_handComposite.setUniform1i("u_cur", 0);
  g_handComposite.setUniform1i("u_trail", 1);
  g_handComposite.setUniform1f("u_keep", keep);
  glColor4f(1, 1, 1, 1);
  fullscreenQuad(w, h);

  g_gl.bindFramebuffer(MB_FRAMEBUFFER, g_fbo);
  g_gl.framebufferTexture2D(MB_FRAMEBUFFER, MB_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_handTrail[next], 0);
  if (g_gl.checkFramebufferStatus(MB_FRAMEBUFFER) == MB_FRAMEBUFFER_COMPLETE) {
    bindUnit(2, g_handTrail[prev]);
    bindUnit(1, g_preHandTex);
    bindUnit(0, g_frameTex);
    g_handTrailShader.use();
    g_handTrailShader.setUniform1i("u_cur", 0);
    g_handTrailShader.setUniform1i("u_pre", 1);
    g_handTrailShader.setUniform1i("u_trail", 2);
    g_handTrailShader.setUniform1f("u_keep", keep);
    fullscreenQuad(w, h);
    g_handCur = next;
  }
  g_gl.bindFramebuffer(MB_FRAMEBUFFER, (GLuint)gameFbo);
  g_handTrailShader.unuse();
}

} // namespace

void reset() {
  g_trailValid = false;
  g_preHandValid = false;
  g_handTrailValid = false;
  g_haveLastRot = false;
}

void shutdown() {
  g_shutdown.store(true);
  reset();
}

void beforeHand() {
  SafeGuard::run("MotionBlur::beforeHand", []() {
    View view;
    int w = 0, h = 0;
    g_hookedFrame = g_frameId;
    if (!prepare(view, w, h)) return;
    ScreenSpace ss(w, h);
    blurFrame(view, w, h);
    if (handBlurWanted()) {
      glBindTexture(GL_TEXTURE_2D, g_preHandTex);
      glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
      g_preHandValid = true;
    } else {
      g_preHandValid = false;
      g_handTrailValid = false;
    }
  });
}

void afterHand() {
  SafeGuard::run("MotionBlur::afterHand", []() {
    if (g_shutdown.load() || !g_preHandValid || !handBlurWanted()) return;
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    const int w = vp[2], h = vp[3];
    if (w != g_texW || h != g_texH) return;
    ScreenSpace ss(w, h);
    handPass(w, h);
    g_preHandValid = false;
  });
}

void render() {
  const bool hooked = g_hookedFrame == g_frameId;
  ++g_frameId;
  if (hooked) return;

  View view;
  int w = 0, h = 0;
  if (!prepare(view, w, h)) return;
  GlGuard::GlTextureGuard texGuard;
  ScreenSpace ss(w, h);
  blurFrame(view, w, h);
}

} // namespace MotionBlur
