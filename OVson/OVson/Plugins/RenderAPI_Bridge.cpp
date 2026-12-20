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
#include <vector>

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
struct Origin {
  double x = 0, y = 0, z = 0;
} g_org;
std::vector<Origin> g_spaces;
bool g_depthLive = false;
bool g_depthOn = false;
bool g_additive = false;
bool g_inPanel = false;
bool g_recording = false;
bool g_solid = false;
bool g_glow3D = false;
bool g_depthTried = false;
bool g_depthCopied = false;
float g_prevAnimAlpha = 1.0f;
float g_prevPixelScale = 1.0f;
float g_elementX = 0, g_elementY = 0, g_elementScale = 1;
bool g_inElement = false;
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

Shader &g_blurShader = *new Shader;
bool g_blurTried = false;
GLuint g_captureTex = 0;
int g_captureW = 0, g_captureH = 0;
Framebuffer &g_blurA = *new Framebuffer, &g_blurB = *new Framebuffer, &g_bloom = *new Framebuffer;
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
  GLint prevFbo = 0, prevProg = 0, vp[4];
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
  g_blurA.resize(hw, hh);
  g_blurB.resize(hw, hh);
  if (!g_blurA.isInitialized() || !g_blurB.isInitialized()) {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    return false;
  }
  const GLboolean scissorOn = glIsEnabled(GL_SCISSOR_TEST);
  if (scissorOn) glDisable(GL_SCISSOR_TEST);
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

void start3D(bool depthLive) {
  g_org.x = g_cam.x;
  g_org.y = g_cam.y;
  g_org.z = g_cam.z;
  g_spaces.clear();
  g_depthLive = depthLive;
  g_depthOn = g_additive = g_inPanel = g_recording = g_solid = g_glow3D = false;
  g_depthTried = g_depthCopied = false;
  g_in3D = true;
}

void JNICALL reset3D(JNIEnv *env, jclass cls);

jboolean JNICALL begin3D(JNIEnv *, jclass, jfloat) {
  if (!g_cam.valid || g_in3D || g_in2D) return JNI_FALSE;
  beginCommon();
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(g_cam.proj);
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(g_cam.mv);
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_LINE_SMOOTH);
  glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
  glDepthMask(GL_FALSE);
  start3D(false);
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
  start3D(true);
  return JNI_TRUE;
}

void JNICALL end3D(JNIEnv *env, jclass cls) {
  reset3D(env, cls);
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

void cancelBloom() {
  if (!g_bloomActive) return;
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_bloomPrevFbo);
  g_bloomActive = false;
}

jboolean JNICALL pushElement(JNIEnv *, jclass, jfloat x, jfloat y, jfloat scale) {
  if (!g_in2D || g_inPanel || g_inElement || scale <= 0) return JNI_FALSE;
  cancelBloom();
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  glTranslatef(x, y, 0);
  glScalef(scale, scale, 1);
  FontRenderer::setPixelScale(g_2dScale * scale);
  g_elementX = x;
  g_elementY = y;
  g_elementScale = scale;
  g_inElement = true;
  return JNI_TRUE;
}

void JNICALL popElement(JNIEnv *, jclass) {
  if (!g_inElement) return;
  cancelBloom();
  FontRenderer::setPixelScale((float)g_2dScale);
  g_elementX = g_elementY = 0;
  g_elementScale = 1;
  g_inElement = false;
  glMatrixMode(GL_MODELVIEW);
  glPopMatrix();
  glPopAttrib();
}

void JNICALL end2D(JNIEnv *env, jclass cls) {
  if (!g_in2D || g_inPanel) return;
  popElement(env, cls);
  cancelBloom();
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
  glLineWidth((std::max)(0.5f, width * g_2dScale * g_elementScale));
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
  if (!g_in2D || g_inPanel) return;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  const float s = (float)g_2dScale;
  x = g_elementX + x * g_elementScale;
  y = g_elementY + y * g_elementScale;
  w *= g_elementScale;
  h *= g_elementScale;
  glEnable(GL_SCISSOR_TEST);
  glScissor((GLint)(x * s), (GLint)(vp[3] - (y + h) * s), (GLsizei)(std::max)(0.0f, w * s),
            (GLsizei)(std::max)(0.0f, h * s));
}

void JNICALL noScissor(JNIEnv *, jclass) {
  glDisable(GL_SCISSOR_TEST);
}

void JNICALL blur(JNIEnv *, jclass, jfloat x, jfloat y, jfloat w, jfloat h, jint radius, jfloat strength) {
  if (!g_in2D || g_inPanel || w <= 0 || h <= 0 || !blurReady()) return;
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
  const float sx = g_elementX + x * g_elementScale, sy = g_elementY + y * g_elementScale;
  const float u0 = sx * s / W, u1 = (sx + w * g_elementScale) * s / W;
  const float v0 = 1.0f - sy * s / H, v1 = 1.0f - (sy + h * g_elementScale) * s / H;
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
  if (!g_in2D || g_inPanel || g_bloomActive || !blurReady()) return JNI_FALSE;
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g_bloomPrevFbo);
  g_bloom.resize(vp[2], vp[3]);
  if (!g_bloom.isInitialized()) {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_bloomPrevFbo);
    return JNI_FALSE;
  }
  g_bloom.bind();
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  g_bloomActive = true;
  return JNI_TRUE;
}

