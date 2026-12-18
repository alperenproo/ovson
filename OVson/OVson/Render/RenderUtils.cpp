#include "RenderUtils.h"
#include <vector>

namespace RenderUtils {
float g_animAlpha = 1.0f;

void drawRect(float x, float y, float w, float h, DWORD color,
              float alphaOverride) {
  glDisable(GL_TEXTURE_2D);
  float r = ((color >> 16) & 0xFF) / 255.0f;
  float g = ((color >> 8) & 0xFF) / 255.0f;
  float b = (color & 0xFF) / 255.0f;
  float a = ((color >> 24) & 0xFF) / 255.0f;
  float finalAlpha =
      (alphaOverride >= 0.0f) ? alphaOverride : (a * g_animAlpha);

  glColor4f(r, g, b, finalAlpha);
  glBegin(GL_QUADS);
  glVertex2f(x, y);
  glVertex2f(x + w, y);
  glVertex2f(x + w, y + h);
  glVertex2f(x, y + h);
  glEnd();
  glEnable(GL_TEXTURE_2D);
}

void drawGradientRect(float x, float y, float w, float h, DWORD col1,
                      DWORD col2, float alphaShift) {
  glDisable(GL_TEXTURE_2D);
  float r1 = ((col1 >> 16) & 0xFF) / 255.0f;
  float g1 = ((col1 >> 8) & 0xFF) / 255.0f;
  float b1 = (col1 & 0xFF) / 255.0f;
  float a1 = ((col1 >> 24) & 0xFF) / 255.0f;

  float r2 = ((col2 >> 16) & 0xFF) / 255.0f;
  float g2 = ((col2 >> 8) & 0xFF) / 255.0f;
  float b2 = (col2 & 0xFF) / 255.0f;
  float a2 = ((col2 >> 24) & 0xFF) / 255.0f;

  glBegin(GL_QUADS);
  glColor4f(r1, g1, b1, a1 * g_animAlpha * alphaShift);
  glVertex2f(x, y);
  glVertex2f(x + w, y);
  glColor4f(r2, g2, b2, a2 * g_animAlpha * alphaShift);
  glVertex2f(x + w, y + h);
  glVertex2f(x, y + h);
  glEnd();
  glEnable(GL_TEXTURE_2D);
}

void drawCircleSector(float x, float y, float radius, float startAngle,
                      float endAngle, int segments) {
  glBegin(GL_TRIANGLE_FAN);
  glVertex2f(x, y);
  for (int i = 0; i <= segments; i++) {
    float angle =
        startAngle + (endAngle - startAngle) * (float)i / (float)segments;
    glVertex2f(x + cosf(angle) * radius, y + sinf(angle) * radius);
  }
  glEnd();
}

void drawCircle(float x, float y, float radius, DWORD color, float alphaShift) {
  glDisable(GL_TEXTURE_2D);
  float r = ((color >> 16) & 0xFF) / 255.0f;
  float g = ((color >> 8) & 0xFF) / 255.0f;
  float b = (color & 0xFF) / 255.0f;
  float a = ((color >> 24) & 0xFF) / 255.0f;
  glColor4f(r, g, b, a * g_animAlpha * alphaShift);
  drawCircleSector(x, y, radius, 0, 3.14159265f * 2.0f, 20);
  glEnable(GL_TEXTURE_2D);
}

static void glowContour(float x, float y, float w, float h, float r, float d,
                        int seg, float *out) {
  const float PI = 3.1415926535f;
  const float rr = r + d;
  const float cx[4] = {x + r, x + w - r, x + w - r, x + r};
  const float cy[4] = {y + r, y + r, y + h - r, y + h - r};
  const float start[4] = {PI, PI * 1.5f, 0.0f, PI * 0.5f};
  int n = 0;
  for (int c = 0; c < 4; ++c)
    for (int s = 0; s <= seg; ++s) {
      const float a = start[c] + (PI * 0.5f) * (float)s / (float)seg;
      out[n++] = cx[c] + cosf(a) * rr;
      out[n++] = cy[c] + sinf(a) * rr;
    }
}

void drawGlow(float x, float y, float w, float h, float radius, DWORD color,
              float intensity) {
  if (intensity <= 0.0f || w <= 0.0f || h <= 0.0f)
    return;
  const float spread = 26.0f;
  const int rings = 20;
  const int seg = 12;
  const int pts = 4 * (seg + 1);
  float r = radius;
  if (r < 0.0f) r = 0.0f;
  if (r > w * 0.5f) r = w * 0.5f;
  if (r > h * 0.5f) r = h * 0.5f;

  const float cr = ((color >> 16) & 0xFF) / 255.0f;
  const float cg = ((color >> 8) & 0xFF) / 255.0f;
  const float cb = (color & 0xFF) / 255.0f;
  const float peak = intensity * 0.95f;
  auto ringAlpha = [&](int k) {
    const float t = (float)k / (float)rings;
    const float s = t * t * (3.0f - 2.0f * t);
    const float f = 1.0f - s;
    return peak * f * f * 0.85f + peak * f * 0.15f * (1.0f - t);
  };

  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE);
  GLint prevShade = GL_SMOOTH;
  glGetIntegerv(GL_SHADE_MODEL, &prevShade);
  glShadeModel(GL_SMOOTH);

