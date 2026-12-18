#include "NotificationManager.h"
#include "../Config/Config.h"
#include "../Utils/GlGuard.h"
#include "../Utils/Timer.h"
#include "FontRenderer.h"
#include "RenderHook.h"
#include "RenderUtils.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>
#include <Windows.h>
#include <gl/GL.h>


namespace Render {

static FontRenderer g_notifyFont;

static uint32_t applyAlpha(uint32_t color, float alpha) {
  uint8_t a = (uint8_t)(((color >> 24) & 0xFF) * alpha);
  return (uint32_t)((a << 24) | (color & 0x00FFFFFF));
}

NotificationManager *NotificationManager::getInstance() {
  static NotificationManager s_instance;
  return &s_instance;
}

DWORD Notification::getTitleColor() const {
  switch (type) {
  case NotificationType::Success:
    return 0xFF34D399;
  case NotificationType::Error:
    return 0xFFF87171;
  case NotificationType::Warning:
    return 0xFFFBBF24;
  case NotificationType::Info:
    return Config::getThemeColor() | 0xFF000000;
  default:
    return 0xFFFFFFFF;
  }
}

DWORD Notification::getBodyColor() const {
  return 0xFFE0E0E0;
}

void NotificationManager::add(const std::string &title,
                              const std::string &message, NotificationType type,
                              float duration, std::size_t maximumVisible) {
  std::lock_guard<std::mutex> lock(m_mutex);

  const std::size_t limit = std::clamp<std::size_t>(maximumVisible, 1, 20);
  while (m_notifications.size() >= limit) {
    m_notifications.erase(m_notifications.begin());
  }

  Notification n;
  n.title = title;
  n.message = message;
  n.type = type;
  n.duration = std::clamp(duration, 0.5f, 30.0f);
  n.timer = 0.0f;
  n.slideAnim = 0.0f;
  m_notifications.push_back(n);

}

void NotificationManager::addRich(
    const std::string &title,
    const std::vector<NotificationSegment> &segments, NotificationType type,
    float duration, std::size_t maximumVisible) {
  std::string plain;
  std::vector<NotificationSegment> bounded;
  bounded.reserve(std::min<std::size_t>(segments.size(), 16));
  for (std::size_t i = 0; i < segments.size() && i < 16; ++i) {
    NotificationSegment segment = segments[i];
    segment.text = segment.text.substr(0, 128);
    plain += segment.text;
    bounded.push_back(std::move(segment));
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  const std::size_t limit = std::clamp<std::size_t>(maximumVisible, 1, 20);
  while (m_notifications.size() >= limit)
    m_notifications.erase(m_notifications.begin());
  Notification notification;
  notification.title = title.substr(0, 128);
  notification.message = plain.substr(0, 512);
  notification.type = type;
  notification.duration = std::clamp(duration, 0.5f, 30.0f);
  notification.timer = 0.0f;
  notification.slideAnim = 0.0f;
  notification.segments = std::move(bounded);
  m_notifications.push_back(std::move(notification));
}

static float easeOutCubic(float x) {
  if (x < 0) x = 0;
  if (x > 1) x = 1;
  float u = 1.0f - x;
  return 1.0f - u * u * u;
}

static float easeInCubic(float x) {
  if (x < 0) x = 0;
  if (x > 1) x = 1;
  return x * x * x;
}


namespace {
constexpr float kBodyMaxWidth = 420.0f;
constexpr std::size_t kMaxBodyLines = 3;
constexpr float kLineHeight = 14.0f;

using Line = std::vector<Render::NotificationSegment>;

void pushPiece(std::vector<Line> &lines, Line &current, float &width,
               const std::string &text, DWORD color, float pieceWidth) {
  if (text.empty()) return;
  if (pieceWidth > kBodyMaxWidth) {
    const float perChar = pieceWidth / static_cast<float>(text.size());
    const std::size_t fits =
        perChar > 0.0f ? static_cast<std::size_t>(kBodyMaxWidth / perChar) : text.size();
    if (fits > 0 && fits < text.size()) {
      pushPiece(lines, current, width, text.substr(0, fits), color, fits * perChar);
      pushPiece(lines, current, width, text.substr(fits), color,
                pieceWidth - fits * perChar);
      return;
    }
  }
  if (!current.empty() && width + pieceWidth > kBodyMaxWidth) {
    lines.push_back(current);
    current.clear();
    width = 0.0f;
  }
  if (!current.empty() && current.back().color == color)
    current.back().text += text;
  else
    current.push_back(Render::NotificationSegment{text, color});
  width += pieceWidth;
}

std::vector<Line> wrapSegments(const std::vector<Render::NotificationSegment> &segments) {
  std::vector<Line> lines;
  Line current;
  float width = 0.0f;

  for (const auto &segment : segments) {
    const float whole = g_notifyFont.getStringWidth(segment.text);
    if (width + whole <= kBodyMaxWidth || segment.text.find(' ') == std::string::npos) {
      pushPiece(lines, current, width, segment.text, segment.color, whole);
      continue;
    }
    std::size_t start = 0;
    while (start < segment.text.size()) {
      std::size_t space = segment.text.find(' ', start);
      const std::size_t end = space == std::string::npos ? segment.text.size() : space + 1;
      const std::string word = segment.text.substr(start, end - start);
      pushPiece(lines, current, width, word, segment.color,
                g_notifyFont.getStringWidth(word));
      start = end;
    }
  }
  if (!current.empty()) lines.push_back(current);
  if (lines.empty()) lines.push_back(Line{});

  if (lines.size() > kMaxBodyLines) {
    lines.resize(kMaxBodyLines);
    if (!lines.back().empty()) lines.back().back().text += "...";
  }
  return lines;
}
} // namespace

void NotificationManager::render(HDC hdc) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_notifications.empty())
    return;