void drawBloom(float W, float H, int pixelsX, int pixelsY, int radius, float strength) {
  glEnable(GL_TEXTURE_2D);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glColor4f(1, 1, 1, 1);
  glBindTexture(GL_TEXTURE_2D, g_bloom.getTexture());
  quadUV(0, 0, W, H, 0, 1, 1, 0);
  if (gaussian(g_bloom.getTexture(), pixelsX, pixelsY, (float)radius)) {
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

void JNICALL applyBloom(JNIEnv *, jclass, jint radius, jfloat strength) {
  if (!g_bloomActive) return;
  g_bloomActive = false;
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_bloomPrevFbo);
  GLint vp[4];
  glGetIntegerv(GL_VIEWPORT, vp);
  const float W = vp[2] / (float)g_2dScale, H = vp[3] / (float)g_2dScale;
  glPushMatrix();
  glLoadIdentity();
  drawBloom(W, H, vp[2], vp[3], radius, strength);
  glPopMatrix();
}

jboolean JNICALL beginItem(JNIEnv *, jclass, jfloat x, jfloat y, jfloat scale) {
  if (!g_in2D || g_inPanel) return JNI_FALSE;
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

void flushBatch();

void JNICALL line3D(JNIEnv *, jclass, jdouble x1, jdouble y1, jdouble z1, jdouble x2, jdouble y2,
                    jdouble z2, jfloat width, jint c) {
  if (!g_in3D) return;
  flushBatch();
  glLineWidth((std::max)(0.5f, width));
  color(c);
  glBegin(GL_LINES);
  glVertex3d(x1 - g_org.x, y1 - g_org.y, z1 - g_org.z);
  glVertex3d(x2 - g_org.x, y2 - g_org.y, z2 - g_org.z);
  glEnd();
  glLineWidth(1.0f);
}

void JNICALL box3D(JNIEnv *, jclass, jdouble ax, jdouble ay, jdouble az, jdouble bx, jdouble by, jdouble bz,
                   jint c, jboolean filled, jboolean outlined) {
  if (!g_in3D) return;
  flushBatch();
  const double x0 = ax - g_org.x, y0 = ay - g_org.y, z0 = az - g_org.z;
  const double x1 = bx - g_org.x, y1 = by - g_org.y, z1 = bz - g_org.z;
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
  flushBatch();
  const double cx = x - g_org.x, cy = y - g_org.y + 0.01, cz = z - g_org.z;
  color(c);
  glBegin(GL_TRIANGLE_FAN);
  glVertex3d(cx, cy, cz);
  for (int i = 0; i <= 48; ++i) {
    const double a = i * 6.283185307179586 / 48.0;
    glVertex3d(cx + std::cos(a) * radius, cy, cz + std::sin(a) * radius);
  }
  glEnd();
}

void enterPlane(double x, double y, double z, float yaw, float pitch, float scale, bool faceCamera) {
  const float k = 0.025f * (scale > 0 ? scale : 1.0f);
  glPushMatrix();
  glTranslated(x - g_org.x, y - g_org.y, z - g_org.z);
  if (faceCamera) {
    float m[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, m);
    const float flat[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, m[12], m[13], m[14], 1};
    glLoadMatrixf(flat);
  } else {
    glRotatef(-yaw, 0, 1, 0);
    glRotatef(pitch, 1, 0, 0);
  }
  glScalef(k, -k, k);
}

void JNICALL text3D(JNIEnv *env, jclass, jstring js, jdouble x, jdouble y, jdouble z, jfloat scale,
                    jboolean centered, jboolean background, jint c) {
  if (!g_in3D || g_recording || !js) return;
  const std::string s = toStd(env, js);
  enterPlane(x, y, z, 0, 0, scale, true);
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

struct Batch {
  GLenum mode = 0;
  float width = 1;
  std::vector<float> points;
  std::vector<unsigned char> colors;
} g_batch;

void flushBatch() {
  if (g_batch.points.empty()) return;
  glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
  using BindBuffer = void(WINAPI *)(GLenum, GLuint);
  static const BindBuffer bindBuffer = (BindBuffer)wglGetProcAddress("glBindBuffer");
  GLint buffer = 0;
  glGetIntegerv(0x8894, &buffer);
  if (bindBuffer) bindBuffer(0x8892, 0);
  glDisableClientState(GL_NORMAL_ARRAY);
  glDisableClientState(GL_TEXTURE_COORD_ARRAY);
  glEnableClientState(GL_VERTEX_ARRAY);
  glEnableClientState(GL_COLOR_ARRAY);
  glVertexPointer(3, GL_FLOAT, 0, g_batch.points.data());
  glColorPointer(4, GL_UNSIGNED_BYTE, 0, g_batch.colors.data());
  if (g_batch.mode == GL_LINES) glLineWidth(g_batch.width);
  glDrawArrays(g_batch.mode, 0, (GLsizei)(g_batch.points.size() / 3));
  if (bindBuffer) bindBuffer(0x8892, (GLuint)buffer);
  glPopClientAttrib();
  g_batch.points.clear();
  g_batch.colors.clear();
}

void addToBatch(GLenum mode, float width, const double *p, const jint *colors, bool perPoint, int count) {
  if (g_batch.mode != mode || g_batch.width != width) flushBatch();
  g_batch.mode = mode;
  g_batch.width = width;
  for (int i = 0; i < count; ++i) {
    for (int k = 0; k < 3; ++k) g_batch.points.push_back((float)p[i * 3 + k]);
    const jint c = colors[perPoint ? i : 0];
    g_batch.colors.insert(g_batch.colors.end(), {(unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c,
                                                 (unsigned char)((unsigned)c >> 24)});
  }
}

void JNICALL mesh3D(JNIEnv *env, jclass, jint mode, jdoubleArray jpoints, jintArray jcolors, jint count,
                    jfloat width, jint texture, jfloatArray juv) {
  static const GLenum kModes[] = {GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN, GL_QUADS};
  if (!g_in3D || mode < 0 || mode > 5 || count <= 0 || !jpoints || !jcolors) return;
  const jsize colors = env->GetArrayLength(jcolors);
  if (env->GetArrayLength(jpoints) / 3 < count || colors < 1) return;
  const bool textured = texture > 0 && juv && env->GetArrayLength(juv) / 2 >= count;
  static std::vector<jdouble> p;
  static std::vector<jint> col;
  static std::vector<jfloat> uv;
  p.resize((size_t)count * 3);
  env->GetDoubleArrayRegion(jpoints, 0, count * 3, p.data());
  const bool perPoint = colors >= count;
  col.resize(perPoint ? (size_t)count : 1);
  env->GetIntArrayRegion(jcolors, 0, (jsize)col.size(), col.data());
  const GLenum kind = kModes[mode];
  if (g_recording && !textured && (kind == GL_LINES || kind == GL_TRIANGLES || kind == GL_QUADS)) {
    addToBatch(kind, kind == GL_LINES ? (std::max)(0.5f, width) : 1.0f, p.data(), col.data(), perPoint, count);
    return;
  }
  if (g_recording) flushBatch();
  if (textured) {
    uv.resize((size_t)count * 2);
    env->GetFloatArrayRegion(juv, 0, count * 2, uv.data());
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, (GLuint)texture);
  }
  if (mode < 2) glLineWidth((std::max)(0.5f, width));
  if (!perPoint) color(col[0]);
  glBegin(kModes[mode]);
  for (int i = 0; i < count; ++i) {
    if (perPoint) color(col[i]);
    if (textured) glTexCoord2f(uv[i * 2], uv[i * 2 + 1]);
    glVertex3d(p[i * 3] - g_org.x, p[i * 3 + 1] - g_org.y, p[i * 3 + 2] - g_org.z);
  }
  glEnd();
  if (mode < 2) glLineWidth(1.0f);
  if (textured) {
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
  }
}

void blend3D() {
  const GLenum dst = g_additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA;
  using Separate = void(WINAPI *)(GLenum, GLenum, GLenum, GLenum);
  static const Separate separate = (Separate)wglGetProcAddress("glBlendFuncSeparate");
  if (g_glow3D && separate) separate(GL_SRC_ALPHA, dst, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  else glBlendFunc(GL_SRC_ALPHA, dst);
}

void loadProjection3D() {
  glMatrixMode(GL_PROJECTION);
  glLoadMatrixf(g_cam.proj);
  if (g_depthOn) glScalef(0.999f, 0.999f, 0.999f);
  glMatrixMode(GL_MODELVIEW);
}

void JNICALL depth3D(JNIEnv *, jclass, jboolean on) {
  const bool want = on == JNI_TRUE && g_depthLive;
  if (!g_in3D || g_recording || g_solid || want == g_depthOn) return;
  g_depthOn = want;
  loadProjection3D();
  if (want) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
  } else {
    glDisable(GL_DEPTH_TEST);
  }
}

void JNICALL additive3D(JNIEnv *, jclass, jboolean on) {
  if (!g_in3D || g_recording) return;
  g_additive = on == JNI_TRUE;
  blend3D();
}

jboolean JNICALL pushSpace(JNIEnv *, jclass, jdouble x, jdouble y, jdouble z, jfloat yaw, jfloat pitch, jfloat scale) {
  if (!g_in3D || g_spaces.size() >= 12) return JNI_FALSE;
  flushBatch();
  glPushMatrix();
  glTranslated(x - g_org.x, y - g_org.y, z - g_org.z);
  glRotatef(-yaw, 0, 1, 0);
  glRotatef(pitch, 1, 0, 0);
  glScalef(scale, scale, scale);
  g_spaces.push_back(g_org);
  g_org = Origin();
  return JNI_TRUE;
}

void JNICALL popSpace(JNIEnv *, jclass) {
  if (g_spaces.empty()) return;
  flushBatch();
  g_org = g_spaces.back();
  g_spaces.pop_back();
  glPopMatrix();
}

jboolean JNICALL beginPanel(JNIEnv *, jclass, jdouble x, jdouble y, jdouble z, jfloat yaw, jfloat pitch,
                            jfloat scale, jboolean faceCamera) {
  if (!g_in3D || g_in2D || g_recording) return JNI_FALSE;
  enterPlane(x, y, z, yaw, pitch, scale, faceCamera == JNI_TRUE);
  g_in3D = false;
  g_in2D = g_inPanel = true;
  g_2dScale = g_cam.guiScale;
  glEnable(GL_TEXTURE_2D);
  return JNI_TRUE;
}

void JNICALL endPanel(JNIEnv *, jclass) {
  if (!g_inPanel) return;
  g_in2D = g_inPanel = false;
  g_in3D = true;
  glDisable(GL_TEXTURE_2D);
  glLineWidth(1.0f);
  glEnable(GL_LINE_SMOOTH);
  blend3D();
  glPopMatrix();
}

jboolean JNICALL beginItem3D(JNIEnv *, jclass, jdouble x, jdouble y, jdouble z, jfloat yaw, jfloat scale) {
  if (!g_in3D || g_recording) return JNI_FALSE;
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glPushMatrix();
  glTranslated(x - g_org.x, y - g_org.y, z - g_org.z);
  glRotatef(-yaw, 0, 1, 0);
  glScalef(scale, scale, scale);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDepthMask(GL_TRUE);
  if (!g_depthOn) glDepthRange(0.0, 0.01);
  if (glActiveTexture) {
    glActiveTexture(GL_TEXTURE0 + 1);
    glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);
  }
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_TEXTURE_2D);
  glEnable(0x803A);
  glColor4f(1, 1, 1, 1);
  return JNI_TRUE;
}


constexpr GLenum kDepth24 = 0x81A6, kDepthAttachment = 0x8D00, kClampToEdge = 0x812F;

GLuint g_depthTex = 0;
int g_depthW = 0, g_depthH = 0;
Framebuffer &g_mask = *new Framebuffer, &g_distance = *new Framebuffer;

bool copyDepth() {
  if (g_depthTried) return g_depthCopied;
  g_depthTried = true;
  if (!g_depthLive) return false;
  const int w = g_cam.vp[2], h = g_cam.vp[3];
  for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) {}
  glPushAttrib(GL_TEXTURE_BIT);
  if (!g_depthTex) glGenTextures(1, &g_depthTex);
  glBindTexture(GL_TEXTURE_2D, g_depthTex);
  if (g_depthW != w || g_depthH != h) {
    glTexImage2D(GL_TEXTURE_2D, 0, kDepth24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampToEdge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampToEdge);
    g_depthW = w;
    g_depthH = h;
  }
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g_cam.vp[0], g_cam.vp[1], w, h);
  glPopAttrib();
  const GLenum err = glGetError();
  g_depthCopied = err == GL_NO_ERROR;
  static bool reported = false;
  if (!g_depthCopied && !reported) {
    reported = true;
    Logger::error("[RenderAPI] the world's depth cannot be read here (GL error %u)", (unsigned)err);
  }
  return g_depthCopied;
}

