#ifndef NOVA_EXPRESSIONS_H
#define NOVA_EXPRESSIONS_H

#include <stdint.h>

// The expressions of the New theme. Each one is only a set of numbers, and Face moves the eyes from one set to the next.
// ui_preview/index.html has the same numbers and shows them in a browser

enum class ExpressionId {
    CALM, HAPPY, LOVE, EXCITED, CURIOUS, CONFUSED, SAD, ANGRY, FURIOUS, ON_GUARD,
    SCARED, DIZZY, SLEEPY, ASLEEP, AWAKE, LISTENING, THINKING, WINK, ENJOYING, YAWNING, PEEKING, DROWSY,
    COUNT
};

// One eye. Lids and corners are parts of its size, positions are pixels at full size
struct EyeShape {
    float dx = 0, dy = 0;
    float sx = 1, sy = 1;                 // Size
    float cornerTop = 0.30f, cornerBottom = 0.30f;
    float upperLid = 0, upperSlope = 0;   // Slope: positive = the inner end is lower, as in an angry eye
    float lowerLid = 0, lowerSlope = 0;   // Slope: positive = the inner end is higher
    float lowerBend = 0;                  // The lid bulges up, as in a smiling eye
    float open = 1;                       // 0 = closed, a thin line
    float core = 1;                       // Size of the bright centre
};
static const int EYE_VALUES = sizeof(EyeShape) / sizeof(float); // All members are floats, so Face can treat them as an array

enum class EyeMove { FLOAT, BOUNCE, HOP, PULSE, BREATHE, TREMBLE, WOBBLE, SCAN, PONDER };
enum class CoreShape { SQUARE, HEART, STAR, SWIRL };

struct EyeColor { uint8_t outer[3], core[3]; }; // RGB

// The colours to choose from. Loving, sad and furious eyes always have their own
struct EyePalette { const char* name; EyeColor awake; uint8_t asleep[3]; };
static const int EYE_PALETTE_COUNT = 5;
static const EyePalette EYE_PALETTES[EYE_PALETTE_COUNT] = {
    {"Cyan",   {{0, 240, 255},   {130, 255, 255}}, {1, 178, 220}},
    {"Amber",  {{255, 170, 20},  {255, 222, 110}}, {190, 126, 15}},
    {"Green",  {{40, 225, 120},  {150, 255, 190}}, {30, 167, 89}},
    {"Violet", {{150, 110, 255}, {205, 180, 255}}, {111, 81, 189}},
    {"White",  {{205, 220, 235}, {255, 255, 255}}, {152, 163, 174}},
};

struct Expression {
    EyeShape left, right;
    float angle = 0;                      // Degrees, the head tilts
    float gazeX = 0, gazeY = 0;           // -1 to 1, used when hasGaze is set. Otherwise the eyes look around
    bool hasGaze = false;
    bool canBlink = true;
    float ease = 0;                       // Seconds to get there slowly, without a bounce. 0 = as fast as the springs
    float blinkTime = 1;                  // Tired eyes blink slower
    EyeMove move = EyeMove::FLOAT;
    CoreShape core = CoreShape::SQUARE;
    EyeColor color = EYE_PALETTES[0].awake;
};

