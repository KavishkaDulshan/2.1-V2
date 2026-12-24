#ifndef TOUCH_PAGE_H
#define TOUCH_PAGE_H

#include <Arduino.h>
#include <LovyanGFX.hpp>

static const uint16_t COLOR_BG     = 0x0821; // Very dark blue/black
static const uint16_t COLOR_TILE   = 0x18E3; // Navy tile
static const uint16_t COLOR_ACCENT = 0x035A; // Blue, dark enough for white text
static const uint16_t COLOR_TEXT   = 0xFFFF; // White
static const uint16_t COLOR_DIM    = 0xAD55; // Gray text
static const uint16_t COLOR_OFF    = 0x632C; // Dark gray, for a switch that is off
static const uint16_t COLOR_ON     = 0x07E0; // Green
static const uint16_t COLOR_WARN   = 0xFE60; // Yellow
static const uint16_t COLOR_DANGER = 0xB800; // Dark red

// Capitals are about 2 mm high on the screen, and 2.6 mm in the title font
static const lgfx::IFont* const FONT_TITLE = &fonts::FreeSansBold12pt7b;
static const lgfx::IFont* const FONT_BOLD  = &fonts::FreeSansBold9pt7b;
static const lgfx::IFont* const FONT_TEXT  = &fonts::FreeSans9pt7b;

// Shortens text with ".." until it fits, in the font the sprite is using
String fitText(LGFX_Sprite* sprite, String text, int maxWidth);

// A page that wants another page opened names it here, and the main loop does it
enum class PageLink { NONE, WIFI, WEATHER, AI_KEY, WELCOME };

// Base for the full-screen settings pages. It turns raw touches into taps and
// drags, redraws only when _needsRedraw is set, and has the shared drawing
// helpers. Only one page is open at a time, so they all share one sprite.
class TouchPage {
public:
    virtual ~TouchPage() {}

    void init(LGFX_Sprite* sprite) { _sprite = sprite; } // 240x320
    void open(bool isTouched = false); // isTouched: the finger that opened the page is still down
    void update(bool isTouched, int16_t touchX, int16_t touchY);
    void draw();
    void forceRedraw() { _needsRedraw = true; }

    bool wantsToClose() const { return _wantsToClose; }
    PageLink takeLink();

protected:
    enum { ROW_Y = 48, ROW_PITCH = 52, ROW_H = 46, ROWS_PER_PAGE = 4, BUTTON_Y = 264, BUTTON_H = 48 };

    LGFX_Sprite* _sprite = nullptr;
    bool _needsRedraw = true;

    void close() { _wantsToClose = true; }
    void openLink(PageLink link) { _link = link; }
    bool isTap() const; // The current touch has not moved away from where it started
    int16_t touchX() const { return _lastTouchX; }

    virtual void onOpen() = 0;
    virtual void onUpdate() {} // Every loop, before touch handling
    virtual void onPress(int16_t x, int16_t y) {}
    virtual void onDrag(int16_t dy) {}
    virtual void onRelease() {}
    virtual void onTap(int16_t x, int16_t y) = 0;
    virtual void onSwipeRight() {}
    virtual void onBack() = 0; // The "<" button in the header
    virtual void onDraw() = 0;

    void drawText(const String& text, int x, int y, const lgfx::IFont* font, uint16_t color, textdatum_t datum = middle_center);
    String fitText(String text, int maxWidth) { return ::fitText(_sprite, text, maxWidth); }
    void drawHeader(const String& title);
    void drawMessage(const String& line1, const String& line2);
    void drawButton(int x, int y, int w, int h, const String& label, uint16_t color);
    void drawRow(int row, const String& text, int maxWidth, uint16_t color);
    static int rowAt(int16_t y); // -1 = none

private:
    PageLink _link = PageLink::NONE;
    bool _wantsToClose = false;
    bool _ignoreTouch = false;
    bool _touching = false;
    unsigned long _lastTouchMs = 0;
    int16_t _firstTouchX = 0, _firstTouchY = 0;
    int16_t _lastTouchX = 0, _lastTouchY = 0;
};

#endif // TOUCH_PAGE_H