const char *kMaskVert = R"glsl(
#version 120
varying vec2 uv;
void main() { uv = (gl_TextureMatrix[0] * gl_MultiTexCoord0).xy; gl_Position = ftransform(); }
)glsl";
const char *kMaskFrag = R"glsl(
#version 120
uniform sampler2D tex;
uniform sampler2D world;
uniform vec2 size;
uniform float visibleOnly;
varying vec2 uv;
void main() {
  if (texture2D(tex, uv).a < 0.1) discard;
  // 1 - depth is about near / distance: hidden when over 1% farther than the world
  // (the world contains this entity already, at the same distance)
  if (visibleOnly > 0.5 && (1.0 - gl_FragCoord.z) * 1.01 < 1.0 - texture2D(world, gl_FragCoord.xy / size).r) discard;
  gl_FragColor = vec4(1.0);
}
)glsl";
const char *kRowFrag = R"glsl(
#version 120
uniform sampler2D tex;
uniform vec2 texel;
uniform float width;
varying vec2 uv;
void main() {
  float best = 64.0;
  for (int i = -33; i <= 33; i++) {
    float d = abs(float(i));
    if (d <= width + 1.0 && d < best && texture2D(tex, uv + vec2(texel.x * float(i), 0.0)).r > 0.5) best = d;
  }
  gl_FragColor = vec4(best / 64.0);
}
)glsl";
const char *kOutlineFrag = R"glsl(
#version 120
uniform sampler2D tex;
uniform sampler2D mask;
uniform vec2 texel;
uniform float width;
uniform float soft;
uniform vec4 line;
uniform vec4 fill;
varying vec2 uv;
void main() {
  if (texture2D(mask, uv).r > 0.5) { gl_FragColor = fill; return; }
  float best = 1.0e6;
  for (int i = -33; i <= 33; i++) {
    float y = float(i);
    if (abs(y) > width + 1.0) continue;
    float x = floor(texture2D(tex, uv + vec2(0.0, texel.y * y)).r * 64.0 + 0.5);
    if (x < 63.5) best = min(best, x * x + y * y);
  }
  float d = sqrt(best);
  float a = soft > 0.5 ? pow(clamp(1.0 - d / (width + 1.0), 0.0, 1.0), 2.0) : clamp(width + 1.0 - d, 0.0, 1.0);
  if (a <= 0.0) discard;
  gl_FragColor = vec4(line.rgb, line.a * a);
}
)glsl";
const char *kTintVert = R"glsl(
#version 120
varying vec2 uv;
varying vec4 color;
void main() { uv = gl_MultiTexCoord0.xy; color = gl_Color; gl_Position = ftransform(); }
)glsl";
const char *kTintFrag = R"glsl(
#version 120
uniform sampler2D tex;
uniform vec4 tint;
varying vec2 uv;
varying vec4 color;
void main() {
  vec4 c = texture2D(tex, uv);
  if (c.a < 0.1) discard;
  gl_FragColor = c * vec4(color.rgb, 1.0) * tint;
}
)glsl";

