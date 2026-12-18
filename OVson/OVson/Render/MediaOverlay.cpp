#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "MediaOverlay.h"

#include "RenderUtils.h"
#include "FontRenderer.h"
#include "../ClickGUI/ClickGUI.h"
#include "../ClickGUI/Helpers.h"
#include "../Config/Config.h"
#include "../Logic/MediaSession.h"
#include "../Utils/stb_image.h"
#include "../resource.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <gl/GL.h>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace Render::MediaOverlay {
namespace {

namespace Media = OVson::Media;

inline std::u32string utf8ToUtf32(const std::string &str) {
  std::u32string result;
  result.reserve(str.size());
  size_t i = 0;
  while (i < str.size()) {
    unsigned char c = static_cast<unsigned char>(str[i]);
    char32_t cp = 0;
    size_t extra = 0;
    if (c <= 0x7F) {
      cp = c;
      extra = 0;
    } else if ((c & 0xE0) == 0xC0) {
      cp = c & 0x1F;
      extra = 1;
    } else if ((c & 0xF0) == 0xE0) {
      cp = c & 0x0F;
      extra = 2;
    } else if ((c & 0xF8) == 0xF0) {
      cp = c & 0x07;
      extra = 3;
    } else {
      i++;
      continue;
    }
    if (i + extra >= str.size()) break;
    bool valid = true;
    for (size_t j = 1; j <= extra; ++j) {
      unsigned char next = static_cast<unsigned char>(str[i + j]);
      if ((next & 0xC0) != 0x80) { valid = false; break; }
      cp = (cp << 6) | (next & 0x3F);
    }
    if (valid) result.push_back(cp);
    i += 1 + extra;
  }
  return result;
}

inline std::string utf32ToUtf8(const std::u32string &u32) {
  std::string result;
  result.reserve(u32.size() * 3);
  for (char32_t cp : u32) {
    if (cp <= 0x7F) {
      result.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
      result.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
      result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
      result.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
      result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      result.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
      result.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }
  return result;
}

const char *const kFaceCandidates[] = {
    "Segoe UI", "Segoe UI Variable Display", "Montserrat", "Poppins",
    "Arial"};

bool faceExists(HDC dc, const char *face) {
  LOGFONTA request{};
  request.lfCharSet = DEFAULT_CHARSET;
  strncpy_s(request.lfFaceName, face, _TRUNCATE);
  bool found = false;
  EnumFontFamiliesExA(
      dc, &request,
      [](const LOGFONTA *, const TEXTMETRICA *, DWORD, LPARAM user) -> int {
        *reinterpret_cast<bool *>(user) = true;
        return 0;
      },
      reinterpret_cast<LPARAM>(&found), 0);
  return found;
}

constexpr int kMinPx = 6;
constexpr int kMaxPx = 96;
constexpr int kMaxAtlases = 8;

class CardFont {
public:
  bool init(HDC hdc, const std::string &faceName, int weight, bool embedded) {
    if (m_initialized) return true;
    if (m_failed || !hdc) return false;

    std::string face = faceName;
    if (!embedded && !faceExists(hdc, face.c_str())) {
      face = "Segoe UI";
      for (const char *candidate : kFaceCandidates) {
        if (faceExists(hdc, candidate)) { face = candidate; break; }
      }
    }
    m_face = faceName;
    m_gdiFace = face;
    m_weight = weight;
    m_initialized = true;
    return true;
  }

  void release() {
    for (auto &entry : m_atlases) {
      if (entry.second.texture) glDeleteTextures(1, &entry.second.texture);
    }
    m_atlases.clear();
    m_initialized = false;
    m_failed = false;
    m_face.clear();
    m_gdiFace.clear();
  }

  bool ready() const { return m_initialized; }
  const std::string &face() const { return m_face; }

  float width(const std::string &text, float em) const {
    if (text.empty()) return 0.0F;
    const Atlas *atlas = atlasFor(em);
    if (!atlas) return 0.0F;
    const float spacing = em / 48.0F;
    float total = 0.0F;
    for (char32_t cp : utf8ToUtf32(text)) {
      auto it = atlas->glyphs.find(cp);
      total += (it != atlas->glyphs.end() ? it->second.advance : atlas->spaceAdvance) + spacing;
    }
    return total;
  }

  void draw(float x, float top, const std::string &text, DWORD color,
            float em) const {
    if (!m_initialized || text.empty()) return;
    const Atlas *atlas = atlasFor(em);
    if (!atlas || !atlas->texture) return;
    const float r = ((color >> 16) & 0xFF) / 255.0F;
    const float g = ((color >> 8) & 0xFF) / 255.0F;
    const float b = (color & 0xFF) / 255.0F;
    float a = ((color >> 24) & 0xFF) / 255.0F;
    if (a == 0.0F) a = 1.0F;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atlas->texture);
    glColor4f(r, g, b, a);

    const float baseline = std::round(top) + atlas->ascent;
    const float spacing = em / 48.0F;
    float pen = x;
    glBegin(GL_QUADS);
    for (char32_t cp : utf8ToUtf32(text)) {
      auto it = atlas->glyphs.find(cp);
      if (it == atlas->glyphs.end()) {
        pen += atlas->spaceAdvance + spacing;
        continue;
      }
      const Glyph &glyph = it->second;
      if (glyph.w > 0 && glyph.h > 0) {
        const float x0 = std::round(pen + glyph.originX);
        const float y0 = baseline - glyph.originY;
        const float x1 = x0 + glyph.w, y1 = y0 + glyph.h;
        glTexCoord2f(glyph.u0, glyph.v0); glVertex2f(x0, y0);
        glTexCoord2f(glyph.u1, glyph.v0); glVertex2f(x1, y0);
        glTexCoord2f(glyph.u1, glyph.v1); glVertex2f(x1, y1);
        glTexCoord2f(glyph.u0, glyph.v1); glVertex2f(x0, y1);
      }
      pen += glyph.advance + spacing;
    }
    glEnd();
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
  }

private:
  struct Glyph {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    int w = 0, h = 0;
    int originX = 0;
    int originY = 0;
    float advance = 0.0F;
  };

  struct Atlas {
    unsigned int texture = 0;
    float ascent = 0.0F;
    float spaceAdvance = 0.0F;
    std::unordered_map<char32_t, Glyph> glyphs;
  };

  struct Bitmap {
    char32_t cp;
    GLYPHMETRICS gm;
    std::vector<unsigned char> gray;
  };

  static const std::vector<char32_t> &codePoints() {
    static std::vector<char32_t> list;
    if (list.empty()) {
      const char32_t ranges[][2] = {
          {32, 126},        {160, 255},       {256, 383},       {0x0180, 0x021F},
          {0x0400, 0x045F}, {0x2010, 0x203A}, {0x20A0, 0x20CF}, {0x2190, 0x2199},
          {0x25A0, 0x25FF}, {0x2600, 0x266F}, {0x2700, 0x2775}};
      for (const auto &range : ranges)
        for (char32_t cp = range[0]; cp <= range[1]; ++cp) list.push_back(cp);
    }
    return list;
  }

  static int pixelSize(float em) {
    return std::clamp(static_cast<int>(std::lround(em)), kMinPx, kMaxPx);
  }

  const Atlas *atlasFor(float em) const {
    if (!m_initialized) return nullptr;
    const int px = pixelSize(em);
    auto it = m_atlases.find(px);
    if (it != m_atlases.end()) return &it->second;
    if (static_cast<int>(m_atlases.size()) >= kMaxAtlases) {
      for (auto &entry : m_atlases)
        if (entry.second.texture) glDeleteTextures(1, &entry.second.texture);
      m_atlases.clear();
    }
    Atlas &atlas = m_atlases[px];
    build(atlas, px);
    return &atlas;
  }

  HFONT createFont(const char *face, int px) const {
    return CreateFontA(-px, 0, 0, 0, m_weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, FF_SWISS | DEFAULT_PITCH, face);
  }

  void build(Atlas &atlas, int px) const {
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return;
    HFONT font = createFont(m_gdiFace.c_str(), px);
    HFONT fallback = createFont("Segoe UI", px);
    if (!font) {
      if (fallback) DeleteObject(fallback);
      DeleteDC(dc);
      return;
    }
    HGDIOBJ old = SelectObject(dc, font);

    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    atlas.ascent = static_cast<float>(tm.tmAscent);

    static const MAT2 identity = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    std::vector<Bitmap> bitmaps;
    bitmaps.reserve(codePoints().size());
    for (char32_t cp : codePoints()) {
      const wchar_t wc = static_cast<wchar_t>(cp);
      WORD index = 0;
      const bool inFont = GetGlyphIndicesW(dc, &wc, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR &&
                          index != 0xFFFF;
      if (!inFont && fallback) SelectObject(dc, fallback);

      Bitmap bitmap{cp, {}, {}};
      DWORD need = GetGlyphOutlineW(dc, wc, GGO_GRAY8_BITMAP, &bitmap.gm, 0, nullptr, &identity);
      if (need != GDI_ERROR && need > 0) {
        bitmap.gray.assign(need, 0);
        if (GetGlyphOutlineW(dc, wc, GGO_GRAY8_BITMAP, &bitmap.gm, need, bitmap.gray.data(),
                             &identity) == GDI_ERROR)
          bitmap.gray.clear();
      }
      if (!inFont && fallback) SelectObject(dc, font);
      if (need == GDI_ERROR) continue;
      bitmaps.push_back(std::move(bitmap));
    }

    const int texW = px <= 24 ? 1024 : 2048;
    int penX = 1, penY = 1, rowH = 0;
    for (const Bitmap &bitmap : bitmaps) {
      const int w = bitmap.gray.empty() ? 0 : static_cast<int>(bitmap.gm.gmBlackBoxX);
      const int h = bitmap.gray.empty() ? 0 : static_cast<int>(bitmap.gm.gmBlackBoxY);
      if (penX + w + 1 > texW) { penX = 1; penY += rowH + 1; rowH = 0; }
      penX += w + 1;
      rowH = (std::max)(rowH, h);
    }
    int texH = 64;
    while (texH < penY + rowH + 1) texH *= 2;

    unsigned char lut[65];
    for (int v = 0; v <= 64; ++v)
      lut[v] = static_cast<unsigned char>(std::lround(255.0 * std::pow(v / 64.0, 1.3)));

    std::vector<unsigned char> rgba(static_cast<size_t>(texW) * texH * 4, 0);
    for (size_t p = 0; p < rgba.size(); p += 4) rgba[p] = rgba[p + 1] = rgba[p + 2] = 255;

    penX = 1; penY = 1; rowH = 0;
    for (const Bitmap &bitmap : bitmaps) {
      Glyph glyph;
      glyph.advance = static_cast<float>(bitmap.gm.gmCellIncX);
      if (!bitmap.gray.empty()) {
        const int w = static_cast<int>(bitmap.gm.gmBlackBoxX);
        const int h = static_cast<int>(bitmap.gm.gmBlackBoxY);
        const int pitch = (w + 3) & ~3;
        if (penX + w + 1 > texW) { penX = 1; penY += rowH + 1; rowH = 0; }
        for (int y = 0; y < h; ++y)
          for (int x = 0; x < w; ++x) {
            const unsigned char v = bitmap.gray[static_cast<size_t>(y) * pitch + x];
            rgba[(static_cast<size_t>(penY + y) * texW + penX + x) * 4 + 3] = lut[(std::min)(v, (unsigned char)64)];
          }
        glyph.w = w;
        glyph.h = h;
        glyph.originX = bitmap.gm.gmptGlyphOrigin.x;
        glyph.originY = bitmap.gm.gmptGlyphOrigin.y;
        glyph.u0 = static_cast<float>(penX) / texW;
        glyph.v0 = static_cast<float>(penY) / texH;
        glyph.u1 = static_cast<float>(penX + w) / texW;
        glyph.v1 = static_cast<float>(penY + h) / texH;
        penX += w + 1;
        rowH = (std::max)(rowH, h);
      }
      atlas.glyphs[bitmap.cp] = glyph;
    }
    auto space = atlas.glyphs.find(U' ');
    atlas.spaceAdvance = space != atlas.glyphs.end() ? space->second.advance : px * 0.3F;

    SelectObject(dc, old);
    DeleteObject(font);
    if (fallback) DeleteObject(fallback);
    DeleteDC(dc);

    GLint previous = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glGenTextures(1, &atlas.texture);
    glBindTexture(GL_TEXTURE_2D, atlas.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texW, texH, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, rgba.data());
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
  }

  bool m_initialized = false;
  bool m_failed = false;
  int m_weight = FW_NORMAL;
  std::string m_face;
  std::string m_gdiFace;
  mutable std::unordered_map<int, Atlas> m_atlases;
};

CardFont g_bold;
CardFont g_regular;

unsigned int g_artTexture = 0;
unsigned long long g_artVersion = 0;
unsigned int g_shuffleTexture = 0;
unsigned int g_repeatTexture = 0;
bool g_controlIconsAttempted = false;
bool g_previousMouseDown = false;
bool g_dragging = false;
float g_dragOffsetX = 0.0F;
float g_dragOffsetY = 0.0F;
bool g_seeking = false;
std::uint64_t g_lastSeekSend = 0;
bool g_volDragging = false;
float g_volAnim = 0.0F;
std::uint64_t g_lastVolSend = 0;
std::string g_marqueeTitle;
double g_marqueeStart = 0.0;


void quad(float x0, float y0, float x1, float y1) {
  glBegin(GL_QUADS);
  glVertex2f(x0, y0);
  glVertex2f(x1, y0);
  glVertex2f(x1, y1);
  glVertex2f(x0, y1);
  glEnd();
}

void tri(float ax, float ay, float bx, float by, float cx, float cy) {
  glBegin(GL_TRIANGLES);
  glVertex2f(ax, ay);
  glVertex2f(bx, by);
  glVertex2f(cx, cy);
  glEnd();
}

void stroke(float x0, float y0, float x1, float y1, float thickness) {
  const float dx = x1 - x0;
  const float dy = y1 - y0;
  const float length = std::sqrt(dx * dx + dy * dy);
  if (length <= 0.0001F) return;
  const float nx = -dy / length * thickness * 0.5F;
  const float ny = dx / length * thickness * 0.5F;
  glBegin(GL_QUADS);
  glVertex2f(x0 + nx, y0 + ny);
  glVertex2f(x1 + nx, y1 + ny);
  glVertex2f(x1 - nx, y1 - ny);
  glVertex2f(x0 - nx, y0 - ny);
  glEnd();
}

void arc(float cx, float cy, float radius, float thickness, float from,
         float to, int segments = 24) {
  const float half = thickness * 0.5F;
  glBegin(GL_QUADS);
  for (int i = 0; i < segments; ++i) {
    const float a0 = from + (to - from) * (static_cast<float>(i) / segments);
    const float a1 =
        from + (to - from) * (static_cast<float>(i + 1) / segments);
    const float c0 = std::cos(a0), s0 = std::sin(a0);
    const float c1 = std::cos(a1), s1 = std::sin(a1);
    glVertex2f(cx + c0 * (radius - half), cy + s0 * (radius - half));
    glVertex2f(cx + c0 * (radius + half), cy + s0 * (radius + half));
    glVertex2f(cx + c1 * (radius + half), cy + s1 * (radius + half));
    glVertex2f(cx + c1 * (radius - half), cy + s1 * (radius - half));
  }
  glEnd();
}

struct IconGrid {
  float cx, cy, k;  // center + pixels per grid unit
  float x(float u) const { return cx + (u - 12.0F) * k; }
  float y(float v) const { return cy + (v - 12.0F) * k; }
};

void aaPolyline(const IconGrid &g, const float *pts, int count, float width) {
  glDisable(GL_TEXTURE_2D);
  glEnable(GL_LINE_SMOOTH);
  glEnable(GL_POINT_SMOOTH);
  glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
  glHint(GL_POINT_SMOOTH_HINT, GL_NICEST);
  glLineWidth(width);
  glBegin(GL_LINE_STRIP);
  for (int i = 0; i < count; ++i) glVertex2f(g.x(pts[i * 2]), g.y(pts[i * 2 + 1]));
  glEnd();
  glPointSize(width);
  glBegin(GL_POINTS);
  for (int i = 0; i < count; ++i) glVertex2f(g.x(pts[i * 2]), g.y(pts[i * 2 + 1]));
  glEnd();
  glDisable(GL_POINT_SMOOTH);
  glDisable(GL_LINE_SMOOTH);
  glLineWidth(1.0F);
  glPointSize(1.0F);
}

void aaFill(const IconGrid &g, const float *pts, int count) {
  glDisable(GL_TEXTURE_2D);
  glBegin(GL_POLYGON);
  for (int i = 0; i < count; ++i) glVertex2f(g.x(pts[i * 2]), g.y(pts[i * 2 + 1]));
  glEnd();
  glEnable(GL_LINE_SMOOTH);
  glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
  glLineWidth(1.0F);
  glBegin(GL_LINE_LOOP);
  for (int i = 0; i < count; ++i) glVertex2f(g.x(pts[i * 2]), g.y(pts[i * 2 + 1]));
  glEnd();
  glDisable(GL_LINE_SMOOTH);
}

void arcPts(std::vector<float> &out, float cx, float cy, float r, float a0,
            float a1, int segs) {
  for (int i = 0; i <= segs; ++i) {
    const float a = a0 + (a1 - a0) * static_cast<float>(i) / segs;
    out.push_back(cx + std::cos(a) * r);
    out.push_back(cy + std::sin(a) * r);
  }
}

void aaBar(const IconGrid &g, float x0, float y0, float x1, float y1, float r) {
  std::vector<float> p;
  const float pi = 3.14159265F;
  arcPts(p, x1 - r, y0 + r, r, -pi * 0.5F, 0.0F, 4);
  arcPts(p, x1 - r, y1 - r, r, 0.0F, pi * 0.5F, 4);
  arcPts(p, x0 + r, y1 - r, r, pi * 0.5F, pi, 4);
  arcPts(p, x0 + r, y0 + r, r, pi, pi * 1.5F, 4);
  aaFill(g, p.data(), static_cast<int>(p.size() / 2));
}

void aaCircle(const IconGrid &g, float cx, float cy, float r) {
  std::vector<float> p;
  arcPts(p, cx, cy, r, 0.0F, 6.2831853F, 20);
  p.pop_back(); p.pop_back();  // drop the duplicated closing point
  aaFill(g, p.data(), static_cast<int>(p.size() / 2));
}

void iconNote(const IconGrid &g) {
  aaCircle(g, 7.5F, 17.5F, 3.0F);
  aaCircle(g, 17.5F, 15.5F, 3.0F);
  const float stem1[] = {10.0F, 17.5F, 10.0F, 6.0F, 11.4F, 6.0F, 11.4F, 17.5F};
  const float stem2[] = {20.0F, 15.5F, 20.0F, 4.0F, 21.4F, 4.0F, 21.4F, 15.5F};
  const float beam[] = {10.0F, 6.0F, 21.4F, 3.5F, 21.4F, 6.8F, 10.0F, 9.3F};
  aaFill(g, stem1, 4);
  aaFill(g, stem2, 4);
  aaFill(g, beam, 4);
}

void iconSpeaker(const IconGrid &g, float level, float width) {
  const float body[] = {3.0F, 9.0F, 7.5F, 9.0F, 13.0F, 4.0F, 13.0F, 20.0F, 7.5F, 15.0F, 3.0F, 15.0F};
  aaFill(g, body, 6);
  if (level <= 0.001F) {
    const float x1[] = {16.0F, 9.0F, 22.0F, 15.0F};
    const float x2[] = {22.0F, 9.0F, 16.0F, 15.0F};
    aaPolyline(g, x1, 2, width);
    aaPolyline(g, x2, 2, width);
    return;
  }
  std::vector<float> w1;
  arcPts(w1, 13.0F, 12.0F, 4.0F, -0.85F, 0.85F, 8);
  aaPolyline(g, w1.data(), static_cast<int>(w1.size() / 2), width);
  if (level > 0.5F) {
    std::vector<float> w2;
    arcPts(w2, 13.0F, 12.0F, 7.5F, -0.85F, 0.85F, 10);
    aaPolyline(g, w2.data(), static_cast<int>(w2.size() / 2), width);
  }
}

double nowSeconds() {
  static LARGE_INTEGER freq = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f;
  }();
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return static_cast<double>(t.QuadPart) / static_cast<double>(freq.QuadPart);
}

inline IconGrid gridFor(float cx, float cy, float s, float factor = 1.0F) {
  return IconGrid{cx, cy, s * 0.112F * factor};
}

void iconPlay(float cx, float cy, float s) {
  IconGrid g = gridFor(cx + s * 0.08F, cy, s, 0.78F);
  const float p[] = {7.0F, 4.5F, 19.0F, 12.0F, 7.0F, 19.5F};
  aaFill(g, p, 3);
}

void iconPause(float cx, float cy, float s) {
  IconGrid g = gridFor(cx, cy, s, 0.78F);
  aaBar(g, 6.5F, 4.5F, 10.0F, 19.5F, 1.2F);
  aaBar(g, 14.0F, 4.5F, 17.5F, 19.5F, 1.2F);
}

void iconSkip(float cx, float cy, float s, bool forward) {
  IconGrid g = gridFor(cx, cy, s);
  const float d = forward ? 1.0F : -1.0F;
  auto fx = [d](float u) { return 12.0F + (u - 12.0F) * d; };
  const float tri[] = {fx(5.0F), 5.0F, fx(16.0F), 12.0F, fx(5.0F), 19.0F};
  aaFill(g, tri, 3);
  const float bx0 = std::min(fx(17.5F), fx(20.0F));
  const float bx1 = std::max(fx(17.5F), fx(20.0F));
  aaBar(g, bx0, 5.0F, bx1, 19.0F, 1.0F);
}

void iconShuffle(float cx, float cy, float s, float thickness) {
  IconGrid g = gridFor(cx, cy, s);
  const float w = std::max(1.4F, thickness);
  const float a[] = {2.5F, 17.5F, 5.5F, 17.5F, 13.5F, 6.5F, 21.0F, 6.5F};
  const float b1[] = {2.5F, 6.5F, 5.5F, 6.5F, 8.2F, 10.2F};
  const float b2[] = {10.8F, 13.8F, 13.5F, 17.5F, 21.0F, 17.5F};
  const float h1[] = {17.5F, 3.0F, 21.0F, 6.5F, 17.5F, 10.0F};
  const float h2[] = {17.5F, 14.0F, 21.0F, 17.5F, 17.5F, 21.0F};
  aaPolyline(g, a, 4, w);
  aaPolyline(g, b1, 3, w);
  aaPolyline(g, b2, 3, w);
  aaPolyline(g, h1, 3, w);
  aaPolyline(g, h2, 3, w);
}

void iconRepeat(float cx, float cy, float s, float thickness) {
  IconGrid g = gridFor(cx, cy, s);
  const float w = std::max(1.4F, thickness);
  const float pi = 3.14159265F;
  std::vector<float> top;
  top.push_back(3.5F); top.push_back(11.5F);
  arcPts(top, 7.5F, 9.5F, 3.5F, pi, pi * 1.5F, 6);
  top.push_back(20.5F); top.push_back(6.0F);
  std::vector<float> bottom;
  bottom.push_back(20.5F); bottom.push_back(12.5F);
  arcPts(bottom, 16.5F, 14.5F, 3.5F, 0.0F, pi * 0.5F, 6);
  bottom.push_back(3.5F); bottom.push_back(18.0F);
  const float h1[] = {17.0F, 2.5F, 20.5F, 6.0F, 17.0F, 9.5F};
  const float h2[] = {7.0F, 14.5F, 3.5F, 18.0F, 7.0F, 21.5F};
  aaPolyline(g, top.data(), static_cast<int>(top.size() / 2), w);
  aaPolyline(g, bottom.data(), static_cast<int>(bottom.size() / 2), w);
  aaPolyline(g, h1, 3, w);
  aaPolyline(g, h2, 3, w);
}

std::string elideUncached(const CardFont &font, const std::string &text,
                          float maximumWidth, float em);

std::string elide(const CardFont &font, const std::string &text,
                  float maximumWidth, float em) {
  if (text.empty()) return text;
  struct Entry {
    const CardFont *font = nullptr;
    std::string face, text, result;
    float maximumWidth = 0, em = 0;
  };
  static Entry cache[4];
  static int nextSlot = 0;
  for (const Entry &e : cache)
    if (e.font == &font && e.maximumWidth == maximumWidth && e.em == em &&
        e.text == text && e.face == font.face())
      return e.result;
  if (!font.ready()) return elideUncached(font, text, maximumWidth, em);
  Entry &slot = cache[nextSlot];
  nextSlot = (nextSlot + 1) % 4;
  slot.font = &font;
  slot.face = font.face();
  slot.text = text;
  slot.maximumWidth = maximumWidth;
  slot.em = em;
  slot.result = elideUncached(font, text, maximumWidth, em);
  return slot.result;
}

std::string elideUncached(const CardFont &font, const std::string &text,
                          float maximumWidth, float em) {
  if (font.width(text, em) <= maximumWidth) return text;
  std::u32string u32 = utf8ToUtf32(text);
  while (u32.size() > 1) {
    u32.pop_back();
    std::string testStr = utf32ToUtf8(u32) + "...";
    if (font.width(testStr, em) <= maximumWidth) {
      return testStr;
    }
  }
  return utf32ToUtf8(u32) + "...";
}

std::string formatTime(std::int64_t milliseconds) {
  const std::int64_t totalSeconds = std::max<std::int64_t>(0, milliseconds) / 1000;
  const std::int64_t seconds = totalSeconds % 60;
  const std::int64_t totalMinutes = totalSeconds / 60;
  char text[24]{};
  if (totalMinutes >= 60) {
    std::snprintf(text, sizeof(text), "%lld:%02lld:%02lld",
                  static_cast<long long>(totalMinutes / 60),
                  static_cast<long long>(totalMinutes % 60),
                  static_cast<long long>(seconds));
  } else {
    std::snprintf(text, sizeof(text), "%lld:%02lld",
                  static_cast<long long>(totalMinutes),
                  static_cast<long long>(seconds));
  }
  return text;
}

unsigned int loadMaskedControlIcon(int resourceId) {
  HMODULE module = nullptr;
  if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCSTR>(&g_artTexture), &module))
    return 0;
  const HRSRC resource =
      FindResourceW(module, MAKEINTRESOURCEW(resourceId), MAKEINTRESOURCEW(10));
  if (!resource) return 0;
  const HGLOBAL loaded = LoadResource(module, resource);
  const void *encoded = loaded ? LockResource(loaded) : nullptr;
  const DWORD encodedSize = SizeofResource(module, resource);
  if (!encoded || encodedSize == 0) return 0;

  int width = 0;
  int height = 0;
  int channels = 0;
  unsigned char *source = stbi_load_from_memory(
      static_cast<const stbi_uc *>(encoded), static_cast<int>(encodedSize),
      &width, &height, &channels, 4);
  if (!source || width <= 0 || height <= 0) {
    if (source) stbi_image_free(source);
    return 0;
  }

  int left = width;
  int top = height;
  int right = -1;
  int bottom = -1;
  for (int py = 0; py < height; ++py) {
    for (int px = 0; px < width; ++px) {
      const unsigned char *pixel = source + (py * width + px) * 4;
      const int luminance =
          (static_cast<int>(pixel[0]) + pixel[1] + pixel[2]) / 3;
      if (luminance >= 128) continue;
      left = std::min(left, px);
      top = std::min(top, py);
      right = std::max(right, px);
      bottom = std::max(bottom, py);
    }
  }
  if (right < left || bottom < top) {
    stbi_image_free(source);
    return 0;
  }
  const int cropW = right - left + 1;
  const int cropH = bottom - top + 1;
  std::vector<unsigned char> mask(static_cast<std::size_t>(cropW) * cropH * 4);
  for (int py = 0; py < cropH; ++py) {
    for (int px = 0; px < cropW; ++px) {
      const unsigned char *pixel =
          source + ((top + py) * width + left + px) * 4;
      const int luminance =
          (static_cast<int>(pixel[0]) + pixel[1] + pixel[2]) / 3;
      const int alpha = luminance >= 190 ? 0 : (190 - luminance) * 255 / 190;
      unsigned char *out = mask.data() + (py * cropW + px) * 4;
      out[0] = 255;
      out[1] = 255;
      out[2] = 255;
      out[3] = static_cast<unsigned char>(std::clamp(alpha, 0, 255));
    }
  }
  stbi_image_free(source);

  unsigned int texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, cropW, cropH, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, mask.data());
  glBindTexture(GL_TEXTURE_2D, 0);
  return texture;
}

