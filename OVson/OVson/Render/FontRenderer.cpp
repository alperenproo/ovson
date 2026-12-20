#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "FontRenderer.h"
#include "../resource.h"
#include "../Utils/Logger.h"
#include <Windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace {

constexpr int kFirst = 32;   // ' '
constexpr int kLast = 126;   // '~'
constexpr int kAscii = kLast - kFirst + 1;
constexpr wchar_t kExtra[] = L"\x00C7\x00E7\x011E\x011F\x0130\x0131\x00D6\x00F6\x015E\x015F\x00DC\x00FC"
                             L"\x00C4\x00E4\x00DF\x00C9\x00E9\x00E8\x00EA\x00E0\x00E1\x00E2\x00EE\x00FB\x00ED\x00F3\x00FA\x00F1";
constexpr int kCount = kAscii + (int)(sizeof(kExtra) / sizeof(wchar_t)) - 1;

inline wchar_t charOf(int glyph) {
  return glyph < kAscii ? (wchar_t)(kFirst + glyph) : kExtra[glyph - kAscii];
}

inline int glyphOf(uint32_t c) {
  if (c >= kFirst && c <= kLast) return (int)c - kFirst;
  for (int i = kAscii; i < kCount; ++i)
    if ((uint32_t)kExtra[i - kAscii] == c) return i;
  return -1;
}

inline int nextGlyph(const std::string &t, size_t &i) {
  const unsigned char c = (unsigned char)t[i];
  if (c < 0x80) return glyphOf(c);
  if (c < 0xC2 || c > 0xDF || i + 1 >= t.size() || ((unsigned char)t[i + 1] & 0xC0) != 0x80) return -1;
  ++i;
  return glyphOf((c & 0x1Fu) << 6 | ((unsigned char)t[i] & 0x3Fu));
}
constexpr int kRefPx = 256;

struct FaceInfo {
  const char *family;
  const char *gdiFace;
  int weight;
  int resourceId;
};

const FaceInfo kFaces[] = {
    {"Outfit", "Outfit Medium", FW_MEDIUM, IDR_FONT_OUTFIT},
    {"Inter", "Inter Medium", FW_MEDIUM, IDR_FONT_INTER},
    {"Geist", "Geist Medium", FW_MEDIUM, IDR_FONT_GEIST},
    {"Manrope", "Manrope Medium", FW_MEDIUM, IDR_FONT_MANROPE},
    {"Plus Jakarta Sans", "Plus Jakarta Sans Medium", FW_MEDIUM, IDR_FONT_JAKARTA},
    {"Segoe UI", "Segoe UI", FW_SEMIBOLD, 0},
};

const FaceInfo &faceFor(const std::string &family) {
  for (const auto &f : kFaces)
    if (family == f.family) return f;
  return kFaces[0];
}

struct Glyph {
  float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
  int w = 0, h = 0;
  int originX = 0;
  int originY = 0;
};

struct Atlas {
  int px = 0;
  GLuint tex = 0;
  float capPx = 0.0f;
  Glyph glyphs[kCount];
};

struct Shared {
  std::string family = "Outfit";
  float pixelScale = 1.0f;
  int generation = 1;
  int builtGeneration = 0;
  int atlasGeneration = 0;
  bool fontsRegistered = false;
  float adv32[kCount] = {};
  std::unordered_map<uint32_t, float> kern32;
  std::unordered_map<int, Atlas *> atlases;
};

Shared &S() {
  static Shared s;
  return s;
}

void registerEmbeddedFonts() {
  Shared &s = S();
  if (s.fontsRegistered) return;
  s.fontsRegistered = true;
  HMODULE mod = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCSTR>(&registerEmbeddedFonts), &mod);
  if (!mod) return;
  for (const auto &f : kFaces) {
    if (!f.resourceId) continue;
    HRSRC res = FindResourceA(mod, MAKEINTRESOURCEA(f.resourceId), MAKEINTRESOURCEA(10));
    if (!res) continue;
    HGLOBAL h = LoadResource(mod, res);
    const DWORD size = SizeofResource(mod, res);
    void *data = h ? LockResource(h) : nullptr;
    if (!data || !size) continue;
    DWORD installed = 0;
    AddFontMemResourceEx(data, size, nullptr, &installed);
  }
}

