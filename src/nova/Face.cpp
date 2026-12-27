#include "Face.h"
#include <Arduino.h>
#include <math.h>

static const float EYE_W = 72, EYE_H = 86, EYE_GAP = 30;
static const float CLOSED_H = 12; // A closed eye is a line this thick

static const float STIFFNESS = 320, DAMPING = 24; // Overshoots a little
static const float JUMP_STIFFNESS = 420, JUMP_DAMPING = 22;
static const float LONGEST_STEP = 0.02f;          // Longer ones make the springs unsteady

// A blink closes fast and opens slowly, which people find the most natural
static const float BLINK_CLOSING = 0.08f, BLINK_CLOSED = 0.03f, BLINK_OPENING = 0.17f;

// All swinging movements repeat after this time, so _time can start again without a jump
static const float TIME_WRAP = 20 * PI;

static float randomFloat(float low, float high) {
    return low + (high - low) * random(0, 10001) / 10000.0f;
}

static float approach(float value, float goal, float speed, float dt) {
    return value + (goal - value) * min(1.0f, speed * dt);
}

static float blend(float from, float to, float part) {
    return from + (to - from) * part;
}

// Begins and ends slowly
static float smooth(float part) {
    part = constrain(part, 0.0f, 1.0f);
    return part * part * (3 - 2 * part);
}

EyeShape Face::still() {
    EyeShape shape;
    float* values = (float*)&shape;
    for (int i = 0; i < EYE_VALUES; i++) values[i] = 0;
    return shape;
}

void Face::setExpression(ExpressionId id) {
    if (id == _id) return;
    _fromMotion = motion();
    for (int i = 0; i < 2; i++) _from[i] = _now[i];
    for (int k = 0; k < 6; k++) _fromColor[k] = _color[k];
    _since = 0;

    _id = id;
    _goal = makeExpression(id, EYE_PALETTES[_palette]);
    if (_goal.hasGaze) {
        _targetX = _goal.gazeX;
        _targetY = _goal.gazeY;
    } else {
        _nextLook = 0.5f;
    }
}

void Face::setPalette(int index) {
    if (index == _palette) return;
    _palette = index;
    _goal = makeExpression(_id, EYE_PALETTES[index]);
}

void Face::blink() {
    if (_blink < 0) _blink = 0;
}

void Face::lookAt(float x, float y, float seconds) {
    if (fabsf(x - _targetX) > 0.7f && _goal.canBlink) blink(); // As people do when their eyes move far
    _targetX = constrain(x, -1.0f, 1.0f);
    _targetY = constrain(y, -1.0f, 1.0f);
    _nextLook = seconds > 0 ? seconds : randomFloat(0.8f, 3.4f) * (1.8f - 0.8f * _energy);
}

void Face::kick(float speed) {
    _jumpSpeed = speed;
}

void Face::setVoice(float level) {
    _targetVoice = constrain(level, 0.0f, 1.0f);
}

void Face::setTilt(float x, float y) {
    _targetTiltX = constrain(x, -10.0f, 10.0f);
    _targetTiltY = constrain(y, -10.0f, 10.0f);
}

void Face::setPokedEye(int side) {
    if (side != 0 && side != _pokedSide) lookAt(side, 0); // The other eye looks at what is happening
    _pokedSide = side;
}

void Face::update(float seconds) {
    seconds = min(seconds, 0.1f); // After a pause the eyes go on where they were
    while (seconds > 0) {
        step(min(seconds, LONGEST_STEP));
        seconds -= LONGEST_STEP;
    }
}

void Face::step(float dt) {
    _since += dt;
    _time += dt;
    if (_time > TIME_WRAP) _time -= TIME_WRAP;

    float part = easedPart();
    bool isSlow = _goal.ease > 0;
    for (int i = 0; i < 2; i++) {
        const float* from = (const float*)&_from[i];
        const float* goal = (const float*)(i == 0 ? &_goal.left : &_goal.right);
        float* now = (float*)&_now[i];
        float* speed = (float*)&_speed[i];
        for (int k = 0; k < EYE_VALUES; k++) {
            speed[k] += ((blend(from[k], goal[k], part) - now[k]) * STIFFNESS - speed[k] * DAMPING) * dt;
            now[k] += speed[k] * dt;
        }
        bool isPoked = _pokedSide == (i == 0 ? -1 : 1);
        _poke[i] = approach(_poke[i], isPoked ? 1 : 0, 18, dt);
    }
    for (int k = 0; k < 6; k++) {
        float goal = k < 3 ? _goal.color.outer[k] : _goal.color.core[k - 3];
        _color[k] = approach(_color[k], blend(_fromColor[k], goal, part), 10, dt);
    }
    _angle = approach(_angle, _goal.angle * DEG_TO_RAD, isSlow ? 2 : 12, dt);
    _brightness = approach(_brightness, _targetBrightness, 4, dt);
    _tiltX = approach(_tiltX, _targetTiltX, 7, dt);
    _tiltY = approach(_tiltY, _targetTiltY, 7, dt);
    moveGaze(dt);

    _jumpSpeed += (-_jump * JUMP_STIFFNESS - _jumpSpeed * JUMP_DAMPING) * dt;
    _jump += _jumpSpeed * dt;
    _voice = approach(_voice, _targetVoice, _targetVoice > _voice ? 30 : 12, dt);

    if (_blink >= 0) {
        _blink += dt / _goal.blinkTime;
        if (_blink > BLINK_CLOSING + BLINK_CLOSED + BLINK_OPENING) {
            _blink = -1;
            _nextBlink = random(100) < 15 ? 0.12f : randomFloat(2, 6); // Sometimes twice in a row
        }
    } else if (_goal.canBlink) {
        _nextBlink -= dt;
        if (_nextBlink <= 0) blink();
    }
}

