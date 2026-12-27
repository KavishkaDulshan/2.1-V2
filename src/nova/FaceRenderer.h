#ifndef NOVA_FACE_RENDERER_H
#define NOVA_FACE_RENDERER_H

#include <LovyanGFX.hpp>
#include "Box.h"
#include "Face.h"

// Puts the eyes, with smooth edges, on top of what the screen shows, and sends the rows that have changed to the display.
// LovyanGFX cannot cut a shape with a sloped or bent edge smoothly, so the edges are calculated here
class FaceRenderer {
public:
    // Two 16-bit sprites as large as the display. content: everything except the eyes. shown: what the display shows.
    // Where there is no content yet, the display gets the background colour (RGB888)
    void init(lgfx::LGFX_Device* display, LGFX_Sprite* content, LGFX_Sprite* shown, uint32_t background);

    // Moves the eyes. The boxes tell where render() is needed because of that, and can be empty
    void setEyes(const FacePose& pose, float centerX, float centerY, float scale, Box boxes[2]);

    // Draws a part of the display. slide: the content is this many pixels further down.
    // sendAll: something else was on the display, so also send what seems to be there already
    void render(const Box& box, int slide, bool sendAll);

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
    LGFX_Sprite* _content = nullptr;
    LGFX_Sprite* _shown = nullptr;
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
