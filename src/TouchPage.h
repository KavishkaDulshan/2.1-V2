#ifndef TOUCH_PAGE_H
#define TOUCH_PAGE_H

#include <Arduino.h>
#include <LovyanGFX.hpp>

static const uint16_t COLOR_BG     = 0x0821; // Very dark blue/black
static const uint16_t COLOR_TILE   = 0x18E3; // Navy tile
static const uint16_t COLOR_ACCENT = 0x03FF; // Cyan highlight
static const uint16_t COLOR_TEXT   = 0xFFFF; // White
static const uint16_t COLOR_DIM    = 0x7BEF; // Gray text
static const uint16_t COLOR_ON     = 0x07E0; // Green
static const uint16_t COLOR_DANGER = 0xB800; // Dark red

// Shortens text with ".." until it fits, in the font the sprite is using
String fitText(LGFX_Sprite* sprite, String text, int maxWidth);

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

protected:
    enum { ROW_Y = 48, ROW_PITCH = 44, ROW_H = 40, ROWS_PER_PAGE = 5, BUTTON_Y = 276, BUTTON_H = 36 };

    LGFX_Sprite* _sprite = nullptr;
    bool _needsRedraw = true;

    void close() { _wantsToClose = true; }
    bool isTap() const; // The current touch has not moved away from where it started

    virtual void onOpen() = 0;
    virtual void onUpdate() {} // Every loop, before touch handling
    virtual void onPress(int16_t x, int16_t y) {}
    virtual void onDrag(int16_t dy) {}
    virtual void onRelease() {}
    virtual void onTap(int16_t x, int16_t y) = 0;
    virtual void onSwipeRight() {}
    virtual void onBack() = 0; // The "<" button in the header
    virtual void onDraw() = 0;

    String fitText(String text, int maxWidth) { return ::fitText(_sprite, text, maxWidth); }
    void drawHeader(const String& title);
    void drawMessage(const String& line1, const String& line2);
    void drawButton(int x, int y, int w, int h, const String& label, uint16_t color);
    void drawRow(int row, const String& text, int maxWidth, uint16_t color);
    static int rowAt(int16_t y); // -1 = none

private:
    bool _wantsToClose = false;
    bool _ignoreTouch = false;
    bool _touching = false;
    unsigned long _lastTouchMs = 0;
    int16_t _firstTouchX = 0, _firstTouchY = 0;
    int16_t _lastTouchX = 0, _lastTouchY = 0;
};

#endif // TOUCH_PAGE_H