// The eyes jump to a point and rest there. They glide only while the robot gets tired
void Face::moveGaze(float dt) {
    _nextLook -= dt;
    if (_goal.move == EyeMove::SCAN) {
        _targetX = sinf(_time * 1.3f);
        _targetY = -0.2f;
    } else if (_goal.move == EyeMove::PONDER) {
        _targetX = sinf(_time * 2.1f) > 0 ? 0.9f : 0.2f;
        _targetY = -0.85f;
    } else if (_nextLook <= 0) {
        if (_goal.hasGaze) lookAt(_goal.gazeX, _goal.gazeY); // Back from lookAt()
        else if (random(100) < 35) lookAt(0, 0);
        else lookAt(randomFloat(-1, 1), randomFloat(-0.6f, 0.6f));
    }
    float speed = _goal.ease > 0 ? 2.5f : 26;
    _gazeX = approach(_gazeX, _targetX, speed, dt);
    _gazeY = approach(_gazeY, _targetY, speed, dt);
}

float Face::lidClosed() const {
    if (_blink < 0) return 0;
    if (_blink < BLINK_CLOSING) return (_blink / BLINK_CLOSING) * (_blink / BLINK_CLOSING);
    float opening = _blink - BLINK_CLOSING - BLINK_CLOSED;
    if (opening < 0) return 1;
    float left = max(0.0f, 1 - opening / BLINK_OPENING);
    return left * left;
}

float Face::easedPart() const {
    return _goal.ease > 0 ? smooth(_since / _goal.ease) : 1;
}

Face::Motion Face::goalMotion() const {
    Motion m = {0, sinf(_time * 1.6f) * 1.5f, 1, 0};
    switch (_goal.move) {
        case EyeMove::BOUNCE:  m.y -= fabsf(sinf(_time * 5)) * 5; break;
        case EyeMove::HOP:     m.y -= fabsf(sinf(_time * 8)) * 8; break;
        case EyeMove::PULSE:   m.scale += 0.05f * max(0.0f, sinf(_time * 7)); break;
        case EyeMove::BREATHE: m.y = sinf(_time * 1.3f) * 4; break;
        case EyeMove::TREMBLE:
            m.x = sinf(_time * 55) * 1.8f;
            m.y = sinf(_time * 43) * 1.4f;
            break;
        case EyeMove::WOBBLE:
            m.x = sinf(_time * 5) * 8;
            m.y = cosf(_time * 5) * 5;
            m.angle = sinf(_time * 4) * 6 * DEG_TO_RAD;
            break;
        default: break;
    }
    return m;
}

// Fades from the last movement into the new one, so the face never jumps
Face::Motion Face::motion() const {
    Motion m = goalMotion();
    float part = smooth(_since / max(0.2f, _goal.ease));
    m.x = blend(_fromMotion.x, m.x, part);
    m.y = blend(_fromMotion.y, m.y, part);
    m.scale = blend(_fromMotion.scale, m.scale, part);
    m.angle = blend(_fromMotion.angle, m.angle, part);
    return m;
}

FacePose Face::pose() const {
    FacePose pose;
    pose.time = _time;
    pose.core = _goal.core;
    pose.gazeX = _gazeX;
    pose.gazeY = _gazeY;
    Motion m = motion();
    pose.angle = _angle + m.angle;
    pose.scale = m.scale;
    pose.x = m.x + _tiltX;
    pose.y = m.y + _tiltY + _jump - 4 * _voice;
    for (int k = 0; k < 3; k++) {
        pose.color.outer[k] = (uint8_t)constrain(_color[k] * _brightness, 0.0f, 255.0f);
        pose.color.core[k] = (uint8_t)constrain(_color[k + 3] * _brightness, 0.0f, 255.0f);
    }

    float lids = 1 - lidClosed();
    for (int i = 0; i < 2; i++) {
        const EyeShape& now = _now[i];
        EyePose& eye = pose.eyes[i];
        int side = i == 0 ? -1 : 1;
        float full = EYE_H * now.sy * (1 + 0.12f * _voice) * (1 + 0.09f * _gazeX * side); // The eye on the side it looks to is a little larger
        float open = constrain(now.open, 0.0f, 1.0f) * lids * (1 - _poke[i]);

        eye.w = EYE_W * now.sx;
        eye.h = max(CLOSED_H, full * open);
        eye.x = side * (EYE_W + EYE_GAP) / 2 + now.dx + _gazeX * 15;
        eye.y = now.dy + (full - eye.h) * 0.12f + _gazeY * 12;
        eye.cornerTop = min(eye.w * now.cornerTop, eye.h / 2);
        eye.cornerBottom = min(eye.w * now.cornerBottom, eye.h / 2);

        // The shape of the lids fades away while the eye closes, so that every closed eye is a plain line
        float shape = constrain((eye.h - CLOSED_H - 2) / (full - CLOSED_H), 0.0f, 1.0f);
        eye.upperLid = now.upperLid * shape;
        eye.upperSlope = now.upperSlope * shape;
        eye.lowerLid = now.lowerLid * shape;
        eye.lowerSlope = now.lowerSlope * shape;
        eye.lowerBend = max(0.0f, now.lowerBend * shape); // The spring overshoots
        eye.coreSize = now.core * constrain((eye.h - 22) / 12, 0.0f, 1.0f); // Fades away while the eye closes
    }
    return pose;
}