HFONT createFont(const FaceInfo &f, int px) {
  return CreateFontA(-px, 0, 0, 0, f.weight, FALSE, FALSE, FALSE, ANSI_CHARSET,
                     OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                     DEFAULT_PITCH | FF_SWISS, f.gdiFace);
}

void freeAtlases() {
  Shared &s = S();
  for (auto &kv : s.atlases) {
    if (kv.second->tex) glDeleteTextures(1, &kv.second->tex);
    delete kv.second;
  }
  s.atlases.clear();
}

void buildMetrics() {
  Shared &s = S();
  if (s.builtGeneration == s.generation) return;
  registerEmbeddedFonts();
  s.kern32.clear();
  const FaceInfo &f = faceFor(s.family);
  HDC dc = CreateCompatibleDC(nullptr);
  HFONT font = createFont(f, kRefPx);
  HGDIOBJ old = SelectObject(dc, font);
  const float k = 32.0f / (float)kRefPx;
  for (int i = 0; i < kCount; ++i) {
    const wchar_t c = charOf(i);
    ABCFLOAT abc;
    SIZE sz;
    if (GetCharABCWidthsFloatW(dc, c, c, &abc)) {
      s.adv32[i] = (abc.abcfA + abc.abcfB + abc.abcfC) * k;
    } else {
      GetTextExtentPoint32W(dc, &c, 1, &sz);
      s.adv32[i] = sz.cx * k;
    }
  }
  const DWORD pairs = GetKerningPairsW(dc, 0, nullptr);
  if (pairs > 0) {
    std::vector<KERNINGPAIR> kp(pairs);
    GetKerningPairsW(dc, pairs, kp.data());
    for (const auto &p : kp) {
      const int left = glyphOf(p.wFirst), right = glyphOf(p.wSecond);
      if (left < 0 || right < 0 || p.iKernAmount == 0) continue;
      s.kern32[(uint32_t)left << 16 | (uint32_t)right] = p.iKernAmount * k;
    }
  }
  SelectObject(dc, old);
  DeleteObject(font);
  DeleteDC(dc);
  s.builtGeneration = s.generation;
}