void ensureControlIcons() {
  if (g_controlIconsAttempted) return;
  g_controlIconsAttempted = true;
  g_shuffleTexture = loadMaskedControlIcon(IDR_MEDIA_SHUFFLE);
  g_repeatTexture = loadMaskedControlIcon(IDR_MEDIA_REPEAT);
}

bool drawControlIcon(unsigned int texture, float cx, float cy, float width,
                     float height) {
  if (texture == 0) return false;
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, texture);
  glBegin(GL_QUADS);
  glTexCoord2f(0.0F, 0.0F); glVertex2f(cx - width * 0.5F, cy - height * 0.5F);
  glTexCoord2f(1.0F, 0.0F); glVertex2f(cx + width * 0.5F, cy - height * 0.5F);
  glTexCoord2f(1.0F, 1.0F); glVertex2f(cx + width * 0.5F, cy + height * 0.5F);
  glTexCoord2f(0.0F, 1.0F); glVertex2f(cx - width * 0.5F, cy + height * 0.5F);
  glEnd();
  glBindTexture(GL_TEXTURE_2D, 0);
  glDisable(GL_TEXTURE_2D);
  return true;
}

struct Button {
  float x = 0.0F;
  float half = 0.0F;
};

void colorFrom(DWORD rgb, float alpha) {
  glColor4f(((rgb >> 16) & 0xFF) / 255.0F, ((rgb >> 8) & 0xFF) / 255.0F,
            (rgb & 0xFF) / 255.0F, alpha);
}

