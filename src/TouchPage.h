#ifndef TOUCH_PAGE_H
#define TOUCH_PAGE_H

#include <Arduino.h>
#include <LovyanGFX.hpp>

// Of Classic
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

struct PageFont {
    const lgfx::IFont* font;
    int capital; // Height of a capital letter, by which the text is centred. 0 = as the library does it

    PageFont(const lgfx::IFont* font = nullptr, int capital = 0) : font(font), capital(capital) {}
};

// How the pages look that both themes share. Each theme has its own style: CLASSIC_STYLE and novaPageStyle()
struct PageStyle {
    bool isSmooth;     // Smooth edges
    uint16_t background, tile, accent, onAccent, chosen, text, dim, off, on, warning; // onAccent: text on accent. chosen: a tile with text
    PageFont title, bold, normal, key, small, large;
    int corner;        // Radius
    int rowY;          // The first row
    int noteY;         // The line between header and text field
    int fieldY;        // The text field ends above the keyboard
    int linePitch;     // In a field with several lines
    int messageY;      // The first line of a message
};
extern const PageStyle CLASSIC_STYLE;

// For the robot's eyes, which the New theme shows on these pages too
enum class EyeRoom : uint8_t { HEADER, MIDDLE, BELOW };
enum class PageMood : uint8_t { NONE, BUSY, GOOD, BAD };

// Shortens text with ".." until it fits, in the font the sprite is using
String fitText(LGFX_Sprite* sprite, String text, int maxWidth);

// A page that wants another page opened names it here, and the main loop does it
enum class PageLink { NONE, WIFI, WEATHER, AI_KEY, WELCOME };

// Base for the full-screen settings pages. It turns raw touches into taps and
// drags, redraws only when _needsRedraw is set, and has the shared drawing
// helpers. Only one page is open at a time, so they all share one sprite.
// In the New theme NovaUI shows them: it uses drawOn() instead of draw().
class TouchPage {
public:
    virtual ~TouchPage() {}

    void init(LGFX_Sprite* sprite) { _sprite = sprite; } // 240x320
    void setStyle(const PageStyle& style) { _style = &style; } // Before open()
    void open(bool isTouched = false); // isTouched: the finger that opened the page is still down
    void update(bool isTouched, int16_t touchX, int16_t touchY);
    void draw();
    bool takeRedraw(); // True = it has to be drawn again
    void drawOn(LGFX_Sprite* target);
    void forceRedraw() { _needsRedraw = true; }

    const String& title() const { return _title; }
    EyeRoom eyeRoom() const { return _eyeRoom; }
    PageMood mood() const { return _mood; }

    bool wantsToClose() const { return _wantsToClose; }
    PageLink takeLink();

protected:
    enum { ROW_Y = 48, ROW_PITCH = 52, ROW_H = 46, ROWS_PER_PAGE = 4, BUTTON_Y = 264, BUTTON_H = 48 };

    LGFX_Sprite* _sprite = nullptr;
    const PageStyle* _style = &CLASSIC_STYLE;
    bool _needsRedraw = true;
    EyeRoom _eyeRoom = EyeRoom::HEADER;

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

    void drawText(const String& text, int x, int y, const PageFont& font, uint16_t color, textdatum_t datum = middle_center);
    void fillCard(int x, int y, int w, int h, int corner, uint16_t color);
    void fillDot(int x, int y, int radius, uint16_t color);
    uint16_t textOn(uint16_t color) const { return color == _style->accent ? _style->onAccent : _style->text; }
    String fitText(String text, int maxWidth) { return ::fitText(_sprite, text, maxWidth); }
    void drawHeader(const String& title);
    void drawMessage(const String& line1, const String& line2, PageMood mood = PageMood::BUSY);
    void drawButton(int x, int y, int w, int h, const String& label, uint16_t color);
    void drawRow(int row, const String& text, int maxWidth, uint16_t color);
    int rowTop(int row) const { return _style->rowY + row * ROW_PITCH; }
    int rowAt(int16_t y) const; // -1 = none

private:
    String _title;
    PageMood _mood = PageMood::NONE;
    PageLink _link = PageLink::NONE;
    bool _wantsToClose = false;
    bool _ignoreTouch = false;
    bool _touching = false;
    unsigned long _lastTouchMs = 0;
    int16_t _firstTouchX = 0, _firstTouchY = 0;
    int16_t _lastTouchX = 0, _lastTouchY = 0;
};

#endif // TOUCH_PAGE_H
