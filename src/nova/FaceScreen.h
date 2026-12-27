#ifndef NOVA_FACE_SCREEN_H
#define NOVA_FACE_SCREEN_H

#include <LovyanGFX.hpp>
#include "Face.h"
#include "FaceRenderer.h"

// The main screen of the New theme. The eyes have the whole display, and move up when the chat opens below them.
// It sends only what has changed, so it must know when something else was on the display: see show()
class FaceScreen {
public:
    static const int CHAT_Y = 128; // Where ChatUI begins
    static const int BAR_TOUCH_Y = 262; // From here down a tap opens the menu while the chat is closed

    Face face;

    void init(lgfx::LGFX_Device* display);
    void show() { _isCovered = true; } // Draw everything again
    void setChatOpen(bool isOpen);
    bool isChatOpen() const { return _isChatOpen; }
    void draw(); // Moves the eyes too. Call it in every loop
    int eyeAt(int x, int y) const; // -1 = left, 1 = right, 0 = none

private:
    lgfx::LGFX_Device* _display = nullptr;
    LGFX_Sprite* _canvas = nullptr; // The whole screen, in PSRAM
    FaceRenderer _renderer;

    bool _isCovered = true;
    bool _isChatOpen = false;
    unsigned long _lastDrawUs = 0, _nextDrawUs = 0;
    float _x = 120, _y = 150, _scale = 1; // Where the eyes are now
    String _shownInfo;

    ExpressionId wantedExpression() const;
    String info() const; // Everything that is written around the eyes
    Box infoArea() const; // Where text and icons can be
    Box textArea() const; // Where they are now
    void drawInfo();
    void push(const Box& box);
};

#endif // NOVA_FACE_SCREEN_H