Atlas *atlasFor(int px) {
  Shared &s = S();
  buildMetrics();
  if (s.atlasGeneration != s.generation) {
    freeAtlases();
    s.atlasGeneration = s.generation;
  }
  auto it = s.atlases.find(px);
  if (it != s.atlases.end()) return it->second;

  Atlas *a = new Atlas();
  a->px = px;
  const FaceInfo &f = faceFor(s.family);
  HDC dc = CreateCompatibleDC(nullptr);
  HFONT font = createFont(f, px);
  HGDIOBJ old = SelectObject(dc, font);

  {
    char got[64] = {0};
    GetTextFaceA(dc, sizeof(got), got);
    static int s_warned = 0;
    if (_stricmp(got, f.gdiFace) != 0 && s_warned < 3) {
      ++s_warned;
      Logger::error("[FontRenderer] requested '%s' but GDI selected '%s'", f.gdiFace, got);
    }
  }
  a->capPx = px * 0.70f;

  const MAT2 identity = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
  const int texW = px > 40 ? 1024 : 512;
  const int texH = px > 80 ? 2048 : px > 40 ? 1024 : 512;
  std::vector<unsigned char> alpha((size_t)texW * texH, 0);
  int penX = 1, penY = 1, rowH = 0;
  std::vector<unsigned char> buf;

  static unsigned char kCoverageLut[65];
  static bool s_lutReady = false;
  if (!s_lutReady) {
    for (int v = 0; v <= 64; ++v)
      kCoverageLut[v] = (unsigned char)std::lround(255.0 * std::pow(v / 64.0, 1.3));
    s_lutReady = true;
  }

  for (int i = 0; i < kCount; ++i) {
    Glyph &g = a->glyphs[i];
    GLYPHMETRICS gm;
    const UINT ch = (UINT)charOf(i);
    DWORD need = GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &identity);
    if (need == GDI_ERROR || need == 0) continue;  // e.g. space
    buf.assign(need, 0);
    if (GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &gm, need, buf.data(), &identity) == GDI_ERROR)
      continue;
    const int w = (int)gm.gmBlackBoxX, h = (int)gm.gmBlackBoxY;
    const int pitch = (w + 3) & ~3;
    if (penX + w + 1 > texW) { penX = 1; penY += rowH + 1; rowH = 0; }
    if (penY + h + 1 > texH) break;
    for (int yy = 0; yy < h; ++yy)
      for (int xx = 0; xx < w; ++xx) {
        const int v = buf[(size_t)yy * pitch + xx];  // 0..64
        alpha[(size_t)(penY + yy) * texW + penX + xx] = kCoverageLut[v];
      }
    g.w = w;
    g.h = h;
    g.originX = gm.gmptGlyphOrigin.x;
    g.originY = gm.gmptGlyphOrigin.y;
    g.u0 = (float)penX / texW;
    g.v0 = (float)penY / texH;
    g.u1 = (float)(penX + w) / texW;
    g.v1 = (float)(penY + h) / texH;
    penX += w + 1;
    rowH = (std::max)(rowH, h);
  }
  SelectObject(dc, old);
  DeleteObject(font);
  DeleteDC(dc);

  {
    const Glyph &h = a->glyphs['H' - kFirst];
    if (h.h > 0 && h.originY > 0) a->capPx = (float)h.originY;
  }

  std::vector<unsigned char> rgba((size_t)texW * texH * 4);
  for (size_t p = 0; p < alpha.size(); ++p) {
    rgba[p * 4 + 0] = rgba[p * 4 + 1] = rgba[p * 4 + 2] = 255;
    rgba[p * 4 + 3] = alpha[p];
  }
  GLint prev = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
  glGenTextures(1, &a->tex);
  glBindTexture(GL_TEXTURE_2D, a->tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texW, texH, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, rgba.data());
  glBindTexture(GL_TEXTURE_2D, (GLuint)prev);

  s.atlases[px] = a;
  return a;
}

inline float kernBetween(int a, int b) {
  if (a < 0 || b < 0) return 0.0f;
  const auto &m = S().kern32;
  auto it = m.find((uint32_t)a << 16 | (uint32_t)b);
  return it == m.end() ? 0.0f : it->second;
}

bool colorFromCode(char code, uint32_t base, uint32_t &out) {
  switch (code) {
  case '0': out = 0xFF000000; return true;
  case '1': out = 0xFF0000AA; return true;
  case '2': out = 0xFF00AA00; return true;
  case '3': out = 0xFF00AAAA; return true;
  case '4': out = 0xFFAA0000; return true;
  case '5': out = 0xFFAA00AA; return true;
  case '6': out = 0xFFFFAA00; return true;
  case '7': out = 0xFFAAAAAA; return true;
  case '8': out = 0xFF555555; return true;
  case '9': out = 0xFF5555FF; return true;
  case 'a': out = 0xFF55FF55; return true;
  case 'b': out = 0xFF55FFFF; return true;
  case 'c': out = 0xFFFF5555; return true;
  case 'd': out = 0xFFFF55FF; return true;
  case 'e': out = 0xFFFFFF55; return true;
  case 'f': out = 0xFFFFFFFF; return true;
  case 'r': out = base; return true;
  default: return false;
  }
}

} // namespace


FontRenderer::FontRenderer() : m_initialized(false) {}
FontRenderer::~FontRenderer() {}

bool FontRenderer::init(HDC) {
  m_initialized = true;
  return true;
}

void FontRenderer::setFace(const std::string &family) {
  Shared &s = S();
  const std::string resolved = faceFor(family).family;
  if (resolved == s.family) return;
  s.family = resolved;
  ++s.generation;
}

const std::string &FontRenderer::getFace() { return S().family; }

std::string FontRenderer::gdiFaceFor(const std::string &family, int *weight,
                                     bool *embedded) {
  registerEmbeddedFonts();
  const FaceInfo &f = faceFor(family);
  if (weight) *weight = f.weight;
  if (embedded) *embedded = f.resourceId != 0;
  return f.gdiFace;
}

