#ifndef NOVA_BOX_H
#define NOVA_BOX_H

#include <Arduino.h>

struct Box {
    int x0, y0, x1, y1; // x1 and y1 are the first ones outside

    Box() : x0(0), y0(0), x1(0), y1(0) {}
    Box(int left, int top, int right, int bottom) : x0(left), y0(top), x1(right), y1(bottom) {}
    static Box sized(int x, int y, int w, int h) { return Box(x, y, x + w, y + h); }

    int width() const { return x1 - x0; }
    int height() const { return y1 - y0; }
    int centerX() const { return (x0 + x1) / 2; }
    int centerY() const { return (y0 + y1) / 2; }
    bool isEmpty() const { return x0 >= x1 || y0 >= y1; }
    bool contains(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }

    bool touches(const Box& other) const {
        return !isEmpty() && !other.isEmpty() && x0 < other.x1 && other.x0 < x1 && y0 < other.y1 && other.y0 < y1;
    }
    void add(const Box& other) {
        if (other.isEmpty()) return;
        if (isEmpty()) {
            *this = other;
            return;
        }
        x0 = min(x0, other.x0);
        y0 = min(y0, other.y0);
        x1 = max(x1, other.x1);
        y1 = max(y1, other.y1);
    }
    void clip(const Box& limits) {
        x0 = max(x0, limits.x0);
        y0 = max(y0, limits.y0);
        x1 = min(x1, limits.x1);
        y1 = min(y1, limits.y1);
    }
};

static const Box WHOLE_SCREEN(0, 0, 240, 320);

#endif // NOVA_BOX_H