  static float inner[4 * 13 * 2], outer[4 * 13 * 2];
  glowContour(x, y, w, h, r, 0.0f, seg, inner);
  glBegin(GL_TRIANGLE_FAN);
  glColor4f(cr, cg, cb, peak);
  glVertex2f(x + w * 0.5f, y + h * 0.5f);
  for (int i = 0; i <= pts; ++i) {
    const int j = (i % pts) * 2;
    glVertex2f(inner[j], inner[j + 1]);
  }
  glEnd();
  for (int k = 0; k < rings; ++k) {
    const float d0 = spread * (float)k / (float)rings;
    const float d1 = spread * (float)(k + 1) / (float)rings;
    glowContour(x, y, w, h, r, d0, seg, inner);
    glowContour(x, y, w, h, r, d1, seg, outer);
    const float a0 = ringAlpha(k), a1 = ringAlpha(k + 1);
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i <= pts; ++i) {
      const int j = (i % pts) * 2;
      glColor4f(cr, cg, cb, a0);
      glVertex2f(inner[j], inner[j + 1]);
      glColor4f(cr, cg, cb, a1);
      glVertex2f(outer[j], outer[j + 1]);
    }
    glEnd();
  }

  glShadeModel((GLenum)prevShade);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_TEXTURE_2D);
}

void drawRadialGlow(float cx, float cy, float radius, DWORD color,
                    float centerAlpha, bool additive) {
  if (centerAlpha <= 0.0f || radius <= 0.0f)
    return;
  float r = ((color >> 16) & 0xFF) / 255.0f;
  float g = ((color >> 8) & 0xFF) / 255.0f;
  float b = (color & 0xFF) / 255.0f;
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  if (additive) {
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
  } else {
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  }
  GLint prevShade = GL_SMOOTH;
  glGetIntegerv(GL_SHADE_MODEL, &prevShade);
  glShadeModel(GL_SMOOTH);
  glBegin(GL_TRIANGLE_FAN);
  glColor4f(r, g, b, centerAlpha);
  glVertex2f(cx, cy);
  glColor4f(r, g, b, 0.0f);  // transparent rim
  for (int i = 0; i <= 48; ++i) {
    float an = (float)i * 6.2831853f / 48.0f;
    glVertex2f(cx + cosf(an) * radius, cy + sinf(an) * radius);
  }
  glEnd();
  glShadeModel((GLenum)prevShade);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);  // restore
  glEnable(GL_TEXTURE_2D);
}