void FontRenderer::setPixelScale(float p) { S().pixelScale = (p > 0.05f) ? p : 1.0f; }
float FontRenderer::getPixelScale() { return S().pixelScale; }

float FontRenderer::getCharWidth(char c) const {
  buildMetrics();
  const unsigned char u = (unsigned char)c;
  if (u < kFirst || u > kLast) return 8.0f;
  return S().adv32[u - kFirst];
}

float FontRenderer::getStringWidth(const std::string &text) {
  buildMetrics();
  const Shared &s = S();
  float w = 0.0f;
  int prev = -1;
  for (size_t i = 0; i < text.size(); ++i) {
    unsigned char ch = (unsigned char)text[i];
    if (ch == 0xC2 && i + 1 < text.size() && (unsigned char)text[i + 1] == 0xA7) {
      i += 2;
      continue;
    }
    if ((ch == 0xA7 || ch == '&') && i + 1 < text.size()) {
      uint32_t dummy;
      if (colorFromCode((char)tolower((unsigned char)text[i + 1]), 0, dummy)) {
        ++i;
        continue;
      }
    }
    const int glyph = nextGlyph(text, i);
    if (glyph < 0) continue;
    w += s.adv32[glyph] + kernBetween(prev, glyph);
    prev = glyph;
  }
  return w * 0.5f;
}

void FontRenderer::drawString(float x, float y, const std::string &text,
                              uint32_t color, float scale) {
  if (text.empty() || scale <= 0.0f) return;
  const Shared &s0 = S();
  const float ps = s0.pixelScale;
  const int px = std::clamp((int)std::lround(32.0f * scale * ps), 6, 120);
  Atlas *a = atlasFor(px);
  if (!a || !a->tex) return;
  const Shared &s = S();

  float baseA = ((color >> 24) & 0xFF) / 255.0f;
  if (baseA == 0.0f) baseA = 1.0f;
  auto setColor = [&](uint32_t c, float aOverride) {
    float aa = ((c >> 24) & 0xFF) / 255.0f;
    if (aa == 0.0f) aa = aOverride;
    glColor4f(((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f,
              (c & 0xFF) / 255.0f, aa);
  };

  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, a->tex);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  setColor(color, baseA);

  const float inv = 1.0f / ps;
  const float baselinePx = std::round((y + 23.5f * scale) * ps + a->capPx * 0.5f);
  float penPx = x * ps;
  const float advScale = scale * ps;

  glBegin(GL_QUADS);
  int prev = -1;
  for (size_t k = 0; k < text.size(); ++k) {
    unsigned char ch = (unsigned char)text[k];
    if (ch == 0xC2 && k + 2 < text.size() && (unsigned char)text[k + 1] == 0xA7) {
      uint32_t c;
      if (colorFromCode((char)tolower((unsigned char)text[k + 2]), color, c))
        setColor(c, baseA);
      k += 2;
      continue;
    }
    if ((ch == 0xA7 || ch == '&') && k + 1 < text.size()) {
      uint32_t c;
      if (colorFromCode((char)tolower((unsigned char)text[k + 1]), color, c)) {
        setColor(c, baseA);
        ++k;
        continue;
      }
    }
    const int glyph = nextGlyph(text, k);
    if (glyph < 0) continue;
    penPx += kernBetween(prev, glyph) * advScale;
    const Glyph &g = a->glyphs[glyph];
    if (g.w > 0 && g.h > 0) {
      const float gx = std::round(penPx + g.originX);
      const float gy = baselinePx - g.originY;
      const float x0 = gx * inv, y0 = gy * inv;
      const float x1 = (gx + g.w) * inv, y1 = (gy + g.h) * inv;
      glTexCoord2f(g.u0, g.v0); glVertex2f(x0, y0);
      glTexCoord2f(g.u1, g.v0); glVertex2f(x1, y0);
      glTexCoord2f(g.u1, g.v1); glVertex2f(x1, y1);
      glTexCoord2f(g.u0, g.v1); glVertex2f(x0, y1);
    }
    penPx += s.adv32[glyph] * advScale;
    prev = glyph;
  }
  glEnd();

  glDisable(GL_TEXTURE_2D);
  glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}