struct Program {
  const char *vert, *frag;
  Shader shader;
  bool tried = false;
  Program(const char *v, const char *f) : vert(v), frag(f) {}
  bool ready() {
    if (!tried) {
      tried = true;
      if (!shader.compile(vert, frag)) Logger::error("[RenderAPI] a built-in shader failed to compile");
    }
    return shader.isCompiled() && glBindFramebuffer && glActiveTexture;
  }
};
Program &g_maskProgram = *new Program(kMaskVert, kMaskFrag), &g_rowProgram = *new Program(kBlurVert, kRowFrag),
        &g_outlineProgram = *new Program(kBlurVert, kOutlineFrag), &g_tintProgram = *new Program(kTintVert, kTintFrag);

void uniformColor(Shader &sh, const char *name, int c) {
  sh.setUniform4f(name, ((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f, alphaOf(c));
}

struct EntityPass {
  bool active = false;
  GLint fbo = 0, program = 0;
  int x = 0, y = 0, w = 0, h = 0;
} g_entity;

bool screenArea(const double *box, int pad) {
  float pm[16];
  mul(g_cam.proj, g_cam.mv, pm);
  const int W = g_cam.vp[2], H = g_cam.vp[3];
  double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
  bool front = false, behind = false;
  for (int i = 0; i < 8; ++i) {
    const double x = box[(i & 1) ? 3 : 0] - g_cam.x, y = box[(i & 2) ? 4 : 1] - g_cam.y, z = box[(i & 4) ? 5 : 2] - g_cam.z;
    const double cw = pm[3] * x + pm[7] * y + pm[11] * z + pm[15];
    if (cw <= 0.05) {
      behind = true;
      continue;
    }
    front = true;
    const double sx = ((pm[0] * x + pm[4] * y + pm[8] * z + pm[12]) / cw * 0.5 + 0.5) * W;
    const double sy = ((pm[1] * x + pm[5] * y + pm[9] * z + pm[13]) / cw * 0.5 + 0.5) * H;
    x0 = (std::min)(x0, sx); x1 = (std::max)(x1, sx);
    y0 = (std::min)(y0, sy); y1 = (std::max)(y1, sy);
  }
  if (!front) return false;
  if (behind) {
    x0 = y0 = 0;
    x1 = W;
    y1 = H;
  }
  const double l = (std::max)(0.0, std::floor(x0) - pad), b = (std::max)(0.0, std::floor(y0) - pad);
  const double rr = (std::min)((double)W, std::ceil(x1) + pad), t = (std::min)((double)H, std::ceil(y1) + pad);
  if (rr <= l || t <= b) return false;
  g_entity.x = (int)l;
  g_entity.y = (int)b;
  g_entity.w = (int)(rr - l);
  g_entity.h = (int)(t - b);
  return true;
}

jboolean JNICALL beginEntity(JNIEnv *env, jclass, jdoubleArray jbox, jboolean visibleOnly, jint pad) {
  if (!g_in3D || g_recording || g_entity.active || !g_cam.valid || !jbox || env->GetArrayLength(jbox) < 6) return JNI_FALSE;
  double box[6];
  env->GetDoubleArrayRegion(jbox, 0, 6, box);
  if (!screenArea(box, pad)) return JNI_FALSE;
  if (!g_maskProgram.ready() || !g_rowProgram.ready() || !g_outlineProgram.ready()) return JNI_FALSE;
  if (visibleOnly && !copyDepth()) return JNI_FALSE;
  const int W = g_cam.vp[2], H = g_cam.vp[3];
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g_entity.fbo);
  glGetIntegerv(GL_CURRENT_PROGRAM, &g_entity.program);
  g_mask.resize(W, H);
  g_distance.resize(W, H);
  if (!g_mask.isInitialized() || !g_distance.isInitialized()) {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_entity.fbo);
    glPopAttrib();
    return JNI_FALSE;
  }
  g_entity.active = true;
  g_mask.bind();
  glViewport(0, 0, W, H);
  glEnable(GL_SCISSOR_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glScissor(g_entity.x - 34, g_entity.y, g_entity.w + 68, g_entity.h);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  glScissor(g_entity.x, g_entity.y, g_entity.w, g_entity.h);
  glMatrixMode(GL_PROJECTION);
  glLoadMatrixf(g_cam.proj);
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  glLoadMatrixf(g_cam.mv);
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_TEXTURE_2D);
  glActiveTexture(GL_TEXTURE0 + 7);
  glBindTexture(GL_TEXTURE_2D, visibleOnly ? g_depthTex : 0);
  glActiveTexture(GL_TEXTURE0);
  Shader &sh = g_maskProgram.shader;
  sh.use();
  sh.setUniform1i("tex", 0);
  sh.setUniform1i("world", 7);
  sh.setUniform2f("size", (float)W, (float)H);
  sh.setUniform1f("visibleOnly", visibleOnly ? 1.0f : 0.0f);
  return JNI_TRUE;
}