void drawRoundedRect(float x, float y, float w, float h, float radius,
                     DWORD color, float alphaOverride) {
  glDisable(GL_TEXTURE_2D);
  float r = ((color >> 16) & 0xFF) / 255.0f;
  float g = ((color >> 8) & 0xFF) / 255.0f;
  float b = (color & 0xFF) / 255.0f;
  float a = ((color >> 24) & 0xFF) / 255.0f;
  float finalAlpha =
      (alphaOverride >= 0.0f) ? alphaOverride : (a * g_animAlpha);

  glColor4f(r, g, b, finalAlpha);

  glBegin(GL_QUADS);
  glVertex2f(x + radius, y);
  glVertex2f(x + w - radius, y);
  glVertex2f(x + w - radius, y + h);
  glVertex2f(x + radius, y + h);
  glVertex2f(x, y + radius);
  glVertex2f(x + radius, y + radius);
  glVertex2f(x + radius, y + h - radius);
  glVertex2f(x, y + h - radius);
  glVertex2f(x + w - radius, y + radius);
  glVertex2f(x + w, y + radius);
  glVertex2f(x + w, y + h - radius);
  glVertex2f(x + w - radius, y + h - radius);
  glEnd();

  int segs = 10;
  const float PI = 3.1415926535f;
  drawCircleSector(x + radius, y + radius, radius, PI, PI * 1.5f, segs);
  drawCircleSector(x + w - radius, y + radius, radius, PI * 1.5f, PI * 2.0f,
                   segs);
  drawCircleSector(x + w - radius, y + h - radius, radius, 0.0f, PI * 0.5f,
                   segs);
  drawCircleSector(x + radius, y + h - radius, radius, PI * 0.5f, PI, segs);
  glEnable(GL_TEXTURE_2D);
}

void drawOutline(float x, float y, float w, float h, float thickness,
                 DWORD color, float alphaOverride) {
  glDisable(GL_TEXTURE_2D);
  float r = ((color >> 16) & 0xFF) / 255.0f;
  float g = ((color >> 8) & 0xFF) / 255.0f;
  float b = (color & 0xFF) / 255.0f;
  float a = ((color >> 24) & 0xFF) / 255.0f;
  float finalAlpha =
      (alphaOverride >= 0.0f) ? alphaOverride : (a * g_animAlpha);

  glColor4f(r, g, b, finalAlpha);
  glLineWidth(thickness);
  glBegin(GL_LINE_LOOP);
  glVertex2f(x, y);
  glVertex2f(x + w, y);
  glVertex2f(x + w, y + h);
  glVertex2f(x, y + h);
  glEnd();
  glEnable(GL_TEXTURE_2D);
}

void drawRoundedOutline(float x, float y, float w, float h, float radius,
                        float thickness, DWORD color, float alphaOverride) {
  glDisable(GL_TEXTURE_2D);
  float r = ((color >> 16) & 0xFF) / 255.0f;
  float g = ((color >> 8) & 0xFF) / 255.0f;
  float b = (color & 0xFF) / 255.0f;
  float a = ((color >> 24) & 0xFF) / 255.0f;
  float finalAlpha =
      (alphaOverride >= 0.0f) ? alphaOverride : (a * g_animAlpha);

  glColor4f(r, g, b, finalAlpha);
  glLineWidth(thickness);

  int segs = 10;
  const float PI = 3.1415926535f;

  glBegin(GL_LINE_STRIP);
  for (int i = 0; i <= segs; ++i) {
    float ang = PI + (PI * 0.5f) * (float)i / segs;
    glVertex2f(x + radius + cosf(ang) * radius,
               y + radius + sinf(ang) * radius);
  }
  for (int i = 0; i <= segs; ++i) {
    float ang = PI * 1.5f + (PI * 0.5f) * (float)i / segs;
    glVertex2f(x + w - radius + cosf(ang) * radius,
               y + radius + sinf(ang) * radius);
  }
  for (int i = 0; i <= segs; ++i) {
    float ang = 0.0f + (PI * 0.5f) * (float)i / segs;
    glVertex2f(x + w - radius + cosf(ang) * radius,
               y + h - radius + sinf(ang) * radius);
  }
  for (int i = 0; i <= segs; ++i) {
    float ang = PI * 0.5f + (PI * 0.5f) * (float)i / segs;
    glVertex2f(x + radius + cosf(ang) * radius,
               y + h - radius + sinf(ang) * radius);
  }
  glVertex2f(x + radius + cosf(PI) * radius, y + radius + sinf(PI) * radius);
  glEnd();
  glEnable(GL_TEXTURE_2D);
}

