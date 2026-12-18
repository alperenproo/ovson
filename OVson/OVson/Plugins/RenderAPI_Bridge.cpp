#include "RenderAPI_Bridge.h"
#include "PluginLoader.h"
#include "../Render/RenderUtils.h"
#include "../Render/FontRenderer.h"
#include "../Render/Framebuffer.h"
#include "../Render/Shader.h"
#include "../Render/GL.h"
#include "../Utils/Logger.h"
#include <windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace {

struct Camera {
  float mv[16] = {0};
  float proj[16] = {0};
  double x = 0, y = 0, z = 0;
  int vp[4] = {0, 0, 0, 0};
  int guiScale = 2;
  bool valid = false;
} g_cam;

bool g_in2D = false;
bool g_in3D = false;
float g_prevAnimAlpha = 1.0f;
float g_prevPixelScale = 1.0f;
int g_2dScale = 2;

FontRenderer &font() {
  static FontRenderer f;
  if (!f.isInitialized()) f.init(wglGetCurrentDC());
  return f;
}

std::string toStd(JNIEnv *env, jstring s) {
  if (!s) return std::string();
  const char *c = env->GetStringUTFChars(s, nullptr);
  std::string out = c ? c : "";
  if (c) env->ReleaseStringUTFChars(s, c);
  return out;
}

void color(int argb) {
  glColor4f(((argb >> 16) & 0xFF) / 255.0f, ((argb >> 8) & 0xFF) / 255.0f,
            (argb & 0xFF) / 255.0f, ((argb >> 24) & 0xFF) / 255.0f);
}

float alphaOf(int argb) { return ((unsigned)argb >> 24) / 255.0f; }

void mul(const float *a, const float *b, float *out) {
  for (int c = 0; c < 4; ++c)
    for (int r = 0; r < 4; ++r) {
      float s = 0;
      for (int k = 0; k < 4; ++k) s += a[k * 4 + r] * b[c * 4 + k];
      out[c * 4 + r] = s;
    }
}