DWORD argb(DWORD rgb, float alpha) {
  int a = static_cast<int>(std::lround(std::clamp(alpha, 0.0F, 1.0F) * 255.0F));
  if (a < 1) a = 1;
  return (static_cast<DWORD>(a) << 24) | (rgb & 0x00FFFFFF);
}

DWORD mixRgb(DWORD a, DWORD b, float t) {
  t = std::clamp(t, 0.0F, 1.0F);
  auto ch = [&](int s) {
    const float va = static_cast<float>((a >> s) & 0xFF);
    const float vb = static_cast<float>((b >> s) & 0xFF);
    return static_cast<DWORD>(std::lround(va + (vb - va) * t)) << s;
  };
  return ch(16) | ch(8) | ch(0);
}

void aaDisc(float cx, float cy, float r) {
  aaCircle(IconGrid{cx, cy, r / 10.0F}, 12.0F, 12.0F, 10.0F);
}

void rgbToHsv(float r, float g, float b, float &h, float &s, float &v) {
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b});
  v = mx;
  const float d = mx - mn;
  s = mx > 0.0F ? d / mx : 0.0F;
  if (d <= 0.00001F) { h = 0.0F; return; }
  if (mx == r) h = std::fmod((g - b) / d, 6.0F);
  else if (mx == g) h = (b - r) / d + 2.0F;
  else h = (r - g) / d + 4.0F;
  h /= 6.0F;
  if (h < 0.0F) h += 1.0F;
}

