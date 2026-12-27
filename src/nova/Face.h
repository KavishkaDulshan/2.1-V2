#ifndef NOVA_FACE_H
#define NOVA_FACE_H

#include "Expressions.h"

// One eye as it has to be drawn now: expression, gaze and blink are already in it. Pixels at full size
struct EyePose {
    float x, y;       // Centre, seen from the middle of the face
    float w, h;
    float cornerTop, cornerBottom;
    float upperLid, upperSlope, lowerLid, lowerSlope, lowerBend; // Parts of the height
    float coreSize;
};

struct FacePose {
    float x, y;       // Moves the whole face
    float scale;
    float angle;      // Radians
    float gazeX, gazeY;
    float time;       // Turns the star and the swirl
    CoreShape core;
    EyeColor color;
    EyePose eyes[2];  // Left, right
};

// Moves the eyes of the New theme. Springs pull every number to the expression's value, and gaze, blinks,
// breathing and the tilt of the robot are added on top. It draws nothing, and only loop() may use it
class Face {
public:
    void setExpression(ExpressionId id);
    ExpressionId expression() const { return _id; }

    void blink();
    void lookAt(float x, float y); // -1 to 1. The eyes stay there for a moment
    void setTilt(float x, float y); // Pixels
    void setPokedEye(int side); // -1 = left, 1 = right, 0 = none
    void update(float seconds); // Since the last call
    FacePose pose() const;

private:
    struct Motion { float x, y, scale, angle; }; // Of the whole face, from EyeMove

    ExpressionId _id = ExpressionId::CALM;
    Expression _goal;
    EyeShape _now[2], _speed[2] = {still(), still()};
    float _color[6] = {0, 240, 255, 130, 255, 255};

    // Where a change of expression began
    float _since = 0;
    EyeShape _from[2];
    float _fromColor[6];
    Motion _fromMotion = {0, 0, 1, 0};

    float _time = 0;
    float _angle = 0;
    float _gazeX = 0, _gazeY = 0, _targetX = 0, _targetY = 0;
    float _nextLook = 1, _nextBlink = 2; // Seconds left
    float _blink = -1;                   // Seconds since the blink began, -1 = none
    float _tiltX = 0, _tiltY = 0, _targetTiltX = 0, _targetTiltY = 0;
    int _pokedSide = 0;
    float _poke[2] = {0, 0};

    static EyeShape still();
    void step(float dt);
    void moveGaze(float dt);
    float lidClosed() const; // 0 to 1
    float easedPart() const; // How much of a slow change is done, 0 to 1
    Motion goalMotion() const;
    Motion motion() const;
};

#endif // NOVA_FACE_H