void JNICALL endEntity(JNIEnv *, jclass, jfloat width, jboolean soft, jint lineColor, jint fillColor) {
  if (!g_entity.active) return;
  g_entity.active = false;
  const int W = g_cam.vp[2], H = g_cam.vp[3];
  const float r = (std::max)(0.0f, (std::min)(32.0f, width));
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, 1, 0, 1, -1, 1);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glActiveTexture(GL_TEXTURE0);
  glMatrixMode(GL_TEXTURE);
  glLoadIdentity();
  glMatrixMode(GL_MODELVIEW);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_ALPHA_TEST);
  glDisable(GL_BLEND);
  glDepthMask(GL_FALSE);
  glColor4f(1, 1, 1, 1);

  g_distance.bind();
  glScissor(g_entity.x, g_entity.y - 34, g_entity.w, g_entity.h + 68);
  glClearColor(1, 1, 1, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glScissor(g_entity.x, g_entity.y, g_entity.w, g_entity.h);
  glBindTexture(GL_TEXTURE_2D, g_mask.getTexture());
  Shader &row = g_rowProgram.shader;
  row.use();
  row.setUniform1i("tex", 0);
  row.setUniform2f("texel", 1.0f / W, 1.0f / H);
  row.setUniform1f("width", r);
  quadUV(0, 0, 1, 1, 0, 0, 1, 1);

  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_entity.fbo);
  const int ox = g_glow3D ? 0 : g_cam.vp[0], oy = g_glow3D ? 0 : g_cam.vp[1];
  glViewport(ox, oy, W, H);
  glScissor(ox + g_entity.x, oy + g_entity.y, g_entity.w, g_entity.h);
  glEnable(GL_BLEND);
  blend3D();
  glBindTexture(GL_TEXTURE_2D, g_distance.getTexture());
  glActiveTexture(GL_TEXTURE0 + 7);
  glBindTexture(GL_TEXTURE_2D, g_mask.getTexture());
  glActiveTexture(GL_TEXTURE0);
  Shader &out = g_outlineProgram.shader;
  out.use();
  out.setUniform1i("tex", 0);
  out.setUniform1i("mask", 7);
  out.setUniform2f("texel", 1.0f / W, 1.0f / H);
  out.setUniform1f("width", r);
  out.setUniform1f("soft", soft ? 1.0f : 0.0f);
  uniformColor(out, "line", r > 0 ? lineColor : 0);
  uniformColor(out, "fill", fillColor);
  quadUV(0, 0, 1, 1, 0, 0, 1, 1);

  glUseProgram((GLuint)g_entity.program);
  loadProjection3D();
  glPopMatrix();
  glPopAttrib();
}

