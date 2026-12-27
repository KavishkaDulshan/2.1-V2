#ifndef NOVA_PAINTER_H
#define NOVA_PAINTER_H

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include "Box.h"
#include "Fonts.h"

namespace Color { // RGB888
    static const uint32_t BACKGROUND = 0x081424, SHEET = 0x0E1F34, CARD = 0x13263D, RAISED = 0x1F3A5A;
    static const uint32_t TEXT = 0xEAF6FF, DIM = 0x93B4CC, INK = 0x04121F; // INK is for text on the accent colour
    static const uint32_t BAR = 0x35506C, HANDLE = 0x48647F;
    static const uint32_t GOOD = 0x3DDC97, WARNING = 0xFFC14D, BAD = 0xFF5A4D;
    extern uint32_t accent, accentDark; // Follow the colour of the eyes. White text is readable on the dark one
    void setAccent(uint8_t red, uint8_t green, uint8_t blue);
}

enum class Align { LEFT, CENTER, RIGHT };

// Draws a screen of the New theme, everything with smooth edges. It only changes one area, and quickly skips
// whatever is outside of it, so a screen can always draw everything
class Painter {
public:
    static bool loadFonts(); // Once, before anything is drawn

    void begin(LGFX_Sprite* target, const Box& area); // Clears the area
    void end();
    bool sees(const Box& box) const { return _area.touches(box); }
    LGFX_Sprite* target() const { return _target; }

    void card(const Box& box, int corner, uint32_t color);
    void text(const String& text, int x, int y, Type type, uint32_t color, Align align = Align::LEFT); // y: middle of the capitals
    void icon(Icon icon, int x, int y, uint32_t color); // x, y: its middle
    // A thick circle. The first part of it, clockwise from the top, has another color
    void ring(int x, int y, float radius, float thickness, float part, uint32_t color, uint32_t restColor);

    // Draws only inside of a part of the area until unclip()
    void clip(const Box& box);
    void unclip();

    static int width(const String& text, Type type);
    static String fit(String text, Type type, int maxWidth); // Shortens it with ".."
    static uint32_t mix(uint32_t from, uint32_t to, float part);
    static uint32_t fromRgb565(uint16_t color);

private:
    LGFX_Sprite* _target = nullptr;
    Box _area, _whole;
};

#endif // NOVA_PAINTER_H