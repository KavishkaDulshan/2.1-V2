#ifndef NOVA_FACE_RENDERER_H
#define NOVA_FACE_RENDERER_H

#include <LovyanGFX.hpp>
#include "Face.h"

struct Box {
    int x0, y0, x1, y1; // x1 and y1 are the first ones outside

    Box() : x0(0), y0(0), x1(0), y1(0) {}
    Box(int left, int top, int right, int bottom) : x0(left), y0(top), x1(right), y1(bottom) {}

    bool isEmpty() const { return x0 >= x1 || y0 >= y1; }
    bool touches(const Box& other) const;
    void add(const Box& other);
    void clip(const Box& limits);
};

// Draws the eyes with smooth edges into a 16-bit sprite, and sends the rows that have changed to the display.
// LovyanGFX cannot cut a shape with a sloped or bent edge smoothly, so the edges are calculated here
class FaceRenderer {
public:
    void init(lgfx::LGFX_Device* display, LGFX_Sprite* canvas, uint32_t background); // Background: RGB888

    // Replaces the eyes of the last call. send: also sends what has changed to the display, at the same place.
    // Returns the part that has changed
    Box draw(const FacePose& pose, float centerX, float centerY, float scale, const Box& limits, bool send);
    void forget() { _last[0] = _last[1] = Box(); } // The sprite has been cleared, so there are no old eyes in it

    Box eyeBox(int index) const { return _last[index]; }

private:
    // An eye in screen pixels, prepared for the loop over its pixels
    struct Eye {
        Box box;
        float x, y;
        float halfW, halfH;
        float cornerTop, cornerBottom;
        float topA, topB, topScale, topMargin;       // Upper lid: y = A + B * x
        float lowA, lowB, lowC, lowScale, lowMargin; // Lower lid: y = A + B * x + C * x * x
        float coreX, coreY, coreHalfW, coreHalfH, coreCorner, coreRadius;
        float coreReachX, coreReachY;                // Nothing of the core is outside of this box
    };

    lgfx::LGFX_Device* _display = nullptr;
    LGFX_Sprite* _canvas = nullptr;
    int _buffer = 0; // The one that is free
    uint32_t _background = 0;
    Box _last[2];

    Eye _eyes[2];
    float _cos = 1, _sin = 0, _perCos = 1, _perSin = 0;
    CoreShape _core = CoreShape::SQUARE;
    float _scale = 1, _perScale = 1;
    float _swirlTurn = 0;
    float _starCos = 1, _starSin = 0;
    uint8_t _colors[3][3]; // Background, eye, core
    uint16_t _plain[3];    // The same, as the display wants them

    void prepare(const FacePose& pose, float centerX, float centerY, float scale);
    Box render(const Box& box, bool send);
    void sendRows(const Box& box, int firstRow, int rows);
    void renderEyeRow(const Eye& eye, int y, int x0, int x1, uint16_t* row) const;
    float eyeDistance(const Eye& eye, float x, float y) const;
    float coreDistance(const Eye& eye, float x, float y) const;
    float insideBox(float x, float y, float halfW, float halfH) const;
    float outsideBox(float x, float y, float halfW, float halfH) const;
    float sameColor(const Eye& eye, float x, float y, bool isInCore) const;
    uint16_t mix(float eye, float core, float ink) const;
};

#endif // NOVA_FACE_RENDERER_H