GLint g_glowFbo = 0;

jboolean JNICALL beginGlow3D(JNIEnv *, jclass) {
  if (!g_in3D || g_recording || g_glow3D || g_bloomActive || g_entity.active || !blurReady()) return JNI_FALSE;
  const bool depth = copyDepth();
  const int W = g_cam.vp[2], H = g_cam.vp[3];
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g_glowFbo);
  g_bloom.resize(W, H);
  if (!g_bloom.isInitialized()) {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_glowFbo);
    glPopAttrib();
    return JNI_FALSE;
  }
  g_bloom.bind();
  glFramebufferTexture2D(GL_FRAMEBUFFER, kDepthAttachment, GL_TEXTURE_2D, depth ? g_depthTex : 0, 0);
  glViewport(0, 0, W, H);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  g_glow3D = true;
  blend3D();
  return JNI_TRUE;
}

void JNICALL endGlow3D(JNIEnv *, jclass, jint radius, jfloat strength) {
  if (!g_glow3D) return;
  g_glow3D = false;
  GLint program = 0;
  glGetIntegerv(GL_CURRENT_PROGRAM, &program);
  glFramebufferTexture2D(GL_FRAMEBUFFER, kDepthAttachment, GL_TEXTURE_2D, 0, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_glowFbo);
  glViewport(g_cam.vp[0], g_cam.vp[1], g_cam.vp[2], g_cam.vp[3]);
  glUseProgram(0);
  glDisable(GL_DEPTH_TEST);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, 1, 1, 0, -1, 1);
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  glLoadIdentity();
  drawBloom(1, 1, g_cam.vp[2], g_cam.vp[3], radius, strength);
  glPopMatrix();
  loadProjection3D();
  glUseProgram((GLuint)program);
  glPopAttrib();
  blend3D();
}

jboolean JNICALL beginSolid(JNIEnv *, jclass) {
  if (!g_in3D || g_recording || g_solid) return JNI_FALSE;
  g_solid = true;
  glPushAttrib(GL_DEPTH_BUFFER_BIT | GL_VIEWPORT_BIT);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDepthMask(GL_TRUE);
  if (!g_depthOn) glDepthRange(0.0, 0.01);
  return JNI_TRUE;
}

void JNICALL endSolid(JNIEnv *, jclass) {
  if (!g_solid) return;
  g_solid = false;
  glPopAttrib();
}

GLint g_blockProgram = 0;
bool g_inBlock = false;

