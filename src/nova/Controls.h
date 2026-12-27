#ifndef NOVA_CONTROLS_H
#define NOVA_CONTROLS_H

#include "../RobotControl.h"
#include "Painter.h"

// A value that follows the finger, and rolls on for a moment when the finger lets go
struct Glide {
    float position = 0; // Pixels
    float velocity = 0; // Pixels a second
    bool isHeld = false;

    void set(float newPosition);
    void drag(float pixels);       // Call it for every touch reading, also without a movement
    bool roll(float seconds);      // False = at rest
    void limit(float low, float high);

private:
    unsigned long _lastDragMs = 0;
};

// Numbers to scroll through. The middle one is chosen
class Wheel {
public:
    static const int ROW = 48, HEIGHT = 3 * ROW;
    typedef String (*Label)(int value);

    void init(int x, int y, int width, Label label, Type type = Type::NUMBER);
    void set(int lowest, int highest, int value, bool goesRound);
    void turnTo(int value);        // Rolls there
    int value() const;
    Box box() const { return _box; }

    void drag(int pixels);
    void release() { _glide.isHeld = false; }
    void tap(int y);               // Above or below the middle: one step
    bool update(float seconds);    // True = has moved, so draw it again
    void draw(Painter& paint) const;

private:
    Box _box;
    Glide _glide;
    int _lowest = 0, _highest = 0;
    bool _goesRound = false;
    Label _label = nullptr;
    Type _type = Type::NUMBER;
    float _goal = -1;              // Rolls to this row, -1 = to the closest one

    int valueAt(int row) const;
};

// The volume, as a wide bar that follows the finger
class VolumeBar {
public:
    explicit VolumeBar(const Box& box) : _box(box) {}
    void open();                                  // Reads the volume
    Box box() const { return _box; }

    bool press(int x, int y);                     // True = the finger is on it
    bool isHeld() const { return _isHeld; }
    bool slide(int x);                            // True = has changed, so draw it again
    void release();                               // Sets the volume. That saves it, so only once
    void draw(Painter& paint, int corner) const;

private:
    Box _box;
    int _volume = 0;
    bool _isHeld = false;
};

#endif // NOVA_CONTROLS_H