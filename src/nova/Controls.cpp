#include "Controls.h"
#include <math.h>

// ================= GLIDE =================

void Glide::set(float newPosition) {
    position = newPosition;
    velocity = 0;
    isHeld = false;
}

void Glide::drag(float pixels) {
    unsigned long now = millis();
    float seconds = (now - _lastDragMs) / 1000.0f;
    if (!isHeld) {
        isHeld = true;
        velocity = 0;
        _lastDragMs = now;
    } else if (pixels != 0) {
        if (seconds > 0.001f) velocity = velocity * 0.6f + constrain(pixels / seconds, -1500.0f, 1500.0f) * 0.4f;
        _lastDragMs = now;
    } else if (seconds > 0.06f) {
        velocity = 0; // The finger rests, so nothing rolls on when it lets go
    }
    position += pixels;
}

bool Glide::roll(float seconds) {
    if (isHeld || velocity == 0) return false;
    position += velocity * seconds;
    velocity -= velocity * min(1.0f, 4 * seconds);
    if (fabsf(velocity) < 12) velocity = 0;
    return true;
}

void Glide::limit(float low, float high) {
    float limited = constrain(position, low, high);
    if (limited != position) velocity = 0;
    position = limited;
}

// ================= WHEEL =================

void Wheel::set(int lowest, int highest, int value, bool goesRound, const char* format) {
    _lowest = lowest;
    _highest = highest;
    _goesRound = goesRound;
    _format = format;
    _goal = -1;
    // Many turns away from both ends, so there is always a number above and below
    _glide.set(((value - lowest) + (goesRound ? 100 * (highest - lowest + 1) : 0)) * ROW);
}

int Wheel::valueAt(int row) const {
    int count = _highest - _lowest + 1;
    if (_goesRound) return _lowest + row % count;
    return row < 0 || row >= count ? -1 : _lowest + row;
}

int Wheel::value() const {
    return valueAt(_goal >= 0 ? (int)_goal : (int)lroundf(_glide.position / ROW));
}

void Wheel::turnTo(int value) {
    _glide.velocity = 0;
    _goal = value - _lowest;
}

void Wheel::tap(int y) {
    int steps = y < _box.centerY() - ROW / 2 ? -1 : y >= _box.centerY() + ROW / 2 ? 1 : 0;
    int row = lroundf(_glide.position / ROW) + steps;
    if (valueAt(row) >= 0) _goal = row;
}

void Wheel::drag(int pixels) {
    _goal = -1;
    _glide.drag(-pixels);
    if (!_goesRound) _glide.limit(0, (_highest - _lowest) * ROW);
}

bool Wheel::update(float seconds) {
    if (_glide.isHeld) return true;
    float before = _glide.position;
    if (_goal < 0 && fabsf(_glide.velocity) > 90) {
        _glide.roll(seconds);
        if (!_goesRound) _glide.limit(0, (_highest - _lowest) * ROW);
    } else {
        _glide.velocity = 0;
        float goal = (_goal >= 0 ? _goal : roundf(_glide.position / ROW)) * ROW;
        _glide.position += (goal - _glide.position) * min(1.0f, 12 * seconds);
        if (fabsf(goal - _glide.position) < 0.5f) {
            _glide.position = goal;
            _goal = -1;
        }
    }
    return _glide.position != before;
}

void Wheel::draw(Painter& paint) const {
    if (!paint.sees(_box)) return;
    paint.clip(_box);
    paint.card(Box::sized(_box.x0, _box.centerY() - ROW / 2, _box.width(), ROW), 14, Color::CARD);
    int middle = lroundf(_glide.position / ROW);
    for (int row = middle - 2; row <= middle + 2; row++) {
        int number = valueAt(row);
        if (number < 0) continue;
        char text[8];
        snprintf(text, sizeof(text), _format, number);
        float distance = row - _glide.position / ROW;
        uint32_t color = Painter::mix(Color::TEXT, Color::BACKGROUND, min(1.0f, fabsf(distance) * 0.72f));
        paint.text(text, _box.centerX(), _box.centerY() + (int)lroundf(distance * ROW), Type::NUMBER, color, Align::CENTER);
    }
    paint.unclip();
}