  GlGuard::GlTextureGuard _gTex;

  if (!m_fontInit || !g_notifyFont.isInitialized()) {
    if (g_notifyFont.init(hdc)) {
      m_fontInit = true;
      OutputDebugStringA("[OVson] Notification Font Initialized\n");
    } else {
      return;
    }
  }

  float dt = RenderHook::getDelta();

  GlGuard::GlAttribGuard  _gAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT |
                                    GL_DEPTH_BUFFER_BIT | GL_SCISSOR_BIT |
                                    GL_TEXTURE_BIT | GL_CURRENT_BIT);

  glDisable(GL_TEXTURE_2D);
  glDisable(GL_LIGHTING);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_ALPHA_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_CULL_FACE);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

  HWND hwnd = WindowFromDC(hdc);
  if (!hwnd)
    hwnd = GetActiveWindow();

  RECT rect = {0};
  if (hwnd)
    GetClientRect(hwnd, &rect);
  float sw = (float)(rect.right - rect.left);
  float sh = (float)(rect.bottom - rect.top);

  if (sw <= 0 || sh <= 0) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    sw = (float)vp[2];
    sh = (float)vp[3];
  }

  if (sw <= 0 || sh <= 0) {
    return;
  }

  GlGuard::GlMatrixGuard  _gPr(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, sw, sh, 0, -1, 1);

  GlGuard::GlMatrixGuard  _gMv(GL_MODELVIEW);
  glLoadIdentity();

  const float padding    = 22.0f;
  const float radius     = 10.0f;
  const float iconCx     = 26.0f;
  const float textPadL   = 46.0f;
  const float titleScale = 0.48f;
  const float bodyScale  = 0.43f;
  const float bodyFactor = bodyScale / 0.5f;
  const float titleCy    = 22.0f;
  const float bodyCy0    = 40.0f;
  const float bodyLineH  = 15.0f;
  const float gap        = 10.0f;
  const float revealDur  = 0.35f;
  const float hideDur    = 0.30f;
  auto textTop = [](float cy, float s) { return std::round(cy - 23.5f * s); };

  float yPos = sh - padding;

  for (auto it = m_notifications.begin(); it != m_notifications.end();) {
    float titleW = g_notifyFont.getStringWidth(it->title) * (titleScale / 0.5f);
    const std::vector<Render::NotificationSegment> body =
        it->segments.empty()
            ? std::vector<Render::NotificationSegment>{{it->message, 0xFFA8ADB8}}
            : it->segments;
    const std::vector<Line> bodyLines = wrapSegments(body);
    float msgW = 0.0f;
    for (const auto &line : bodyLines) {
      float lineW = 0.0f;
      for (const auto &segment : line)
        lineW += g_notifyFont.getStringWidth(segment.text) * bodyFactor;
      if (lineW > msgW) msgW = lineW;
    }
    const float notifH = bodyCy0 + static_cast<float>(bodyLines.size() - 1) * bodyLineH + 18.0f;
    float maxContentW = (titleW > msgW) ? titleW : msgW;
    float notifW = textPadL + maxContentW + 20.0f;
    if (notifW < 280.0f) notifW = 280.0f;
    if (notifW > 460.0f) notifW = 460.0f;

    it->timer += dt;

    float life = it->timer / it->duration;
    float alpha = 1.0f;
    float slide = 1.0f;
    float scale = 1.0f;

    if (it->timer < revealDur) {
      float t = it->timer / revealDur;
      slide = easeOutCubic(t);
      alpha = easeOutCubic(t);
      scale = 0.96f + 0.04f * easeOutCubic(t);
    } else if (it->timer > it->duration - hideDur) {
      float t = (it->duration - it->timer) / hideDur;
      slide = 1.0f - easeInCubic(1.0f - t);
      alpha = t;
      scale = 0.96f + 0.04f * t;
    }

    if (it->timer >= it->duration) {
      it = m_notifications.erase(it);
      continue;
    }

    const float restX = sw - notifW - padding;
    float x = restX + (1.0f - slide) * 40.0f;
    yPos -= notifH;
    float y = yPos;

    float drawW = notifW * scale;
    float drawH = notifH * scale;
    float drawX = x + (notifW - drawW);
    float drawY = y + (notifH - drawH) / 2.0f;

    const DWORD accent = it->getTitleColor() | 0xFF000000;

    glDisable(GL_TEXTURE_2D);

    RenderUtils::drawRoundedRect(drawX - 6.0f, drawY - 3.0f, drawW + 12.0f,
                                 drawH + 12.0f, radius + 5.0f, 0xFF000000,
                                 0.08f * alpha);
    RenderUtils::drawRoundedRect(drawX - 3.0f, drawY - 1.0f, drawW + 6.0f,
                                 drawH + 6.0f, radius + 2.5f, 0xFF000000,
                                 0.16f * alpha);
    RenderUtils::drawRoundedRect(drawX - 1.0f, drawY + 1.0f, drawW + 2.0f,
                                 drawH + 2.0f, radius + 1.0f, 0xFF000000,
                                 0.26f * alpha);
    RenderUtils::drawGlow(drawX, drawY, drawW, drawH, radius, accent,
                          0.07f * alpha);

    RenderUtils::drawRoundedRect(drawX, drawY, drawW, drawH, radius,
                                 0xFF0D0E12, 0.95f * alpha);
    RenderUtils::drawRoundedOutline(drawX, drawY, drawW, drawH, radius, 1.0f,
                                    0xFFFFFFFF, 0.07f * alpha);

    RenderUtils::drawGlow(drawX + 5.0f, drawY + 12.0f, 2.5f, drawH - 24.0f,
                          1.25f, accent, 0.20f * alpha);
    RenderUtils::drawRoundedRect(drawX + 5.0f, drawY + 12.0f, 2.5f,
                                 drawH - 24.0f, 1.25f, accent, alpha);

    const float bx = drawX + iconCx;
    const float by = drawY + titleCy;
    RenderUtils::drawCircle(bx, by, 10.0f, accent, 0.16f * alpha);
    {
      glDisable(GL_TEXTURE_2D);
      glEnable(GL_LINE_SMOOTH);
      glEnable(GL_POINT_SMOOTH);
      glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
      glLineWidth(1.8f);
      glPointSize(2.4f);
      const float r = ((accent >> 16) & 0xFF) / 255.0f;
      const float g = ((accent >> 8) & 0xFF) / 255.0f;
      const float b = (accent & 0xFF) / 255.0f;
      glColor4f(r, g, b, alpha);
      switch (it->type) {
      case NotificationType::Success:
        glBegin(GL_LINE_STRIP);
        glVertex2f(bx - 4.0f, by + 0.2f);
        glVertex2f(bx - 1.2f, by + 3.0f);
        glVertex2f(bx + 4.2f, by - 3.2f);
        glEnd();
        break;
      case NotificationType::Error:
        glBegin(GL_LINES);
        glVertex2f(bx - 3.4f, by - 3.4f); glVertex2f(bx + 3.4f, by + 3.4f);
        glVertex2f(bx + 3.4f, by - 3.4f); glVertex2f(bx - 3.4f, by + 3.4f);
        glEnd();
        break;
      case NotificationType::Warning:
        glBegin(GL_LINES);
        glVertex2f(bx, by - 4.5f); glVertex2f(bx, by + 1.2f);
        glEnd();
        glBegin(GL_POINTS);
        glVertex2f(bx, by + 4.2f);
        glEnd();
        break;
      default:
        glBegin(GL_LINES);
        glVertex2f(bx, by - 1.2f); glVertex2f(bx, by + 4.5f);
        glEnd();
        glBegin(GL_POINTS);
        glVertex2f(bx, by - 4.2f);
        glEnd();
        break;
      }
      glDisable(GL_POINT_SMOOTH);
      glDisable(GL_LINE_SMOOTH);
      glLineWidth(1.0f);
      glPointSize(1.0f);
    }

    const float progress = 1.0f - life;
    const float barX = drawX + textPadL;
    const float barW = drawW - textPadL - 16.0f;
    const float barY = drawY + drawH - 7.0f;
    RenderUtils::drawRoundedRect(barX, barY, barW, 2.0f, 1.0f, 0xFFFFFFFF,
                                 0.06f * alpha);
    if (progress > 0.0f)
      RenderUtils::drawRoundedRect(barX, barY, barW * progress, 2.0f, 1.0f,
                                   accent, 0.70f * alpha);

    glEnable(GL_TEXTURE_2D);

    const float textX = drawX + textPadL;
    g_notifyFont.drawString(textX, textTop(drawY + titleCy, titleScale), it->title,
                            applyAlpha(0xFFE6E8EC, alpha), titleScale);
    float lineCy = drawY + bodyCy0;
    for (const auto &line : bodyLines) {
      float segmentX = textX;
      for (const auto &segment : line) {
        g_notifyFont.drawString(segmentX, textTop(lineCy, bodyScale), segment.text,
                                applyAlpha(segment.color, alpha), bodyScale);
        segmentX += g_notifyFont.getStringWidth(segment.text) * bodyFactor;
      }
      lineCy += bodyLineH;
    }

    glDisable(GL_TEXTURE_2D);

    yPos -= gap;
    ++it;
  }
}
} // namespace Render