inline Expression makeExpression(ExpressionId id, const EyePalette& palette = EYE_PALETTES[0]) {
    Expression e;
    e.color = palette.awake;
    EyeShape& l = e.left;
    EyeShape& r = e.right;
    auto look = [&](float x, float y) { e.gazeX = x; e.gazeY = y; e.hasGaze = true; };

    switch (id) {
        case ExpressionId::CALM:
            break;
        case ExpressionId::HAPPY:
            l.lowerLid = 0.34f; l.lowerBend = 0.20f; l.dy = -4; l.sx = 1.04f;
            r = l;
            e.move = EyeMove::BOUNCE;
            break;
        case ExpressionId::LOVE:
            l.sx = r.sx = 1.04f;
            e.core = CoreShape::HEART;
            e.color = {{255, 60, 120}, {255, 190, 225}};
            e.move = EyeMove::PULSE;
            break;
        case ExpressionId::EXCITED:
            l.sx = 1.10f; l.sy = 1.12f; l.dy = -4;
            r = l;
            e.core = CoreShape::STAR;
            for (uint8_t& c : e.color.core) c += (255 - c) * 0.88f; // The star is nearly white
            e.move = EyeMove::HOP;
            break;
        case ExpressionId::CURIOUS:
            l.sx = 0.92f; l.sy = 0.84f;
            r.sx = 1.08f; r.sy = 1.12f;
            e.angle = 6;
            look(0.7f, -0.4f);
            break;
        case ExpressionId::CONFUSED:
            l.upperLid = 0.34f; l.upperSlope = -0.03f;
            r.sy = 1.08f;
            e.angle = -8;
            look(-0.6f, -0.7f);
            break;
        case ExpressionId::SAD:
            l.upperLid = 0.22f; l.upperSlope = -0.15f; l.dy = 10; l.sy = 0.92f;
            r = l;
            look(0, 0.8f);
            e.color = {{0, 160, 225}, {125, 215, 248}};
            e.move = EyeMove::BREATHE;
            break;
        case ExpressionId::ANGRY:
            l.upperLid = 0.30f; l.upperSlope = 0.12f; l.dy = 2;
            r = l;
            look(0, 0.1f);
            break;
        case ExpressionId::FURIOUS:
            l.lowerLid = 0.14f; l.lowerSlope = 0.08f; l.dy = -7; l.sy = 0.9f;
            r.upperLid = 0.22f; r.upperSlope = 0.11f; r.dy = 7;
            e.color = {{255, 56, 40}, {254, 140, 254}};
            e.move = EyeMove::TREMBLE;
            break;
        case ExpressionId::ON_GUARD:
            l.upperLid = 0.16f; l.lowerLid = 0.44f; l.lowerSlope = -0.05f; l.dy = -10;
            r = l;
            e.move = EyeMove::SCAN;
            break;
        case ExpressionId::SCARED:
            l.sx = 0.66f; l.sy = 0.70f; l.cornerTop = l.cornerBottom = 0.42f; l.core = 0.7f;
            r = l;
            e.move = EyeMove::TREMBLE;
            break;
        case ExpressionId::DIZZY:
            l.sy = 0.9f;
            r.sy = 1.06f;
            e.core = CoreShape::SWIRL;
            e.move = EyeMove::WOBBLE;
            break;
        case ExpressionId::SLEEPY:
            l.upperLid = 0.50f; l.dy = 8;
            r = l;
            look(0, 0.7f);
            e.move = EyeMove::BREATHE;
            e.ease = 2.4f;
            e.blinkTime = 3;
            break;
        case ExpressionId::ASLEEP:
            l.open = 0; l.upperLid = 0.50f; l.dy = 20; // The lid stays down, or it would lift while the sleepy eye closes
            r = l;
            look(0, 0.7f);
            for (int k = 0; k < 3; k++) e.color.outer[k] = e.color.core[k] = palette.asleep[k];
            e.move = EyeMove::BREATHE;
            e.canBlink = false;
            e.ease = 2.8f;
            break;
        case ExpressionId::AWAKE:
            l.sx = 1.04f; l.sy = 1.12f; l.dy = -3;
            r = l;
            look(0, 0);
            break;
        case ExpressionId::LISTENING:
            l.sx = 1.02f; l.sy = 1.08f;
            r = l;
            look(0, -0.1f);
            e.canBlink = false;
            break;
        case ExpressionId::THINKING:
            l.upperLid = r.upperLid = 0.16f;
            e.move = EyeMove::PONDER;
            break;
        case ExpressionId::WINK:
            l.lowerLid = 0.30f; l.lowerBend = 0.18f;
            r.open = 0; r.dy = 6;
            e.angle = 4;
            break;
        case ExpressionId::ENJOYING: // Eyes closed by a smile
            l.lowerLid = 0.50f; l.lowerBend = 0.30f; l.cornerTop = 0.48f; l.core = 0; l.dy = 14; l.sx = 1.06f;
            r = l;
            look(0, 0);
            e.move = EyeMove::BREATHE;
            e.canBlink = false;
            break;
        case ExpressionId::YAWNING:
            l.sx = 1.12f; l.sy = 0.32f; l.cornerTop = l.cornerBottom = 0.48f; l.dy = -4;
            r = l;
            look(0, -0.3f);
            e.canBlink = false;
            e.ease = 0.9f;
            break;
        case ExpressionId::PEEKING: // With one eye, half asleep
            l.open = 0; l.upperLid = 0.50f; l.dy = 20;
            r.upperLid = 0.48f; r.dy = 8;
            look(0, 0.4f);
            e.canBlink = false;
            e.ease = 0.6f;
            break;
        case ExpressionId::DROWSY: // Fights against sleep
            l.upperLid = 0.24f; l.dy = 4;
            r = l;
            look(0, 0.4f);
            e.move = EyeMove::BREATHE;
            e.ease = 0.9f;
            e.blinkTime = 2;
            break;
        case ExpressionId::COUNT:
            break;
    }
    return e;
}

#endif // NOVA_EXPRESSIONS_H