jboolean JNICALL beginBlock3D(JNIEnv *, jclass, jdouble x, jdouble y, jdouble z, jint tint) {
  if (!g_in3D || g_recording || g_inBlock || !g_tintProgram.ready()) return JNI_FALSE;
  g_inBlock = true;
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glPushMatrix();
  glTranslated(x - g_org.x, y - g_org.y, z - g_org.z);
  glRotatef(-90, 0, 1, 0);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDepthMask(GL_TRUE);
  if (!g_depthOn) glDepthRange(0.0, 0.01);
  glEnable(GL_CULL_FACE);
  glCullFace(GL_BACK);
  glEnable(GL_TEXTURE_2D);
  glGetIntegerv(GL_CURRENT_PROGRAM, &g_blockProgram);
  Shader &sh = g_tintProgram.shader;
  sh.use();
  sh.setUniform1i("tex", 0);
  uniformColor(sh, "tint", tint);
  return JNI_TRUE;
}

void JNICALL endBlock3D(JNIEnv *, jclass) {
  if (!g_inBlock) return;
  g_inBlock = false;
  glUseProgram((GLuint)g_blockProgram);
  glPopMatrix();
  glPopAttrib();
}

std::vector<Origin> g_savedSpaces;
Origin g_savedOrg;

jint JNICALL listBegin(JNIEnv *, jclass) {
  if (!g_in3D || g_recording) return 0;
  const GLuint id = glGenLists(1);
  if (!id) return 0;
  glNewList(id, GL_COMPILE);
  g_recording = true;
  g_savedOrg = g_org;
  g_savedSpaces.swap(g_spaces);
  g_spaces.clear();
  g_org = Origin();
  return (jint)id;
}

void JNICALL listEnd(JNIEnv *env, jclass cls) {
  if (!g_recording) return;
  while (!g_spaces.empty()) popSpace(env, cls);
  flushBatch();
  glEndList();
  g_recording = false;
  g_org = g_savedOrg;
  g_spaces.swap(g_savedSpaces);
  g_savedSpaces.clear();
}

void JNICALL listDraw(JNIEnv *, jclass, jint id) {
  if (!g_in3D || g_recording || id <= 0) return;
  glCallList((GLuint)id);
  glLineWidth(1.0f);
}

void JNICALL listDelete(JNIEnv *, jclass, jint id) {
  if (id > 0 && !g_recording) glDeleteLists((GLuint)id, 1);
}

GLuint compilePart(JNIEnv *env, GLenum type, jstring js, std::string &error) {
  const std::string src = toStd(env, js);
  const char *p = src.c_str();
  const GLuint id = glCreateShader(type);
  glShaderSource(id, 1, &p, nullptr);
  glCompileShader(id);
  GLint ok = 0;
  glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
  if (ok) return id;
  char log[4096] = {0};
  GLsizei n = 0;
  glGetShaderInfoLog(id, sizeof(log) - 1, &n, log);
  error = std::string(type == GL_VERTEX_SHADER ? "vertex shader: " : "fragment shader: ") + log;
  glDeleteShader(id);
  return 0;
}

jint JNICALL shaderCompile(JNIEnv *env, jclass, jstring vert, jstring frag, jobjectArray jerror) {
  std::string error;
  GLuint program = 0;
  if (!glCreateProgram || !glCreateShader || !glUseProgram) {
    error = "this computer's OpenGL has no shaders";
  } else if (vert && frag) {
    const GLuint v = compilePart(env, GL_VERTEX_SHADER, vert, error);
    const GLuint f = v ? compilePart(env, GL_FRAGMENT_SHADER, frag, error) : 0;
    if (v && f) {
      program = glCreateProgram();
      glAttachShader(program, v);
      glAttachShader(program, f);
      glLinkProgram(program);
      GLint ok = 0;
      glGetProgramiv(program, GL_LINK_STATUS, &ok);
      if (!ok) {
        char log[4096] = {0};
        GLsizei n = 0;
        glGetProgramInfoLog(program, sizeof(log) - 1, &n, log);
        error = std::string("link: ") + log;
        glDeleteProgram(program);
        program = 0;
      }
    }
    if (v) glDeleteShader(v);
    if (f) glDeleteShader(f);
  }
  if (!program && jerror && env->GetArrayLength(jerror) > 0) {
    for (char &ch : error)
      if ((unsigned char)ch > 126) ch = '?';
    env->SetObjectArrayElement(jerror, 0, env->NewStringUTF(error.c_str()));
  }
  return (jint)program;
}

jint JNICALL shaderBegin(JNIEnv *, jclass, jint id) {
  if ((!g_in3D && !g_in2D) || g_recording || g_entity.active || id <= 0 || !glActiveTexture) return -1;
  GLint prev = 0;
  glGetIntegerv(GL_CURRENT_PROGRAM, &prev);
  glUseProgram((GLuint)id);
  const GLint tex = glGetUniformLocation((GLuint)id, "tex");
  if (tex >= 0) glUniform1i(tex, 0);
  const GLint res = glGetUniformLocation((GLuint)id, "resolution");
  if (res >= 0) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    glUniform2f(res, (float)vp[2], (float)vp[3]);
  }
  const GLint depth = glGetUniformLocation((GLuint)id, "depth");
  if (depth >= 0) {
    const bool have = g_in3D && copyDepth();
    glActiveTexture(GL_TEXTURE0 + 7);
    glBindTexture(GL_TEXTURE_2D, have ? g_depthTex : 0);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(depth, 7);
  }
  return prev;
}

void JNICALL shaderEnd(JNIEnv *, jclass, jint previous) {
  if (glUseProgram && previous >= 0) glUseProgram((GLuint)previous);
}