bool invert(const float *m, float *inv) {
  double t[16];
  t[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
  t[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
  t[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
  t[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
  t[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
  t[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
  t[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
  t[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
  t[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
  t[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
  t[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
  t[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
  t[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
  t[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
  t[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
  t[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
  double det = m[0] * t[0] + m[1] * t[4] + m[2] * t[8] + m[3] * t[12];
  if (std::fabs(det) < 1e-12) return false;
  for (int i = 0; i < 16; ++i) inv[i] = (float)(t[i] / det);
  return true;
}

const char *kBlurVert = R"glsl(
#version 120
varying vec2 uv;
void main() { uv = gl_MultiTexCoord0.xy; gl_Position = ftransform(); }
)glsl";
const char *kBlurFrag = R"glsl(
#version 120
uniform sampler2D tex;
uniform vec2 dir;
uniform float radius;
varying vec2 uv;
void main() {
  float sigma = max(radius * 0.5, 0.5);
  vec4 sum = vec4(0.0);
  float wsum = 0.0;
  for (int i = -32; i <= 32; i++) {
    float fi = float(i);
    if (abs(fi) > radius) continue;
    float w = exp(-fi * fi / (2.0 * sigma * sigma));
    sum += texture2D(tex, uv + dir * fi) * w;
    wsum += w;
  }
  gl_FragColor = sum / wsum;
}
)glsl";

Shader g_blurShader;
bool g_blurTried = false;
GLuint g_captureTex = 0;
int g_captureW = 0, g_captureH = 0;
Framebuffer g_blurA, g_blurB, g_bloom;
GLint g_bloomPrevFbo = 0;
bool g_bloomActive = false;

bool blurReady() {
  if (!g_blurTried) {
    g_blurTried = true;
    if (!g_blurShader.compile(kBlurVert, kBlurFrag))
      Logger::error("[RenderAPI] blur shader failed to compile");
  }
  return g_blurShader.isCompiled() && glBindFramebuffer;
}

void quadUV(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) {
  glBegin(GL_QUADS);
  glTexCoord2f(u0, v0); glVertex2f(x0, y0);
  glTexCoord2f(u1, v0); glVertex2f(x1, y0);
  glTexCoord2f(u1, v1); glVertex2f(x1, y1);
  glTexCoord2f(u0, v1); glVertex2f(x0, y1);
  glEnd();
}

bool gaussian(GLuint srcTex, int w, int h, float radius) {
  const int hw = (std::max)(1, w / 2), hh = (std::max)(1, h / 2);
  g_blurA.resize(hw, hh);
  g_blurB.resize(hw, hh);
  if (!g_blurA.isInitialized() || !g_blurB.isInitialized()) return false;
  GLint prevFbo = 0, prevProg = 0, vp[4];
  const GLboolean scissorOn = glIsEnabled(GL_SCISSOR_TEST);
  if (scissorOn) glDisable(GL_SCISSOR_TEST);
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
  glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
  glGetIntegerv(GL_VIEWPORT, vp);
  glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0, 1, 0, 1, -1, 1);
  glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
  glDisable(GL_BLEND);
  glEnable(GL_TEXTURE_2D);
  glColor4f(1, 1, 1, 1);
  const float r = (std::max)(1.0f, (std::min)(32.0f, radius * 0.5f));
  g_blurShader.use();
  g_blurShader.setUniform1i("tex", 0);
  g_blurShader.setUniform1f("radius", r);
  g_blurA.bind();
  glViewport(0, 0, hw, hh);
  glBindTexture(GL_TEXTURE_2D, srcTex);
  g_blurShader.setUniform2f("dir", 1.0f / (float)w * 2.0f, 0.0f);
  quadUV(0, 0, 1, 1, 0, 0, 1, 1);
  g_blurB.bind();
  glBindTexture(GL_TEXTURE_2D, g_blurA.getTexture());
  g_blurShader.setUniform2f("dir", 0.0f, 1.0f / (float)hh);
  quadUV(0, 0, 1, 1, 0, 0, 1, 1);
  if (glUseProgram) glUseProgram((GLuint)prevProg);
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
  glViewport(vp[0], vp[1], vp[2], vp[3]);
  glMatrixMode(GL_PROJECTION); glPopMatrix();
  glMatrixMode(GL_MODELVIEW); glPopMatrix();
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  if (scissorOn) glEnable(GL_SCISSOR_TEST);
  return true;
}


void JNICALL setCamera(JNIEnv *env, jclass, jfloatArray mv, jfloatArray proj, jdouble cx, jdouble cy,
                       jdouble cz, jint guiScale) {
  if (!mv || !proj) {
    g_cam.guiScale = guiScale > 0 ? guiScale : 1;
    glGetIntegerv(GL_VIEWPORT, g_cam.vp);
    g_cam.valid = g_cam.vp[2] > 0 && g_cam.vp[3] > 0;
    return;
  }
  if (env->GetArrayLength(mv) < 16 || env->GetArrayLength(proj) < 16) return;
  env->GetFloatArrayRegion(mv, 0, 16, g_cam.mv);
  env->GetFloatArrayRegion(proj, 0, 16, g_cam.proj);
  g_cam.x = cx; g_cam.y = cy; g_cam.z = cz;
  g_cam.guiScale = guiScale > 0 ? guiScale : 1;
  glGetIntegerv(GL_VIEWPORT, g_cam.vp);
  g_cam.valid = g_cam.vp[2] > 0 && g_cam.vp[3] > 0;
}

void beginCommon() {
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glMatrixMode(GL_PROJECTION); glPushMatrix();
  glMatrixMode(GL_TEXTURE); glPushMatrix(); glLoadIdentity();
  glMatrixMode(GL_MODELVIEW); glPushMatrix();
  if (glUseProgram) glUseProgram(0);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_LIGHTING);
  glDisable(GL_ALPHA_TEST);
  glDisable(GL_FOG);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glShadeModel(GL_SMOOTH);
  g_prevAnimAlpha = RenderUtils::g_animAlpha;
  RenderUtils::g_animAlpha = 1.0f;
}

void endCommon() {
  RenderUtils::g_animAlpha = g_prevAnimAlpha;
  glMatrixMode(GL_TEXTURE); glPopMatrix();
  glMatrixMode(GL_PROJECTION); glPopMatrix();
  glMatrixMode(GL_MODELVIEW); glPopMatrix();
  glPopAttrib();
}

jboolean JNICALL begin3D(JNIEnv *, jclass, jfloat) {
  if (!g_cam.valid || g_in3D || g_in2D) return JNI_FALSE;
  beginCommon();
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(g_cam.proj);
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(g_cam.mv);
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_LINE_SMOOTH);
  glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
  glDepthMask(GL_FALSE);
  g_in3D = true;
  return JNI_TRUE;
}

jboolean JNICALL begin3DWorld(JNIEnv *, jclass, jdouble cx, jdouble cy, jdouble cz) {
  if (g_in3D || g_in2D) return JNI_FALSE;
  beginCommon();
  glGetFloatv(GL_MODELVIEW_MATRIX, g_cam.mv);
  glGetFloatv(GL_PROJECTION_MATRIX, g_cam.proj);
  glGetIntegerv(GL_VIEWPORT, g_cam.vp);
  g_cam.x = cx;
  g_cam.y = cy;
  g_cam.z = cz;
  g_cam.valid = g_cam.vp[2] > 0 && g_cam.vp[3] > 0;
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_LINE_SMOOTH);
  glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
  glDepthMask(GL_FALSE);
  g_in3D = true;
  return JNI_TRUE;
}

void JNICALL end3D(JNIEnv *, jclass) {
  if (!g_in3D) return;
  g_in3D = false;
  endCommon();
}

void JNICALL begin2D(JNIEnv *, jclass, jint scale) {
  if (g_in2D || g_in3D) return;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  g_2dScale = scale > 0 ? scale : 1;
  beginCommon();
  glMatrixMode(GL_PROJECTION); glLoadIdentity();
  glOrtho(0, vp[2] / (double)g_2dScale, vp[3] / (double)g_2dScale, 0, -1000, 1000);
  glMatrixMode(GL_MODELVIEW); glLoadIdentity();
  glEnable(GL_TEXTURE_2D);
  g_prevPixelScale = FontRenderer::getPixelScale();
  FontRenderer::setPixelScale((float)g_2dScale);
  g_in2D = true;
}

void JNICALL end2D(JNIEnv *, jclass) {
  if (!g_in2D) return;
  if (g_bloomActive) {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_bloomPrevFbo);
    g_bloomActive = false;
  }
  g_in2D = false;
  FontRenderer::setPixelScale(g_prevPixelScale);
  endCommon();
}

void JNICALL rect(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jint c) {
  if (!g_in2D) return;
  RenderUtils::drawRect(x, y, w, h, (DWORD)c, alphaOf(c));
  glEnable(GL_TEXTURE_2D);
}

void JNICALL roundedRect(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jfloat r, jint c) {
  if (!g_in2D) return;
  RenderUtils::drawRoundedRect(x, y, w, h, r, (DWORD)c, alphaOf(c));
  glEnable(GL_TEXTURE_2D);
}

void JNICALL outline(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jfloat t, jint c) {
  if (!g_in2D) return;
  RenderUtils::drawOutline(x, y, w, h, t, (DWORD)c, alphaOf(c));
  glEnable(GL_TEXTURE_2D);
}

void JNICALL roundedOutline(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jfloat r, jfloat t, jint c) {
  if (!g_in2D) return;
  RenderUtils::drawRoundedOutline(x, y, w, h, r, t, (DWORD)c, alphaOf(c));
  glEnable(GL_TEXTURE_2D);
}

void JNICALL glow(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jfloat r, jint c, jfloat intensity) {
  if (!g_in2D) return;
  RenderUtils::drawGlow(x, y, w, h, r, (DWORD)c, intensity);
  glEnable(GL_TEXTURE_2D);
}

void JNICALL gradientRect(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jint top, jint bottom) {
  if (!g_in2D) return;
  RenderUtils::drawGradientRect(x, y, w, h, (DWORD)top, (DWORD)bottom, 1.0f);
  glEnable(GL_TEXTURE_2D);
}

void JNICALL line2D(JNIEnv *, jclass, jfloat x1, jfloat y1, jfloat x2, jfloat y2, jfloat width, jint c) {
  if (!g_in2D) return;
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_LINE_SMOOTH);
  glLineWidth((std::max)(0.5f, width * g_2dScale));
  color(c);
  glBegin(GL_LINES);
  glVertex2f(x1, y1);
  glVertex2f(x2, y2);
  glEnd();
  glLineWidth(1.0f);
  glDisable(GL_LINE_SMOOTH);
  glEnable(GL_TEXTURE_2D);
}

void JNICALL circle(JNIEnv *, jclass, jfloat x, jfloat y, jfloat r, jint c) {
  if (!g_in2D) return;
  RenderUtils::drawCircle(x, y, r, (DWORD)c, 1.0f);
  glEnable(GL_TEXTURE_2D);
}

void JNICALL image(JNIEnv *, jclass, jint tex, jfloat x, jfloat y, jfloat w, jfloat h) {
  if (!g_in2D || tex <= 0) return;
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
  glColor4f(1, 1, 1, 1);
  quadUV(x, y, x + w, y + h, 0, 0, 1, 1);
  glBindTexture(GL_TEXTURE_2D, 0);
}

constexpr float kTextFontScale = 0.3125f;

void drawText(const std::string &s, float x, float y, int c, float scale, bool shadow) {
  FontRenderer &f = font();
  const float fs = kTextFontScale * scale;
  const float top = y + 3.5f * scale - 23.5f * fs;
  if (shadow) {
    uint32_t a = ((unsigned)c >> 24) & 0xFF;
    if (a == 0) a = 0xFF;
    const uint32_t sc = (a << 24) | ((((unsigned)c >> 16) & 0xFF) / 4 << 16) |
                        ((((unsigned)c >> 8) & 0xFF) / 4 << 8) | (((unsigned)c & 0xFF) / 4);
    f.drawString(x + scale, top + scale, s, sc, fs);
  }
  f.drawString(x, top, s, (uint32_t)c, fs);
}

void JNICALL text(JNIEnv *env, jclass, jstring js, jfloat x, jfloat y, jint c, jfloat scale, jboolean shadow) {
  if (!g_in2D || !js) return;
  drawText(toStd(env, js), x, y, c, scale > 0 ? scale : 1.0f, shadow == JNI_TRUE);
}

jfloat JNICALL textWidth(JNIEnv *env, jclass, jstring js, jfloat scale) {
  if (!js) return 0.0f;
  const float fs = kTextFontScale * (scale > 0 ? scale : 1.0f);
  return font().getStringWidth(toStd(env, js)) * (fs / 0.5f);
}

void JNICALL scissor(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h) {
  if (!g_in2D) return;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  const float s = (float)g_2dScale;
  glEnable(GL_SCISSOR_TEST);
  glScissor((GLint)(x * s), (GLint)(vp[3] - (y + h) * s), (GLsizei)(std::max)(0.0f, w * s),
            (GLsizei)(std::max)(0.0f, h * s));
}

void JNICALL noScissor(JNIEnv *, jclass) {
  glDisable(GL_SCISSOR_TEST);
}

void JNICALL blur(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jint radius, jfloat strength) {
  if (!g_in2D || w <= 0 || h <= 0 || !blurReady()) return;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  const int W = vp[2], H = vp[3];
  if (!g_captureTex || g_captureW != W || g_captureH != H) {
    if (!g_captureTex) glGenTextures(1, &g_captureTex);
    glBindTexture(GL_TEXTURE_2D, g_captureTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    g_captureW = W;
    g_captureH = H;
  }
  glBindTexture(GL_TEXTURE_2D, g_captureTex);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], W, H);
  if (!gaussian(g_captureTex, W, H, (float)radius)) return;
  const float s = (float)g_2dScale;
  const float u0 = x * s / W, u1 = (x + w) * s / W;
  const float v0 = 1.0f - y * s / H, v1 = 1.0f - (y + h) * s / H;
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, g_blurB.getTexture());
  glColor4f(1, 1, 1, (std::max)(0.0f, (std::min)(1.0f, strength)));
  constexpr GLenum kCombine = 0x8570, kCombineRgb = 0x8571, kCombineAlpha = 0x8572;
  constexpr GLenum kSource0Alpha = 0x8588, kPrimaryColor = 0x8578;
  glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, kCombine);
  glTexEnvi(GL_TEXTURE_ENV, kCombineRgb, GL_MODULATE);
  glTexEnvi(GL_TEXTURE_ENV, kCombineAlpha, GL_REPLACE);
  glTexEnvi(GL_TEXTURE_ENV, kSource0Alpha, kPrimaryColor);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  quadUV(x, y, x + w, y + h, u0, v0, u1, v1);
  glTexEnvi(GL_TEXTURE_ENV, kSource0Alpha, GL_TEXTURE);
  glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
  glBindTexture(GL_TEXTURE_2D, 0);
}

jboolean JNICALL beginBloom(JNIEnv *, jclass) {
  if (!g_in2D || g_bloomActive || !blurReady()) return JNI_FALSE;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  g_bloom.resize(vp[2], vp[3]);
  if (!g_bloom.isInitialized()) return JNI_FALSE;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g_bloomPrevFbo);
  g_bloom.bind();
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  g_bloomActive = true;
  return JNI_TRUE;
}

void JNICALL applyBloom(JNIEnv *, jclass, jint radius, jfloat strength) {
  if (!g_bloomActive) return;
  g_bloomActive = false;
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_bloomPrevFbo);
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  const float W = vp[2] / (float)g_2dScale, H = vp[3] / (float)g_2dScale;
  glEnable(GL_TEXTURE_2D);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glColor4f(1, 1, 1, 1);
  glBindTexture(GL_TEXTURE_2D, g_bloom.getTexture());
  quadUV(0, 0, W, H, 0, 1, 1, 0);
  if (gaussian(g_bloom.getTexture(), vp[2], vp[3], (float)radius)) {
    glEnable(GL_TEXTURE_2D);
    glBlendFunc(GL_ONE, GL_ONE);
    const float k = (std::max)(0.0f, (std::min)(4.0f, strength));
    glColor4f(k, k, k, k);
    glBindTexture(GL_TEXTURE_2D, g_blurB.getTexture());
    quadUV(0, 0, W, H, 0, 1, 1, 0);
  }
  glBindTexture(GL_TEXTURE_2D, 0);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

jboolean JNICALL beginItem(JNIEnv *, jclass, jfloat x, jfloat y, jfloat scale) {
  if (!g_in2D) return JNI_FALSE;
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glPushMatrix();
  glTranslatef(x, y, 0.0f);
  glScalef(scale, scale, 1.0f);
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glEnable(GL_TEXTURE_2D);
  glEnable(0x803A);  // GL_RESCALE_NORMAL
  glColor4f(1, 1, 1, 1);
  return JNI_TRUE;
}

void JNICALL endItem(JNIEnv *, jclass) {
  glPopMatrix();
  glPopAttrib();
}

void JNICALL line3D(JNIEnv *, jclass, jdouble x1, jdouble y1, jdouble z1, jdouble x2, jdouble y2,
                    jdouble z2, jfloat width, jint c) {
  if (!g_in3D) return;
  glLineWidth((std::max)(0.5f, width));
  color(c);
  glBegin(GL_LINES);
  glVertex3d(x1 - g_cam.x, y1 - g_cam.y, z1 - g_cam.z);
  glVertex3d(x2 - g_cam.x, y2 - g_cam.y, z2 - g_cam.z);
  glEnd();
  glLineWidth(1.0f);
}

void JNICALL box3D(JNIEnv *, jclass, jdouble ax, jdouble ay, jdouble az, jdouble bx, jdouble by, jdouble bz,
                   jint c, jboolean filled, jboolean outlined) {
  if (!g_in3D) return;
  const double x0 = ax - g_cam.x, y0 = ay - g_cam.y, z0 = az - g_cam.z;
  const double x1 = bx - g_cam.x, y1 = by - g_cam.y, z1 = bz - g_cam.z;
  if (filled) {
    color(c);
    glBegin(GL_QUADS);
    glVertex3d(x0, y0, z0); glVertex3d(x1, y0, z0); glVertex3d(x1, y0, z1); glVertex3d(x0, y0, z1);  // bottom
    glVertex3d(x0, y1, z0); glVertex3d(x0, y1, z1); glVertex3d(x1, y1, z1); glVertex3d(x1, y1, z0);  // top
    glVertex3d(x0, y0, z0); glVertex3d(x0, y1, z0); glVertex3d(x1, y1, z0); glVertex3d(x1, y0, z0);  // north
    glVertex3d(x0, y0, z1); glVertex3d(x1, y0, z1); glVertex3d(x1, y1, z1); glVertex3d(x0, y1, z1);  // south
    glVertex3d(x0, y0, z0); glVertex3d(x0, y0, z1); glVertex3d(x0, y1, z1); glVertex3d(x0, y1, z0);  // west
    glVertex3d(x1, y0, z0); glVertex3d(x1, y1, z0); glVertex3d(x1, y1, z1); glVertex3d(x1, y0, z1);  // east
    glEnd();
  }
  if (outlined) {
    const float a = (std::min)(1.0f, alphaOf(c) * (filled ? 2.5f : 1.0f));
    glColor4f(((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f, a);
    glLineWidth(1.5f);
    glBegin(GL_LINES);
    const double xs[2] = {x0, x1}, ys[2] = {y0, y1}, zs[2] = {z0, z1};
    for (int i = 0; i < 2; ++i)
      for (int j = 0; j < 2; ++j) {
        glVertex3d(x0, ys[i], zs[j]); glVertex3d(x1, ys[i], zs[j]);
        glVertex3d(xs[i], y0, zs[j]); glVertex3d(xs[i], y1, zs[j]);
        glVertex3d(xs[i], ys[j], z0); glVertex3d(xs[i], ys[j], z1);
      }
    glEnd();
    glLineWidth(1.0f);
  }
}

void JNICALL plane3D(JNIEnv *, jclass, jdouble x, jdouble y, jdouble z, jfloat radius, jint c) {
  if (!g_in3D) return;
  const double cx = x - g_cam.x, cy = y - g_cam.y + 0.01, cz = z - g_cam.z;
  color(c);
  glBegin(GL_TRIANGLE_FAN);
  glVertex3d(cx, cy, cz);
  for (int i = 0; i <= 48; ++i) {
    const double a = i * 6.283185307179586 / 48.0;
    glVertex3d(cx + std::cos(a) * radius, cy, cz + std::sin(a) * radius);
  }
  glEnd();
}

void JNICALL text3D(JNIEnv *env, jclass, jstring js, jdouble x, jdouble y, jdouble z, jfloat scale,
                    jboolean centered, jboolean background, jint c) {
  if (!g_in3D || !js) return;
  const std::string s = toStd(env, js);
  const float k = 0.025f * (scale > 0 ? scale : 1.0f);
  const float *m = g_cam.mv;
  const float rx = m[0], ry = m[4], rz = m[8];
  const float ux = m[1], uy = m[5], uz = m[9];
  const float fx = m[2], fy = m[6], fz = m[10];
  const float basis[16] = {rx * k, ry * k, rz * k, 0,
                           -ux * k, -uy * k, -uz * k, 0,
                           fx * k, fy * k, fz * k, 0,
                           (float)(x - g_cam.x), (float)(y - g_cam.y), (float)(z - g_cam.z), 1};
  glPushMatrix();
  glMultMatrixf(basis);
  const float w = font().getStringWidth(s) * (kTextFontScale / 0.5f);
  const float ox = centered ? -w / 2.0f : 0.0f;
  if (background) {
    glDisable(GL_TEXTURE_2D);
    glColor4f(0, 0, 0, 0.25f);
    glBegin(GL_QUADS);
    glVertex2f(ox - 2, -1); glVertex2f(ox - 2, 9); glVertex2f(ox + w + 2, 9); glVertex2f(ox + w + 2, -1);
    glEnd();
  }
  glEnable(GL_TEXTURE_2D);
  drawText(s, ox, 0.0f, c, 1.0f, false);
  glDisable(GL_TEXTURE_2D);
  glPopMatrix();
}

jfloatArray JNICALL project(JNIEnv *env, jclass, jdouble x, jdouble y, jdouble z) {
  if (!g_cam.valid) return nullptr;
  float pm[16];
  mul(g_cam.proj, g_cam.mv, pm);
  const float v[4] = {(float)(x - g_cam.x), (float)(y - g_cam.y), (float)(z - g_cam.z), 1.0f};
  float o[4];
  for (int r = 0; r < 4; ++r) o[r] = pm[r] * v[0] + pm[4 + r] * v[1] + pm[8 + r] * v[2] + pm[12 + r] * v[3];
  if (o[3] <= 0.0001f) return nullptr;  // behind the camera
  const float nx = o[0] / o[3], ny = o[1] / o[3], nz = o[2] / o[3];
  float out[3] = {(nx * 0.5f + 0.5f) * g_cam.vp[2], (1.0f - (ny * 0.5f + 0.5f)) * g_cam.vp[3], nz * 0.5f + 0.5f};
  jfloatArray arr = env->NewFloatArray(3);
  if (arr) env->SetFloatArrayRegion(arr, 0, 3, out);
  return arr;
}

jdoubleArray JNICALL unproject(JNIEnv *env, jclass, jfloat sx, jfloat sy, jfloat depth) {
  if (!g_cam.valid) return nullptr;
  float pm[16], inv[16];
  mul(g_cam.proj, g_cam.mv, pm);
  if (!invert(pm, inv)) return nullptr;
  const float n[4] = {sx / g_cam.vp[2] * 2.0f - 1.0f, 1.0f - sy / g_cam.vp[3] * 2.0f, depth * 2.0f - 1.0f, 1.0f};
  double o[4];
  for (int r = 0; r < 4; ++r) o[r] = inv[r] * n[0] + inv[4 + r] * n[1] + inv[8 + r] * n[2] + inv[12 + r] * n[3];
  if (std::fabs(o[3]) < 1e-9) return nullptr;
  double out[3] = {o[0] / o[3] + g_cam.x, o[1] / o[3] + g_cam.y, o[2] / o[3] + g_cam.z};
  jdoubleArray arr = env->NewDoubleArray(3);
  if (arr) env->SetDoubleArrayRegion(arr, 0, 3, out);
  return arr;
}

}  // namespace

namespace RenderAPIBridge {
void registerNatives(JNIEnv *env, jclass cls) {
  static JNINativeMethod methods[] = {
      {(char *)"setCamera", (char *)"([F[FDDDI)V", (void *)setCamera},
      {(char *)"begin3D", (char *)"(F)Z", (void *)begin3D},
      {(char *)"begin3DWorld", (char *)"(DDD)Z", (void *)begin3DWorld},
      {(char *)"end3D", (char *)"()V", (void *)end3D},
      {(char *)"begin2D", (char *)"(I)V", (void *)begin2D},
      {(char *)"end2D", (char *)"()V", (void *)end2D},
      {(char *)"rect", (char *)"(FFFFI)V", (void *)rect},
      {(char *)"roundedRect", (char *)"(FFFFFI)V", (void *)roundedRect},
      {(char *)"outline", (char *)"(FFFFFI)V", (void *)outline},
      {(char *)"roundedOutline", (char *)"(FFFFFFI)V", (void *)roundedOutline},
      {(char *)"glow", (char *)"(FFFFFIF)V", (void *)glow},
      {(char *)"gradientRect", (char *)"(FFFFII)V", (void *)gradientRect},
      {(char *)"line2D", (char *)"(FFFFFI)V", (void *)line2D},
      {(char *)"circle", (char *)"(FFFI)V", (void *)circle},
      {(char *)"image", (char *)"(IFFFF)V", (void *)image},
      {(char *)"text", (char *)"(Ljava/lang/String;FFIFZ)V", (void *)text},
      {(char *)"textWidth", (char *)"(Ljava/lang/String;F)F", (void *)textWidth},
      {(char *)"scissor", (char *)"(FFFF)V", (void *)scissor},
      {(char *)"noScissor", (char *)"()V", (void *)noScissor},
      {(char *)"blur", (char *)"(FFFFIF)V", (void *)blur},
      {(char *)"beginBloom", (char *)"()Z", (void *)beginBloom},
      {(char *)"applyBloom", (char *)"(IF)V", (void *)applyBloom},
      {(char *)"beginItem", (char *)"(FFF)Z", (void *)beginItem},
      {(char *)"endItem", (char *)"()V", (void *)endItem},
      {(char *)"line3D", (char *)"(DDDDDDFI)V", (void *)line3D},
      {(char *)"box3D", (char *)"(DDDDDDIZZ)V", (void *)box3D},
      {(char *)"plane3D", (char *)"(DDDFI)V", (void *)plane3D},
      {(char *)"text3D", (char *)"(Ljava/lang/String;DDDFZZI)V", (void *)text3D},
      {(char *)"project", (char *)"(DDD)[F", (void *)project},
      {(char *)"unproject", (char *)"(FFF)[D", (void *)unproject},
  };
  PluginLoader::registerNativesSafe(env, cls, methods, (int)(sizeof(methods) / sizeof(methods[0])),
                                    "NativeRender");
}
}  // namespace RenderAPIBridge