DWORD hsvToRgb(float h, float s, float v) {
  const float c = v * s;
  const float hp = h * 6.0F;
  const float x = c * (1.0F - std::fabs(std::fmod(hp, 2.0F) - 1.0F));
  float r = 0, g = 0, b = 0;
  if (hp < 1) { r = c; g = x; }
  else if (hp < 2) { r = x; g = c; }
  else if (hp < 3) { g = c; b = x; }
  else if (hp < 4) { g = x; b = c; }
  else if (hp < 5) { r = x; b = c; }
  else { r = c; b = x; }
  const float m = v - c;
  auto to8 = [](float f) { return static_cast<DWORD>(std::lround(std::clamp(f, 0.0F, 1.0F) * 255.0F)); };
  return (to8(r + m) << 16) | (to8(g + m) << 8) | to8(b + m);
}

bool g_hasArtColors = false;
DWORD g_artAccent = 0;
DWORD g_artTint = 0;
float g_accentNow[3] = {0, 0, 0};
float g_tintNow[3] = {0, 0, 0};
bool g_colorsPrimed = false;

void computeArtColors(const Media::Artwork &art) {
  const size_t count = static_cast<size_t>(art.width) * art.height;
  if (count == 0) { g_hasArtColors = false; return; }
  const size_t stride = std::max<size_t>(1, count / 4096);
  double wr = 0, wg = 0, wb = 0, wsum = 0;
  double ar = 0, ag = 0, ab = 0;
  size_t n = 0;
  for (size_t i = 0; i < count; i += stride) {
    const float r = art.rgba[i * 4 + 0] / 255.0F;
    const float g = art.rgba[i * 4 + 1] / 255.0F;
    const float b = art.rgba[i * 4 + 2] / 255.0F;
    float h, s, v;
    rgbToHsv(r, g, b, h, s, v);
    const double w = 0.02 + s * s * v;
    wr += r * w; wg += g * w; wb += b * w; wsum += w;
    ar += r; ag += g; ab += b; ++n;
  }
  if (n == 0 || wsum <= 0.0) { g_hasArtColors = false; return; }
  float h, s, v;
  rgbToHsv(static_cast<float>(wr / wsum), static_cast<float>(wg / wsum),
           static_cast<float>(wb / wsum), h, s, v);
  const bool grey = s < 0.12F;
  g_artAccent = grey ? hsvToRgb(0.0F, 0.0F, 0.92F)
                     : hsvToRgb(h, std::clamp(s * 1.25F, 0.45F, 0.85F),
                                std::max(v, 0.85F));
  float th, ts, tv;
  rgbToHsv(static_cast<float>(ar / n), static_cast<float>(ag / n),
           static_cast<float>(ab / n), th, ts, tv);
  if (!grey) th = h;
  g_artTint = hsvToRgb(th, std::min(std::max(ts, s) * 0.85F, 0.65F), 0.20F);
  g_hasArtColors = true;
}