void JNICALL shaderUniform(JNIEnv *env, jclass, jint id, jstring name, jfloatArray jv) {
  if (id <= 0 || !name || !jv || !glGetUniformLocation) return;
  float v[4] = {0};
  const jsize n = (std::min)((jsize)4, env->GetArrayLength(jv));
  env->GetFloatArrayRegion(jv, 0, n, v);
  const GLint loc = glGetUniformLocation((GLuint)id, toStd(env, name).c_str());
  if (loc < 0) return;
  if (n == 1) glUniform1f(loc, v[0]);
  else if (n == 2) glUniform2f(loc, v[0], v[1]);
  else if (n == 3) glUniform3f(loc, v[0], v[1], v[2]);
  else if (n == 4) glUniform4f(loc, v[0], v[1], v[2], v[3]);
}

void JNICALL shaderTexture(JNIEnv *env, jclass, jint id, jstring name, jint unit, jint texture) {
  if (id <= 0 || !name || unit < 2 || unit > 6 || !glActiveTexture) return;
  const GLint loc = glGetUniformLocation((GLuint)id, toStd(env, name).c_str());
  if (loc < 0) return;
  glActiveTexture(GL_TEXTURE0 + unit);
  glBindTexture(GL_TEXTURE_2D, (GLuint)texture);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(loc, unit);
}

void JNICALL shaderDelete(JNIEnv *, jclass, jint id) {
  if (id > 0 && glDeleteProgram) glDeleteProgram((GLuint)id);
}

void JNICALL cameraAxes(JNIEnv *env, jclass, jfloatArray out) {
  if (!out || env->GetArrayLength(out) < 6) return;
  const float *m = g_cam.mv;
  const float v[6] = {m[0], m[4], m[8], m[1], m[5], m[9]};
  env->SetFloatArrayRegion(out, 0, 6, v);
}

void JNICALL reset3D(JNIEnv *env, jclass cls) {
  if (g_inPanel) endPanel(env, cls);
  if (!g_in3D) return;
  listEnd(env, cls);
  endEntity(env, cls, 0, JNI_FALSE, 0, 0);
  endBlock3D(env, cls);
  endSolid(env, cls);
  endGlow3D(env, cls, 0, 0);
  while (!g_spaces.empty()) popSpace(env, cls);
  depth3D(env, cls, JNI_FALSE);
  if (g_additive) additive3D(env, cls, JNI_FALSE);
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
      {(char *)"mesh3D", (char *)"(I[D[IIFI[F)V", (void *)mesh3D},
      {(char *)"depth3D", (char *)"(Z)V", (void *)depth3D},
      {(char *)"additive3D", (char *)"(Z)V", (void *)additive3D},
      {(char *)"pushSpace", (char *)"(DDDFFF)Z", (void *)pushSpace},
      {(char *)"popSpace", (char *)"()V", (void *)popSpace},
      {(char *)"beginPanel", (char *)"(DDDFFFZ)Z", (void *)beginPanel},
      {(char *)"endPanel", (char *)"()V", (void *)endPanel},
      {(char *)"beginItem3D", (char *)"(DDDFF)Z", (void *)beginItem3D},
      {(char *)"pushElement", (char *)"(FFF)Z", (void *)pushElement},
      {(char *)"popElement", (char *)"()V", (void *)popElement},
      {(char *)"beginEntity", (char *)"([DZI)Z", (void *)beginEntity},
      {(char *)"endEntity", (char *)"(FZII)V", (void *)endEntity},
      {(char *)"beginGlow3D", (char *)"()Z", (void *)beginGlow3D},
      {(char *)"endGlow3D", (char *)"(IF)V", (void *)endGlow3D},
      {(char *)"beginSolid", (char *)"()Z", (void *)beginSolid},
      {(char *)"endSolid", (char *)"()V", (void *)endSolid},
      {(char *)"beginBlock3D", (char *)"(DDDI)Z", (void *)beginBlock3D},
      {(char *)"endBlock3D", (char *)"()V", (void *)endBlock3D},
      {(char *)"listBegin", (char *)"()I", (void *)listBegin},
      {(char *)"listEnd", (char *)"()V", (void *)listEnd},
      {(char *)"listDraw", (char *)"(I)V", (void *)listDraw},
      {(char *)"listDelete", (char *)"(I)V", (void *)listDelete},
      {(char *)"shaderCompile", (char *)"(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;)I", (void *)shaderCompile},
      {(char *)"shaderBegin", (char *)"(I)I", (void *)shaderBegin},
      {(char *)"shaderEnd", (char *)"(I)V", (void *)shaderEnd},
      {(char *)"shaderUniform", (char *)"(ILjava/lang/String;[F)V", (void *)shaderUniform},
      {(char *)"shaderTexture", (char *)"(ILjava/lang/String;II)V", (void *)shaderTexture},
      {(char *)"shaderDelete", (char *)"(I)V", (void *)shaderDelete},
      {(char *)"cameraAxes", (char *)"([F)V", (void *)cameraAxes},
      {(char *)"reset3D", (char *)"()V", (void *)reset3D},
      {(char *)"project", (char *)"(DDD)[F", (void *)project},
      {(char *)"unproject", (char *)"(FFF)[D", (void *)unproject},
  };
  PluginLoader::registerNativesSafe(env, cls, methods, (int)(sizeof(methods) / sizeof(methods[0])),
                                    "NativeRender");
}
}  // namespace RenderAPIBridge