DWORD lerpColor(DWORD c1, DWORD c2, float t) {
  uint8_t a1 = (c1 >> 24) & 0xFF, a2 = (c2 >> 24) & 0xFF;
  uint8_t r1 = (c1 >> 16) & 0xFF, r2 = (c2 >> 16) & 0xFF;
  uint8_t g1 = (c1 >> 8) & 0xFF, g2 = (c2 >> 8) & 0xFF;
  uint8_t b1 = c1 & 0xFF, b2 = c2 & 0xFF;

  return (DWORD)(((uint8_t)(a1 + (a2 - a1) * t) << 24) |
                 ((uint8_t)(r1 + (r2 - r1) * t) << 16) |
                 ((uint8_t)(g1 + (g2 - g1) * t) << 8) |
                 (uint8_t)(b1 + (b2 - b1) * t));
}
void drawSoftShadow(float x, float y, float w, float h, float radius,
                    float spread, float alpha) {
  if (alpha <= 0.0f || w <= 0.0f || h <= 0.0f || spread <= 0.0f)
    return;
  const int rings = 12;
  const int seg = 8;
  const int pts = 4 * (seg + 1);
  float r = radius;
  if (r < 0.0f) r = 0.0f;
  if (r > w * 0.5f) r = w * 0.5f;
  if (r > h * 0.5f) r = h * 0.5f;
  auto ringAlpha = [&](int k) {
    const float t = (float)k / (float)rings;
    const float s = t * t * (3.0f - 2.0f * t);
    const float f = 1.0f - s;
    return alpha * f * f;
  };
  GLint prevShade = GL_SMOOTH;
  glGetIntegerv(GL_SHADE_MODEL, &prevShade);
  glShadeModel(GL_SMOOTH);
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  static float inner[4 * 9 * 2], outer[4 * 9 * 2];
  glowContour(x, y, w, h, r, 0.0f, seg, inner);
  glBegin(GL_TRIANGLE_FAN);
  glColor4f(0.0f, 0.0f, 0.0f, alpha);
  glVertex2f(x + w * 0.5f, y + h * 0.5f);
  for (int i = 0; i <= pts; ++i) {
    const int j = (i % pts) * 2;
    glVertex2f(inner[j], inner[j + 1]);
  }
  glEnd();
  for (int k = 0; k < rings; ++k) {
    glowContour(x, y, w, h, r, spread * (float)k / (float)rings, seg, inner);
    glowContour(x, y, w, h, r, spread * (float)(k + 1) / (float)rings, seg, outer);
    const float a0 = ringAlpha(k), a1 = ringAlpha(k + 1);
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i <= pts; ++i) {
      const int j = (i % pts) * 2;
      glColor4f(0.0f, 0.0f, 0.0f, a0);
      glVertex2f(inner[j], inner[j + 1]);
      glColor4f(0.0f, 0.0f, 0.0f, a1);
      glVertex2f(outer[j], outer[j + 1]);
    }
    glEnd();
  }
  glShadeModel((GLenum)prevShade);
  glEnable(GL_TEXTURE_2D);
}

