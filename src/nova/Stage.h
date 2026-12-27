#ifndef NOVA_STAGE_H
#define NOVA_STAGE_H

#include <LovyanGFX.hpp>
#include "Box.h"
#include "Face.h"
#include "FaceRenderer.h"
#include "Painter.h"

struct EyePlace { float x, y, scale; }; // The middle of the face on the display

// One view of the New theme. The eyes are not part of it: they are on every screen, and it only tells where
class Screen {
public:
    virtual ~Screen() {}
    virtual EyePlace eyePlace() const = 0;
    virtual void draw(Painter& paint) = 0; // Everything. The painter skips what has not changed
};

// The display of the New theme: a Screen, and the eyes on top of it. The eyes travel to their place on a new screen, which
// slides in from below. It sends only what has changed, so it must know when something else was on the display: see show()
class Stage {
public:
    Face face;

    void init(lgfx::LGFX_Device* display);
    void show() { _isCovered = true; } // Something else was on the display
    void setScreen(Screen* screen, bool slides);
    Screen* screen() const { return _screen; }
    void slideIn();
    void redraw(const Box& box); // This part of the screen has changed

    bool isPictureDue() const { return _isCovered || (long)(micros() - _nextPictureUs) >= 0; }
    void draw(); // Moves the eyes too. Call it whenever a picture is due

    int eyeAt(int x, int y) const;                    // -1 = left, 1 = right, 0 = none
    void lookAt(int x, int y, float seconds);         // At a point on the display

private:
    static const int MAX_BOXES = 8;

    lgfx::LGFX_Device* _display = nullptr;
    LGFX_Sprite* _content = nullptr; // Everything except the eyes, as it is when it does not slide. In PSRAM
    LGFX_Sprite* _shown = nullptr;   // What the display shows. In PSRAM
    FaceRenderer _renderer;
    Painter _painter;

    Screen* _screen = nullptr;
    Box _changed[MAX_BOXES];         // Parts of the content that have to be drawn again
    int _changedCount = 0;
    bool _isCovered = true;
    unsigned long _lastPictureUs = 0, _nextPictureUs = 0;
    EyePlace _place = {120, 150, 1}; // Where the eyes are now
    float _slide = 0;                // How far the content is below its place
};

#endif // NOVA_STAGE_H