#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <string>
#include <cstdint>
namespace Render {
namespace ClickGUIHelpers {

void drawSectionLabel(float x, float y, const std::string &text, float alpha);

void drawChevron(float cx, float cy, float s, bool open, uint32_t col,
                 float alpha);

void setMouseGrabbed(bool grabbed);

bool isIngame();

void drawSwitch(int id, float x, float y, bool enabled, bool hovered,
                float alpha);

bool drawSlider(int id, float x, float y, float w, float h, float &val, float minVal, float maxVal, float mx, float my, bool lClick, float alpha);

bool drawNumericInput(int id, float x, float y, float w, float h, float &value,
                      float minValue, float maxValue, int decimals,
                      const char *suffix, float mx, float my, bool clickEvent,
                      float alpha);
bool handleEditorMessage(UINT msg, WPARAM wParam, LPARAM lParam);
void cancelInlineEditors();
/** A number or colour code is being typed. */
bool isEditorActive();
void clearEditorText();

float colorPickerHeight(bool includeRainbow = false);
bool drawColorPicker(int id, float x, float y, float width,
                     std::uint32_t &color, float mx, float my, bool lClick,
                     bool clickEvent, float alpha, bool *rainbow = nullptr);

void drawThemePanel(float x, float y, float w, float h, float alpha);

void drawThemeSidebar(float x, float y, float w, float h, float alpha);

void drawThemeCard(float x, float y, float w, float h, bool hovered,
                   float alpha, bool active = false);

void drawThemeButton(float x, float y, float w, float h, bool hovered,
                     bool pressed, float alpha);

void drawTextInput(float x, float y, float w, float h, bool focused,
                   bool hovered, float alpha);

void drawThemeTabIndicator(float x, float y, float w, float h, float alpha);

void drawThemeBackground(float screenW, float screenH, float alpha);
void drawThemeBackground(float screenW, float screenH, float mx, float my, float alpha);
void drawThemeBackgroundClipped(float screenW, float screenH, float mx, float my,
                                float alpha, float cx, float cy, float cw,
                                float ch, float cr);

bool shouldShowInSearch(const char* title, const char* desc = nullptr);

float textY(float boxY, float boxH, float scale);
float textW(const std::string &text, float scale);
void drawTextV(float x, float boxY, float boxH, const std::string &text,
               uint32_t color, float scale);
void drawTextC(float boxX, float boxY, float boxW, float boxH,
               const std::string &text, uint32_t color, float scale);
void drawTextR(float rightX, float boxY, float boxH, const std::string &text,
               uint32_t color, float scale);

void drawSearchText(float x, float y, const std::string &text, uint32_t color,
                    float scale = 0.5f);

void setGuiScale(float s);
float guiScale();

constexpr float kCardTopH = 62.0f;
constexpr float kCardGap = 10.0f;
constexpr float kCardTitleScale = 0.46f;
constexpr float kCardDescScale = 0.38f;
inline float cardTitleY(float cardTop) {
  return textY(cardTop + 14.0f, 18.0f, kCardTitleScale);
}
inline float cardDescY(float cardTop) {
  return textY(cardTop + 32.0f, 18.0f, kCardDescScale);
}
inline float cardSwitchY(float cardTop) { return cardTop + 22.0f; }
constexpr float kCardRowStart = 56.0f;
constexpr float kCardRowStep = 32.0f;
constexpr float kCardPadBottom = 12.0f;
inline float cardRowY(float cardTop, int row) {
  return cardTop + kCardRowStart + kCardRowStep * (float)row;
}
float cardExpandHeight(const char *key, float target);
class CardClip {
public:
  CardClip(float x, float y, float w, float h, bool active);
  ~CardClip();
  CardClip(const CardClip &) = delete;
  CardClip &operator=(const CardClip &) = delete;
private:
  bool m_on = false;
  bool m_hadScissor = false;
  int m_prev[4] = {0, 0, 0, 0};
};

inline float cardHeightForRows(int rows, float rowH) {
  return kCardRowStart + kCardRowStep * (float)(rows - 1) + rowH + kCardPadBottom;
}
constexpr float kFieldLabelScale = 0.38f;
constexpr uint32_t kFieldLabelColor = 0xFFA0A0A5;
constexpr uint32_t kFieldHintColor = 0xFF6E6E78;

void beginFrame();
float frameDt();
void animTo(float &v, float target, float speed = 14.0f);

void drawDropdownButton(float x, float y, float w, float h, const char *text,
                        bool hovered, bool open, float alpha);
int drawDropdownMenu(float x, float y, float w, const char *const *items,
                     int count, int selected, float mx, float my,
                     bool clickEvent, float anim, float alpha);
void dropdownKeyInput(int delta, bool enter);
void dropdownKeyReset();

int drawSegmented(float x, float y, float w, float h,
                  const char *const *labels, int count, int selected,
                  float mx, float my, bool clickEvent, float alpha);

} // namespace ClickGUIHelpers
} // namespace Render

namespace Render {
using ClickGUIHelpers::setMouseGrabbed;
using ClickGUIHelpers::isIngame;
using ClickGUIHelpers::drawSectionLabel;
using ClickGUIHelpers::drawChevron;
using ClickGUIHelpers::drawSwitch;
using ClickGUIHelpers::drawSlider;
using ClickGUIHelpers::drawNumericInput;
using ClickGUIHelpers::drawColorPicker;
using ClickGUIHelpers::colorPickerHeight;
using ClickGUIHelpers::drawThemePanel;
using ClickGUIHelpers::drawThemeSidebar;
using ClickGUIHelpers::drawThemeCard;
using ClickGUIHelpers::drawThemeButton;
using ClickGUIHelpers::drawTextInput;
using ClickGUIHelpers::drawThemeTabIndicator;
using ClickGUIHelpers::drawThemeBackground;
using ClickGUIHelpers::drawThemeBackgroundClipped;
using ClickGUIHelpers::shouldShowInSearch;
using ClickGUIHelpers::textY;
using ClickGUIHelpers::drawSearchText;
using ClickGUIHelpers::textW;
using ClickGUIHelpers::drawTextV;
using ClickGUIHelpers::drawTextC;
using ClickGUIHelpers::drawTextR;
using ClickGUIHelpers::animTo;
using ClickGUIHelpers::drawDropdownButton;
using ClickGUIHelpers::drawDropdownMenu;
using ClickGUIHelpers::drawSegmented;
using ClickGUIHelpers::kCardTopH;
using ClickGUIHelpers::kCardGap;
using ClickGUIHelpers::kCardTitleScale;
using ClickGUIHelpers::kCardDescScale;
using ClickGUIHelpers::cardTitleY;
using ClickGUIHelpers::cardDescY;
using ClickGUIHelpers::cardSwitchY;
using ClickGUIHelpers::kCardRowStart;
using ClickGUIHelpers::kCardRowStep;
using ClickGUIHelpers::kCardPadBottom;
using ClickGUIHelpers::cardRowY;
using ClickGUIHelpers::cardHeightForRows;
using ClickGUIHelpers::cardExpandHeight;
using ClickGUIHelpers::CardClip;
using ClickGUIHelpers::kFieldLabelScale;
using ClickGUIHelpers::kFieldLabelColor;
using ClickGUIHelpers::kFieldHintColor;
}