DWORD easeColor(float *now, DWORD target, bool prime) {
  const float t[3] = {((target >> 16) & 0xFF) / 255.0F,
                      ((target >> 8) & 0xFF) / 255.0F, (target & 0xFF) / 255.0F};
  for (int i = 0; i < 3; ++i)
    now[i] = prime ? t[i] : now[i] + (t[i] - now[i]) * 0.06F;
  auto to8 = [](float f) { return static_cast<DWORD>(std::lround(std::clamp(f, 0.0F, 1.0F) * 255.0F)); };
  return (to8(now[0]) << 16) | (to8(now[1]) << 8) | to8(now[2]);
}

void adoptArtwork() {
  Media::Artwork art;
  if (!Media::takeArtwork(art)) return;
  if (art.rgba.empty() || art.width <= 0 || art.height <= 0) return;
  if (g_artTexture == 0) glGenTextures(1, &g_artTexture);
  glBindTexture(GL_TEXTURE_2D, g_artTexture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  RenderUtils::uploadMipmappedRGBA(art.rgba.data(), art.width, art.height);
  glBindTexture(GL_TEXTURE_2D, 0);
  g_artVersion = art.version;
  computeArtColors(art);
}

float g_hoverAnim = 0.0F;

struct BackgroundKey {
  float x = 0, y = 0, w = 0, h = 0, radius = 0, scale = 0, opacity = 0, hover = 0;
  float artX = 0, artY = 0, artSize = 0, artR = 0;
  DWORD bg = 0, accent = 0;
  GLuint artTexture = 0;
  bool drawCard = false, guiOpen = false, art = false, artValid = false;
  bool operator==(const BackgroundKey &) const = default;
};
GLuint g_bgList = 0;
bool g_bgListValid = false;
BackgroundKey g_bgKey;

enum Style { kStyleCard = 0, kStyleCompact = 1, kStylePill = 2, kStyleHud = 3 };

} // namespace