void drawTexturedRoundedRect(float x, float y, float w, float h, float radius,
                             float alpha) {
  if (w <= 0.0f || h <= 0.0f) return;
  const int seg = 10;
  const int pts = 4 * (seg + 1);
  float r = radius;
  if (r < 0.0f) r = 0.0f;
  if (r > w * 0.5f) r = w * 0.5f;
  if (r > h * 0.5f) r = h * 0.5f;
  static float c[4 * 11 * 2];
  glowContour(x, y, w, h, r, 0.0f, seg, c);
  glEnable(GL_TEXTURE_2D);
  glColor4f(1.0f, 1.0f, 1.0f, alpha);
  auto v = [&](float px, float py) {
    glTexCoord2f((px - x) / w, (py - y) / h);
    glVertex2f(px, py);
  };
  glBegin(GL_TRIANGLE_FAN);
  v(x + w * 0.5f, y + h * 0.5f);
  for (int i = 0; i <= pts; ++i) v(c[(i % pts) * 2], c[(i % pts) * 2 + 1]);
  glEnd();
  glEnable(GL_LINE_SMOOTH);
  glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
  glLineWidth(1.0f);
  glBegin(GL_LINE_LOOP);
  for (int i = 0; i < pts; ++i) v(c[i * 2], c[i * 2 + 1]);
  glEnd();
  glDisable(GL_LINE_SMOOTH);
}

void uploadMipmappedRGBA(const unsigned char *src, int w, int h) {
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, src);

  std::vector<float> cur((size_t)w * h * 4);
  for (size_t i = 0; i < (size_t)w * h; ++i) {
    const float a = src[i * 4 + 3] / 255.0f;
    cur[i * 4 + 0] = src[i * 4 + 0] / 255.0f * a;
    cur[i * 4 + 1] = src[i * 4 + 1] / 255.0f * a;
    cur[i * 4 + 2] = src[i * 4 + 2] / 255.0f * a;
    cur[i * 4 + 3] = a;
  }
  int level = 0, cw = w, chh = h;
  std::vector<float> next;
  std::vector<unsigned char> out;
  while (cw > 1 || chh > 1) {
    const int nw = cw / 2 > 1 ? cw / 2 : 1, nh = chh / 2 > 1 ? chh / 2 : 1;
    next.assign((size_t)nw * nh * 4, 0.0f);
    for (int yy = 0; yy < nh; ++yy)
      for (int xx = 0; xx < nw; ++xx) {
        const int x0 = xx * cw / nw;
        const int x1 = (xx + 1) * cw / nw > x0 + 1 ? (xx + 1) * cw / nw : x0 + 1;
        const int y0 = yy * chh / nh;
        const int y1 = (yy + 1) * chh / nh > y0 + 1 ? (yy + 1) * chh / nh : y0 + 1;
        float acc[4] = {0, 0, 0, 0};
        for (int sy = y0; sy < y1; ++sy)
          for (int sx = x0; sx < x1; ++sx)
            for (int ch = 0; ch < 4; ++ch)
              acc[ch] += cur[((size_t)sy * cw + sx) * 4 + ch];
        const float inv = 1.0f / (float)((x1 - x0) * (y1 - y0));
        for (int ch = 0; ch < 4; ++ch)
          next[((size_t)yy * nw + xx) * 4 + ch] = acc[ch] * inv;
      }
    cur.swap(next);
    cw = nw;
    chh = nh;
    ++level;
    out.resize((size_t)cw * chh * 4);
    for (size_t i = 0; i < (size_t)cw * chh; ++i) {
      const float a = cur[i * 4 + 3];
      for (int ch = 0; ch < 3; ++ch) {
        const float val = a > 0.0f ? cur[i * 4 + ch] / a : 0.0f;
        const float b = val * 255.0f + 0.5f;
        out[i * 4 + ch] = (unsigned char)(b > 255.0f ? 255.0f : b);
      }
      const float ab = a * 255.0f + 0.5f;
      out[i * 4 + 3] = (unsigned char)(ab > 255.0f ? 255.0f : ab);
    }
    glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, cw, chh, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, out.data());
  }
}
} // namespace RenderUtils