void render(void *hdcValue, int screenWidth, int screenHeight) {
  if (!hdcValue || screenWidth <= 0 || screenHeight <= 0) return;
  static bool s_started = false;
  if (!Config::isMediaOverlayEnabled()) return;
  if (!s_started) {
    s_started = true;
    OVson::Media::start();
  }
  HDC hdc = static_cast<HDC>(hdcValue);

  const Media::Snapshot media = Media::snapshot();
  const bool guiOpen = Render::ClickGUI::isOpen();
  if (!media.valid && !guiOpen) return;

  {
    int faceWeight = FW_MEDIUM;
    bool embedded = true;
    const std::string face =
        FontRenderer::gdiFaceFor(Config::getUiFont(), &faceWeight, &embedded);
    if (g_bold.face() != face) {
      g_bold.release();
      g_regular.release();
    }
    g_bold.init(hdc, face, embedded ? FW_MEDIUM : FW_SEMIBOLD, embedded);
    g_regular.init(hdc, face, embedded ? FW_MEDIUM : FW_NORMAL, embedded);
  }

  adoptArtwork();
  ensureControlIcons();

  const int style = std::clamp(Config::getMediaOverlayLayout(), 0, 3);
  const float scale = std::clamp(Config::getMediaOverlayScale(), 0.5F, 2.5F);
  const DWORD cfgBg = Config::getMediaOverlayBgColor() & 0x00FFFFFF;
  const DWORD cfgAccent = Config::getMediaOverlayAccentColor() & 0x00FFFFFF;
  const DWORD textColor = Config::getMediaOverlayTextColor() & 0x00FFFFFF;
  const float opacity = std::clamp(Config::getMediaOverlayOpacity(), 0.0F, 1.0F);
  const bool showArt = Config::isMediaOverlayArtEnabled();
  const float cornerCfg = std::clamp(Config::getMediaOverlayCorner(), 0.0F, 20.0F);

  const bool useArt = Config::isMediaOverlayAlbumColors() && g_hasArtColors &&
                      media.valid && g_artTexture != 0;
  const bool prime = !g_colorsPrimed;
  g_colorsPrimed = true;
  const DWORD accentColor =
      easeColor(g_accentNow, useArt ? g_artAccent : cfgAccent, prime);
  const DWORD bgColor =
      easeColor(g_tintNow, useArt ? mixRgb(cfgBg, g_artTint, 0.85F) : cfgBg, prime);
  const DWORD subText = mixRgb(textColor, bgColor, 0.38F);

  float baseW = 300.0F, baseH = 142.0F;
  switch (style) {
  case kStyleCompact: baseW = 150.0F; baseH = showArt ? 250.0F : 118.0F; break;
  case kStylePill:    baseW = 290.0F; baseH = 48.0F; break;
  case kStyleHud:     baseW = 262.0F; baseH = 60.0F; break;
  default:            baseW = 300.0F; baseH = showArt ? 148.0F : 122.0F; break;
  }
  const float cardW = baseW * scale;
  const float cardH = baseH * scale;
  float x = Config::getMediaOverlayX() * screenWidth;
  float y = Config::getMediaOverlayY() * screenHeight;
  x = std::clamp(x, 2.0F, std::max(2.0F, screenWidth - cardW - 2.0F));
  y = std::clamp(y, 2.0F, std::max(2.0F, screenHeight - cardH - 2.0F));
  auto X = [&](float u) { return x + u * scale; };
  auto Y = [&](float v) { return y + v * scale; };

  float mx = -1.0F;
  float my = -1.0F;
  HWND window = WindowFromDC(hdc);
  const bool cursorActive =
      window != nullptr && (guiOpen || !Render::ClickGUIHelpers::isIngame());
  if (cursorActive) {
    POINT cursor{};
    if (GetCursorPos(&cursor) && ScreenToClient(window, &cursor)) {
      mx = static_cast<float>(cursor.x);
      my = static_cast<float>(cursor.y);
    }
  }
  const bool cardHovered = cursorActive && mx >= x && mx <= x + cardW &&
                           my >= y && my <= y + cardH;
  {
    const float target = (cardHovered || g_dragging || g_seeking || g_volDragging) ? 1.0F : 0.0F;
    g_hoverAnim += (target - g_hoverAnim) * 0.18F;
    if (std::fabs(target - g_hoverAnim) < 0.01F) g_hoverAnim = target;
  }
  const float hover = g_hoverAnim;

  bool drawCard = true;
  float radius = cornerCfg * scale;
  bool art = showArt;
  float artX = 0, artY = 0, artSize = 0, artR = 0;
  bool artRound = false;
  float textX = 0, textW = 0, titleTop = 0, titleEm = 0, artistTop = 0, artistEm = 0;
  bool centerText = false;
  bool artistWithTime = false;
  float trackX = 0, trackY = 0, trackW = 0, trackH = 0;
  bool showTimes = false;
  float timeCy = 0, timeEm = 9.5F * scale;
  bool timesBelow = false;
  float buttonY = 0, playR = 0, step = 0;
  bool showShuffle = false, showRepeat = false, showVolume = false;
  float controlsAlpha = 1.0F;
  float iconS = 6.0F * scale;
  float centerX = 0;

  switch (style) {
  case kStyleCompact: {
    const float pad = 14.0F;
    if (art) {
      artSize = (baseW - pad * 2.0F) * scale;
      artX = X(pad); artY = Y(pad); artR = 10.0F * scale;
    }
    const float top = art ? pad + (baseW - pad * 2.0F) + 12.0F : 16.0F;
    textX = X(12.0F); textW = (baseW - 24.0F) * scale; centerText = true;
    titleEm = 13.0F * scale; titleTop = Y(top);
    artistEm = 10.5F * scale; artistTop = Y(top + 19.0F);
    trackX = X(14.0F); trackW = (baseW - 28.0F) * scale; trackY = Y(top + 42.0F);
    trackH = 3.0F * scale;
    showTimes = true; timesBelow = true; timeEm = 9.0F * scale;
    timeCy = trackY + trackH + 9.0F * scale;
    buttonY = Y(top + 78.0F); playR = 15.0F * scale; step = 38.0F * scale;
    centerX = x + cardW * 0.5F;
    break;
  }
  case kStylePill: {
    radius = cardH * 0.5F;
    if (art) {
      artSize = 36.0F * scale; artX = X(6.0F); artY = Y(6.0F);
      artR = artSize * 0.5F; artRound = true;
    }
    textX = art ? X(50.0F) : X(20.0F);
    playR = 14.0F * scale; step = 30.0F * scale;
    buttonY = Y(24.0F);
    const float nextX = x + cardW - 20.0F * scale;
    centerX = nextX - step;
    textW = (centerX - step - 16.0F * scale) - textX;
    titleEm = 12.5F * scale; titleTop = Y(8.0F);
    artistEm = 10.5F * scale; artistTop = Y(25.0F);
    trackX = X(16.0F); trackW = cardW - 32.0F * scale;
    trackY = y + cardH - 4.0F * scale; trackH = 2.0F * scale;
    iconS = 5.2F * scale;
    break;
  }
  case kStyleHud: {
    drawCard = false;
    radius = 12.0F * scale;
    if (art) {
      artSize = 48.0F * scale; artX = X(6.0F); artY = Y(6.0F); artR = 8.0F * scale;
    }
    textX = art ? X(64.0F) : X(10.0F);
    playR = 12.0F * scale; step = 28.0F * scale;
    buttonY = Y(20.0F);
    centerX = x + cardW - 10.0F * scale - step - playR;
    const float fullW = x + cardW - 10.0F * scale - textX;
    const float shortW = (centerX - step - 12.0F * scale) - textX;
    textW = fullW + (shortW - fullW) * hover;
    controlsAlpha = hover;
    titleEm = 14.0F * scale; titleTop = Y(8.0F);
    artistEm = 11.0F * scale; artistTop = Y(28.0F); artistWithTime = true;
    trackX = textX; trackW = x + cardW - 10.0F * scale - textX;
    trackY = Y(48.0F); trackH = 2.5F * scale;
    iconS = 5.0F * scale;
    break;
  }
  default: {
    const float pad = 14.0F;
    float headerBottom = 0.0F;
    if (art) {
      artSize = 64.0F * scale; artX = X(pad); artY = Y(pad); artR = 10.0F * scale;
      textX = X(pad + 64.0F + 12.0F);
      titleTop = Y(pad + 13.0F); artistTop = Y(pad + 34.0F);
      headerBottom = pad + 64.0F;
    } else {
      textX = X(pad);
      titleTop = Y(16.0F); artistTop = Y(37.0F);
      headerBottom = 54.0F;
    }
    textW = x + cardW - pad * scale - textX;
    titleEm = 15.0F * scale; artistEm = 12.0F * scale;
    trackX = X(pad); trackW = cardW - pad * 2.0F * scale;
    trackY = Y(headerBottom + 12.0F); trackH = 4.0F * scale;
    showTimes = true; timeEm = 9.5F * scale;
    buttonY = Y(headerBottom + 12.0F + 4.0F + 22.0F);
    timeCy = buttonY;
    playR = 15.0F * scale; step = 31.0F * scale;
    showShuffle = true; showRepeat = true; showVolume = true;
    centerX = x + cardW * 0.5F;
    break;
  }
  }

  const float halfHit = std::max(12.0F * scale, playR);
  Button shuffleB{centerX - step * 2.0F, halfHit};
  Button prevB{centerX - step, halfHit};
  Button playB{centerX, halfHit};
  Button nextB{centerX + step, halfHit};
  Button repeatB{centerX + step * 2.0F, halfHit};

  const float volBarW = 40.0F * scale;
  const float volBarH = 3.0F * scale;
  const float volBarX = x + cardW - 14.0F * scale - volBarW;
  const float volIconX = volBarX - 10.0F * scale;
  const float volRowCy = buttonY;
  const bool volHovered = showVolume && media.hasVolume && cursorActive &&
                          mx >= volIconX - 8.0F * scale &&
                          mx <= volBarX + volBarW + 6.0F * scale &&
                          my >= volRowCy - 9.0F * scale &&
                          my <= volRowCy + 9.0F * scale;
  {
    const float target =
        (showVolume && media.hasVolume && (cardHovered || g_volDragging)) ? 1.0F : 0.0F;
    g_volAnim += (target - g_volAnim) * 0.18F;
    if (std::fabs(target - g_volAnim) < 0.01F) g_volAnim = target;
  }

  glMatrixMode(GL_PROJECTION);
  glPushMatrix();
  glLoadIdentity();
  glOrtho(0, screenWidth, screenHeight, 0, -1, 1);
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  glLoadIdentity();
  glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_TEXTURE_BIT |
               GL_CURRENT_BIT | GL_LINE_BIT | GL_POINT_BIT | GL_LIGHTING_BIT);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_LIGHTING);
  glDisable(GL_CULL_FACE);
  glDisable(GL_ALPHA_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_TEXTURE_2D);

  BackgroundKey bgKey;
  bgKey.x = x; bgKey.y = y; bgKey.w = cardW; bgKey.h = cardH;
  bgKey.radius = radius; bgKey.scale = scale; bgKey.opacity = opacity;
  bgKey.hover = drawCard ? 0.0F : hover;
  bgKey.bg = bgColor; bgKey.accent = accentColor;
  bgKey.drawCard = drawCard; bgKey.guiOpen = guiOpen; bgKey.art = art;
  if (art) {
    bgKey.artX = artX; bgKey.artY = artY; bgKey.artSize = artSize; bgKey.artR = artR;
    bgKey.artTexture = g_artTexture;
    bgKey.artValid = media.valid;
  }
  if (g_bgList == 0) g_bgList = glGenLists(1);
  const bool replay = g_bgList != 0 && g_bgListValid && bgKey == g_bgKey;
  if (replay) {
    glCallList(g_bgList);
  } else {
  if (g_bgList != 0) glNewList(g_bgList, GL_COMPILE_AND_EXECUTE);
  if (drawCard) {
    RenderUtils::drawSoftShadow(x, y + 3.0F * scale, cardW, cardH, radius,
                                16.0F * scale, 0.30F * opacity);
    RenderUtils::drawRoundedRect(x, y, cardW, cardH, radius,
                                 0xFF000000 | bgColor, opacity);
    RenderUtils::drawRoundedOutline(x, y, cardW, cardH, radius, 1.0F,
                                    0xFFFFFFFF, 0.07F * std::max(opacity, 0.4F));
  } else {
    const float hudA = opacity * 0.75F;
    const float a = hudA + (std::max(hudA, 0.80F * std::max(opacity, 0.5F)) - hudA) * hover;
    if (a > 0.005F) {
      RenderUtils::drawSoftShadow(x, y + 2.0F * scale, cardW, cardH, radius,
                                  12.0F * scale, 0.25F * a);
      RenderUtils::drawRoundedRect(x, y, cardW, cardH, radius,
                                   0xFF000000 | bgColor, a);
    }
  }
  glDisable(GL_TEXTURE_2D);
  if (guiOpen) {
    RenderUtils::drawRoundedOutline(x - 2.0F, y - 2.0F, cardW + 4.0F, cardH + 4.0F,
                                    radius + 2.0F, 1.0F, 0xFF000000 | accentColor, 0.75F);
  }

  if (art) {
    RenderUtils::drawSoftShadow(artX, artY + 2.0F * scale, artSize, artSize, artR,
                                8.0F * scale, 0.35F);
    if (g_artTexture != 0 && media.valid) {
      glBindTexture(GL_TEXTURE_2D, g_artTexture);
      RenderUtils::drawTexturedRoundedRect(artX, artY, artSize, artSize, artR, 1.0F);
      glBindTexture(GL_TEXTURE_2D, 0);
      glDisable(GL_TEXTURE_2D);
    } else {
      RenderUtils::drawRoundedRect(artX, artY, artSize, artSize, artR,
                                   0xFF000000 | mixRgb(bgColor, accentColor, 0.22F), 1.0F);
      glDisable(GL_TEXTURE_2D);
      colorFrom(accentColor, 0.85F);
      iconNote(IconGrid{artX + artSize * 0.5F, artY + artSize * 0.5F,
                        artSize * 0.5F / 12.0F * 0.62F});
    }
    (void)artRound;
  }
  glDisable(GL_TEXTURE_2D);
  if (g_bgList != 0) {
    glEndList();
    g_bgKey = bgKey;
    g_bgListValid = true;
  }
  }

  const bool timelineHovered =
      cursorActive && media.durationMs > 0 && mx >= trackX - 8.0F * scale &&
      mx <= trackX + trackW + 8.0F * scale && my >= trackY - 7.0F * scale &&
      my <= trackY + trackH + 7.0F * scale;
  double fraction = 0.0;
  std::int64_t displayPositionMs = media.positionMs;
  if (media.durationMs > 0) {
    if (g_seeking && cursorActive && mx >= 0.0F) {
      fraction = std::clamp(static_cast<double>(mx - trackX) / static_cast<double>(trackW), 0.0, 1.0);
      displayPositionMs = static_cast<std::int64_t>(fraction * static_cast<double>(media.durationMs));
    } else {
      if (media.playing && media.sampledAtMs != 0) {
        const std::uint64_t now = GetTickCount64();
        if (now > media.sampledAtMs)
          displayPositionMs += static_cast<std::int64_t>(now - media.sampledAtMs);
      }
      displayPositionMs = std::clamp<std::int64_t>(displayPositionMs, 0, media.durationMs);
      fraction = std::clamp(static_cast<double>(displayPositionMs) /
                                static_cast<double>(media.durationMs), 0.0, 1.0);
    }
  }
  const bool hudShadow = style == kStyleHud;
  if (hudShadow && hover < 0.99F)
    RenderUtils::drawRoundedRect(trackX, trackY + 1.0F, trackW, trackH, trackH * 0.5F,
                                 0xFF000000, 0.35F * (1.0F - hover));
  RenderUtils::drawRoundedRect(trackX, trackY, trackW, trackH, trackH * 0.5F,
                               0xFFFFFFFF, hudShadow ? 0.30F : 0.16F);
  if (fraction > 0.001) {
    const float fillW = std::clamp(trackW * static_cast<float>(fraction), trackH, trackW);
    RenderUtils::drawRoundedRect(trackX, trackY, fillW, trackH, trackH * 0.5F,
                                 0xFF000000 | accentColor, 1.0F);
  }
  if ((timelineHovered || g_seeking) && media.canSeek) {
    const float thumbX = std::clamp(trackX + trackW * static_cast<float>(fraction), trackX, trackX + trackW);
    const float thumbR = (g_seeking ? 6.0F : 4.5F) * scale;
    glDisable(GL_TEXTURE_2D);
    glColor4f(0.0F, 0.0F, 0.0F, 0.30F);
    aaDisc(thumbX, trackY + trackH * 0.5F + 0.5F * scale, thumbR + 1.0F * scale);
    glColor4f(1.0F, 1.0F, 1.0F, 1.0F);
    aaDisc(thumbX, trackY + trackH * 0.5F, thumbR);
  }

  const std::string positionText = formatTime(displayPositionMs);
  const std::string durationText = formatTime(media.durationMs);
  if (showTimes && media.durationMs > 0) {
    const float timeTop = timesBelow ? timeCy - timeEm * 0.62F : timeCy - timeEm * 0.62F;
    g_regular.draw(trackX, timeTop, positionText, argb(subText, 1.0F), timeEm);
    const float durAlpha = 1.0F - g_volAnim;
    if (durAlpha > 0.01F)
      g_regular.draw(trackX + trackW - g_regular.width(durationText, timeEm), timeTop,
                     durationText, argb(subText, durAlpha), timeEm);
  }

  if (showVolume && g_volAnim > 0.01F) {
    float vol = std::clamp(media.volume, 0.0F, 1.0F);
    if (g_volDragging && mx >= 0.0F)
      vol = std::clamp((mx - volBarX) / volBarW, 0.0F, 1.0F);
    const float a = g_volAnim;
    glDisable(GL_TEXTURE_2D);
    colorFrom(subText, a);
    iconSpeaker(IconGrid{volIconX, volRowCy, 0.30F * scale}, vol, 1.2F * scale);
    RenderUtils::drawRoundedRect(volBarX, volRowCy - volBarH * 0.5F, volBarW,
                                 volBarH, volBarH * 0.5F, 0xFFFFFFFF, 0.16F * a);
    if (vol > 0.001F)
      RenderUtils::drawRoundedRect(volBarX, volRowCy - volBarH * 0.5F,
                                   std::max(volBarH, volBarW * vol), volBarH,
                                   volBarH * 0.5F, 0xFF000000 | accentColor, a);
    if (volHovered || g_volDragging) {
      glDisable(GL_TEXTURE_2D);
      glColor4f(1.0F, 1.0F, 1.0F, a);
      aaDisc(volBarX + volBarW * vol, volRowCy, (g_volDragging ? 4.5F : 3.5F) * scale);
    }
  }

  const float hitH = std::max(12.0F * scale, playR);
  auto hitButton = [&](const Button &button, bool enabled) {
    return enabled && controlsAlpha > 0.5F && cursorActive &&
           my >= buttonY - hitH && my <= buttonY + hitH &&
           mx >= button.x - button.half && mx <= button.x + button.half;
  };
  if (controlsAlpha > 0.01F) {
    const float thin = 1.8F * scale;
    const float extraA = 1.0F;
    auto tint = [&](bool enabled, bool active, float mult) {
      if (active) { colorFrom(accentColor, controlsAlpha); return; }
      colorFrom(textColor, (enabled ? 0.90F : 0.25F) * mult * controlsAlpha);
    };
    auto hoverPad = [&](const Button &b, bool enabled) {
      if (!hitButton(b, enabled)) return;
      glDisable(GL_TEXTURE_2D);
      glColor4f(1.0F, 1.0F, 1.0F, 0.10F * controlsAlpha);
      aaDisc(b.x, buttonY, 13.0F * scale);
    };
    if (showShuffle) {
      hoverPad(shuffleB, media.canShuffle);
      const bool on = media.canShuffle && media.shuffle;
      tint(media.canShuffle, on, extraA);
      iconShuffle(shuffleB.x, buttonY, iconS, thin);
      if (on) RenderUtils::drawCircle(shuffleB.x, buttonY + iconS + 4.0F * scale,
                                      1.6F * scale, 0xFF000000 | accentColor, controlsAlpha);
    }
    hoverPad(prevB, media.canPrevious);
    tint(media.canPrevious, false, 1.0F);
    iconSkip(prevB.x, buttonY, iconS, false);

    const bool playHovered = hitButton(playB, media.canPlayPause);
    const float pr = playR * (playHovered ? 1.06F : 1.0F);
    glDisable(GL_TEXTURE_2D);
    colorFrom(textColor, (media.canPlayPause ? 1.0F : 0.35F) * controlsAlpha);
    aaDisc(playB.x, buttonY, pr);
    colorFrom(mixRgb(bgColor, 0x000000, 0.35F), controlsAlpha);
    if (media.playing) iconPause(playB.x, buttonY, iconS);
    else iconPlay(playB.x, buttonY, iconS);

    hoverPad(nextB, media.canNext);
    tint(media.canNext, false, 1.0F);
    iconSkip(nextB.x, buttonY, iconS, true);

    if (showRepeat) {
      hoverPad(repeatB, media.canRepeat);
      const bool on = media.canRepeat && media.repeatMode != 0;
      tint(media.canRepeat, on, extraA);
      iconRepeat(repeatB.x, buttonY, iconS, thin);
      if (on) RenderUtils::drawCircle(repeatB.x, buttonY + iconS + 4.0F * scale,
                                      1.6F * scale, 0xFF000000 | accentColor, controlsAlpha);
      if (media.canRepeat && media.repeatMode == 1)
        g_bold.draw(repeatB.x + iconS * 0.55F, buttonY - iconS * 1.25F, "1",
                    argb(accentColor, controlsAlpha), 7.0F * scale);
    }
    glDisable(GL_TEXTURE_2D);
  }

  const std::string title = media.valid ? media.title : std::string("Nothing playing");
  std::string artist = media.valid ? media.artist : std::string("Start a player to see it here");
  if (artistWithTime && media.valid && media.durationMs > 0)
    artist += (artist.empty() ? "" : "  \xC2\xB7  ") + positionText + " / " + durationText;
  const std::string visibleArtist = elide(g_regular, artist, textW, artistEm);
  auto drawLine = [&](const CardFont &font, float lx, float top, const std::string &s,
                      DWORD rgb, float em) {
    if (hudShadow) {
      const float sh = std::max(1.0F, 1.0F * scale);
      font.draw(lx + sh, top + sh, s, argb(0x000000, 0.55F * (1.0F - hover * 0.6F)), em);
    }
    font.draw(lx, top, s, argb(rgb, 1.0F), em);
  };

  const float fullTitleW = g_bold.width(title, titleEm);
  if (media.valid && fullTitleW > textW + 1.0F) {
    if (title != g_marqueeTitle) {
      g_marqueeTitle = title;
      g_marqueeStart = nowSeconds();
    }
    const float overflow = fullTitleW - textW;
    const double speed = 26.0 * scale;
    const double hold = 1.8;
    const double travel = overflow / speed;
    const double cycle = 2.0 * (hold + travel);
    const double t = std::fmod(nowSeconds() - g_marqueeStart, cycle);
    float offset = 0.0F;
    if (t < hold) offset = 0.0F;
    else if (t < hold + travel) offset = static_cast<float>((t - hold) * speed);
    else if (t < 2.0 * hold + travel) offset = overflow;
    else offset = overflow - static_cast<float>((t - 2.0 * hold - travel) * speed);

    GLint vp[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, vp);
    const float clipTop = titleTop - 4.0F * scale;
    const float clipH = titleEm * 1.8F;
    glEnable(GL_SCISSOR_TEST);
    glScissor(static_cast<GLint>(textX), static_cast<GLint>(vp[3] - (clipTop + clipH)),
              static_cast<GLsizei>(std::max(0.0F, textW)), static_cast<GLsizei>(clipH));
    drawLine(g_bold, textX - offset, titleTop, title, textColor, titleEm);
    glDisable(GL_SCISSOR_TEST);
  } else {
    const std::string visibleTitle = elide(g_bold, title, textW, titleEm);
    const float tx = centerText ? textX + (textW - g_bold.width(visibleTitle, titleEm)) * 0.5F : textX;
    drawLine(g_bold, tx, titleTop, visibleTitle, textColor, titleEm);
  }
  {
    const float ax = centerText ? textX + (textW - g_regular.width(visibleArtist, artistEm)) * 0.5F : textX;
    drawLine(g_regular, ax, artistTop, visibleArtist, hudShadow ? mixRgb(textColor, 0x000000, 0.12F) : subText,
             artistEm);
  }

  glPopAttrib();
  glMatrixMode(GL_MODELVIEW);
  glPopMatrix();
  glMatrixMode(GL_PROJECTION);
  glPopMatrix();
  glMatrixMode(GL_MODELVIEW);

  if (!cursorActive || mx < 0.0F || GetForegroundWindow() != window) {
    g_previousMouseDown = false;
    g_dragging = false;
    g_seeking = false;
    g_volDragging = false;
    return;
  }

  const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
  const bool pressed = down && !g_previousMouseDown;
  const bool inside = cardHovered;

  if (pressed && inside) {
    if (volHovered && g_volAnim > 0.5F) {
      g_volDragging = true;
      Media::setVolume(std::clamp((mx - volBarX) / volBarW, 0.0F, 1.0F));
      g_lastVolSend = GetTickCount64();
    } else if (timelineHovered && media.canSeek && media.durationMs > 0) {
      g_seeking = true;
      const double seekFraction = std::clamp(
          static_cast<double>(mx - trackX) / static_cast<double>(trackW), 0.0, 1.0);
      Media::seekTo(static_cast<std::int64_t>(
          std::llround(seekFraction * static_cast<double>(media.durationMs))));
      g_lastSeekSend = GetTickCount64();
    } else if (showShuffle && hitButton(shuffleB, media.canShuffle)) Media::toggleShuffle();
    else if (hitButton(prevB, media.canPrevious)) Media::previous();
    else if (hitButton(playB, media.canPlayPause)) Media::togglePlayPause();
    else if (hitButton(nextB, media.canNext)) Media::next();
    else if (showRepeat && hitButton(repeatB, media.canRepeat)) Media::cycleRepeat();
    else {
      g_dragging = true;
      g_dragOffsetX = mx - x;
      g_dragOffsetY = my - y;
    }
  }

  if (down && g_seeking && media.durationMs > 0) {
    const double seekFraction = std::clamp(
        static_cast<double>(mx - trackX) / static_cast<double>(trackW), 0.0, 1.0);
    const std::int64_t targetPos = static_cast<std::int64_t>(
        std::llround(seekFraction * static_cast<double>(media.durationMs)));
    const std::uint64_t nowTicks = GetTickCount64();
    if (nowTicks - g_lastSeekSend >= 35) {
      g_lastSeekSend = nowTicks;
      Media::seekTo(targetPos);
    }
  }

  if (down && g_volDragging) {
    const std::uint64_t nowTicks = GetTickCount64();
    if (nowTicks - g_lastVolSend >= 30) {
      g_lastVolSend = nowTicks;
      Media::setVolume(std::clamp((mx - volBarX) / volBarW, 0.0F, 1.0F));
    }
  }

  if (down && g_dragging) {
    float newX = (mx - g_dragOffsetX) / static_cast<float>(screenWidth);
    float newY = (my - g_dragOffsetY) / static_cast<float>(screenHeight);
    newX = std::clamp(newX, 0.0F, 1.0F - (cardW / static_cast<float>(screenWidth)));
    newY = std::clamp(newY, 0.0F, 1.0F - (cardH / static_cast<float>(screenHeight)));
    Config::setMediaOverlayX(newX);
    Config::setMediaOverlayY(newY);
  }

  if (!down) {
    if (g_seeking && media.durationMs > 0) {
      const double seekFraction = std::clamp(
          static_cast<double>(mx - trackX) / static_cast<double>(trackW), 0.0, 1.0);
      Media::seekTo(static_cast<std::int64_t>(
          std::llround(seekFraction * static_cast<double>(media.durationMs))));
    }
    if (g_volDragging)
      Media::setVolume(std::clamp((mx - volBarX) / volBarW, 0.0F, 1.0F));
    g_volDragging = false;
    g_seeking = false;
    g_dragging = false;
  }
  g_previousMouseDown = down;
}

void shutdown() {
  if (g_artTexture != 0) {
    glDeleteTextures(1, &g_artTexture);
    g_artTexture = 0;
  }
  g_artVersion = 0;
  if (g_shuffleTexture != 0) glDeleteTextures(1, &g_shuffleTexture);
  if (g_repeatTexture != 0) glDeleteTextures(1, &g_repeatTexture);
  g_shuffleTexture = 0;
  g_repeatTexture = 0;
  g_controlIconsAttempted = false;
  if (g_bgList != 0) glDeleteLists(g_bgList, 1);
  g_bgList = 0;
  g_bgListValid = false;
  g_bold.release();
  g_regular.release();
  g_previousMouseDown = false;
  g_dragging = false;
  g_seeking = false;
}

} // namespace Render::MediaOverlay
