// These loops run thousands of times for every picture
#pragma GCC optimize ("O2")

#include "FaceRenderer.h"
#include <Arduino.h>
#include <math.h>

static const int MAX_WIDTH = 240;

static const int BUFFER_PIXELS = 960; // At least one row
DMA_ATTR static uint16_t sendBuffers[2][BUFFER_PIXELS];

// ================= BOX =================

bool Box::touches(const Box& other) const {
    return !isEmpty() && !other.isEmpty() && x0 < other.x1 && other.x0 < x1 && y0 < other.y1 && other.y0 < y1;
}

void Box::add(const Box& other) {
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

void Box::clip(const Box& limits) {
    x0 = max(x0, limits.x0);
    y0 = max(y0, limits.y0);
    x1 = min(x1, limits.x1);
    y1 = min(y1, limits.y1);
}

// ================= SHAPES =================
// Each one tells how far away its edge is, in pixels, negative inside. Being too small is allowed, except close
// to the edge. So the loop over the pixels can jump to the next edge, and calculates only the pixels there

static const float FAR_AWAY = 1000;
static const float HALF_TURN = PI; // PI itself is a double, which takes this chip much longer

// 1 / sqrt(value), at least four digits right. sqrtf() is slow software on this chip
static inline float inverseRoot(float value) {
    union { float f; uint32_t i; } bits = {value};
    bits.i = 0x5F3759DF - (bits.i >> 1);
    bits.f *= 1.5f - 0.5f * value * bits.f * bits.f;
    return bits.f * (1.5f - 0.5f * value * bits.f * bits.f);
}

// Divisions are slow software too
static inline float inverse(float positive) {
    return inverseRoot(positive * positive);
}

static inline float root(float value) {
    return value * inverseRoot(value);
}

// How much of a pixel is covered by a shape whose edge is this far away
static inline float coverage(float distance) {
    if (distance <= -0.5f) return 1;
    if (distance >= 0.5f) return 0;
    return 0.5f - distance;
}

static inline float roundBox(float x, float y, float halfW, float halfH, float corner) {
    float qx = fabsf(x) - halfW + corner;
    float qy = fabsf(y) - halfH + corner;
    if (qx <= 0 || qy <= 0) return max(qx, qy) - corner;
    return root(qx * qx + qy * qy) - corner;
}

// Four points. Its middle parts are 0.42 of the radius away from the centre
static inline float star(float x, float y, float radius) {
    static const float INNER = 0.42f * 0.70711f; // At 45 degrees
    static const float SCALE = 1.31166f;         // 1 / sqrt(INNER^2 + (1 - INNER)^2)
    x = fabsf(x);
    y = fabsf(y);
    if (y > x) std::swap(x, y);
    return ((x - radius) * INNER + y * (1 - INNER)) * SCALE;
}

// A square standing on its corner, with a circle on each of the two upper sides
static inline float heart(float x, float y, float radius) {
    float size = radius * 1.43f; // Diagonal of the square
    x = fabsf(x);
    y = 0.6f * size - y;         // Up from the tip
    float square = (x + fabsf(y - 0.5f * size) - 0.5f * size) * 0.70711f;
    float cx = x - 0.25f * size, cy = y - 0.75f * size;
    return min(square, root(cx * cx + cy * cy) - 0.35355f * size);
}

// atan2f() takes longer than everything else in a pixel. This is less than 0.001 off
static inline float angleOf(float x, float y) {
    float ax = fabsf(x), ay = fabsf(y), larger = max(ax, ay);
    if (larger == 0) return 0;
    float a = min(ax, ay) * inverse(larger), s = a * a;
    float angle = ((-0.0464965f * s + 0.1593142f) * s - 0.3276228f) * s * a + a;
    if (ay > ax) angle = HALF_TURN / 2 - angle;
    if (x < 0) angle = HALF_TURN - angle;
    return y < 0 ? -angle : angle;
}

// The dark line inside a dizzy eye. It begins near the centre, and its turns are 10 pixels apart at full size.
// turn: 0 to 2 * PI
static inline float swirl(float x, float y, float turn, float scale, float perScale) {
    static const float FIRST = 2, LAST = 22.3f, PER_RADIAN = 1.625f, PER_TURN = PER_RADIAN * 2 * HALF_TURN, HALF = 2.5f;
    float square = x * x + y * y, limit = (LAST + HALF + 1) * scale;
    if (square > limit * limit) return 1;
    float radius = root(square) * perScale;
    float angle = angleOf(x, y) - turn;
    while (angle < 0) angle += 2 * HALF_TURN;

    float line = FIRST + angle * PER_RADIAN; // The turn that is closest to this point
    int turns = max(0, (int)((radius - line) * (1 / PER_TURN) + 0.5f));
    line += turns * PER_TURN;
    if (line > LAST && turns > 0) line -= PER_TURN;
    return (fabsf(radius - line) - HALF) * scale;
}

// ================= DRAWING =================

void FaceRenderer::init(lgfx::LGFX_Device* display, LGFX_Sprite* canvas, uint32_t background) {
    _display = display;
    _canvas = canvas;
    _background = background;
}

void FaceRenderer::prepare(const FacePose& pose, float centerX, float centerY, float scale) {
    float s = scale * pose.scale;
    _scale = s;
    _perScale = 1 / s;
    _swirlTurn = fmodf(pose.time * 6, TWO_PI);
    _core = pose.core;
    _cos = cosf(pose.angle);
    _sin = sinf(pose.angle);
    _perCos = 1 / _cos;
    _perSin = fabsf(_sin) > 0.001f ? 1 / fabsf(_sin) : FAR_AWAY;
    _starCos = cosf(pose.time * 1.5f);
    _starSin = sinf(pose.time * 1.5f);
    for (int i = 0; i < 3; i++) {
        _colors[0][i] = _background >> (16 - 8 * i);
        _colors[1][i] = pose.color.outer[i];
        _colors[2][i] = pose.color.core[i];
    }
    _plain[0] = mix(0, 0, 0);
    _plain[1] = mix(1, 0, 0);
    _plain[2] = mix(1, 1, 0);

    for (int i = 0; i < 2; i++) {
        const EyePose& p = pose.eyes[i];
        Eye& eye = _eyes[i];
        float inner = i == 0 ? 1 : -1; // The direction to the nose

        eye.x = centerX + pose.x * scale + (p.x * _cos - p.y * _sin) * s;
        eye.y = centerY + pose.y * scale + (p.x * _sin + p.y * _cos) * s;
        eye.halfW = p.w * s / 2;
        eye.halfH = p.h * s / 2;
        eye.cornerTop = p.cornerTop * s;
        eye.cornerBottom = p.cornerBottom * s;

        float h = p.h * s;
        eye.topA = -eye.halfH - 1 + h * p.upperLid;
        eye.topB = h * p.upperSlope * inner / eye.halfW;
        eye.topScale = 1 / sqrtf(1 + eye.topB * eye.topB);
        eye.lowA = eye.halfH + 1 - h * (p.lowerLid + p.lowerBend);
        eye.lowB = -h * p.lowerSlope * inner / eye.halfW;
        eye.lowC = h * p.lowerBend / (eye.halfW * eye.halfW);
        eye.topMargin = 0.5f / eye.topScale;
        float steepest = fabsf(eye.lowB) + 2 * eye.lowC * eye.halfW;
        eye.lowScale = 1 / sqrtf(1 + steepest * steepest);
        eye.lowMargin = 0.5f / eye.lowScale;

        eye.coreX = pose.gazeX * eye.halfW * 0.22f;
        eye.coreY = pose.gazeY * eye.halfH * 0.16f;
        eye.coreHalfW = eye.halfW * 0.64f * p.coreSize;
        eye.coreHalfH = eye.halfH * 0.72f * p.coreSize;
        eye.coreCorner = min(eye.coreHalfW, eye.coreHalfH) * 0.56f;
        eye.coreRadius = eye.coreHalfW * 1.24f;
        if (_core == CoreShape::HEART) eye.coreRadius *= 1 + 0.12f * max(0.0f, sinf(pose.time * 7));
        bool isRound = _core == CoreShape::HEART || _core == CoreShape::STAR;
        eye.coreReachX = isRound ? eye.coreRadius + 1 : eye.coreHalfW; // The smooth edge of a pointed tip ends later
        eye.coreReachY = isRound ? eye.coreRadius + 1 : eye.coreHalfH;
        if (p.coreSize == 0) eye.coreReachX = eye.coreReachY = 0;

        float reachX = eye.halfW * fabsf(_cos) + eye.halfH * fabsf(_sin) + 1;
        float reachY = eye.halfW * fabsf(_sin) + eye.halfH * fabsf(_cos) + 1;
        eye.box.x0 = (int)floorf(eye.x - reachX);
        eye.box.x1 = (int)ceilf(eye.x + reachX);
        eye.box.y0 = (int)floorf(eye.y - reachY);
        eye.box.y1 = (int)ceilf(eye.y + reachY);
    }
}

inline float FaceRenderer::eyeDistance(const Eye& eye, float x, float y) const {
    float distance = roundBox(x, y, eye.halfW, eye.halfH, y < 0 ? eye.cornerTop : eye.cornerBottom);
    distance = max(distance, (eye.topA + eye.topB * x - y) * eye.topScale);

    float lower = y - (eye.lowA + (eye.lowB + eye.lowC * x) * x);
    if (fabsf(lower) < 1.5f) {
        float slope = eye.lowB + 2 * eye.lowC * x;
        lower *= inverseRoot(1 + slope * slope);
    } else {
        lower *= eye.lowScale;
    }
    return max(distance, lower);
}

inline float FaceRenderer::coreDistance(const Eye& eye, float x, float y) const {
    switch (_core) {
        case CoreShape::HEART: return heart(x, y, eye.coreRadius);
        case CoreShape::STAR:  return star(x * _starCos + y * _starSin, y * _starCos - x * _starSin, eye.coreRadius);
        default:               return roundBox(x, y, eye.coreHalfW, eye.coreHalfH, eye.coreCorner);
    }
}

// ink: how much of the pixel is a line in the background colour
uint16_t FaceRenderer::mix(float eye, float core, float ink) const {
    int rgb[3];
    for (int i = 0; i < 3; i++) {
        float value = _colors[1][i] + (_colors[2][i] - _colors[1][i]) * core;
        value += (_colors[0][i] - value) * ink;
        rgb[i] = (int)(_colors[0][i] + (value - _colors[0][i]) * eye);
    }
    uint16_t color = (rgb[0] & 0xF8) << 8 | (rgb[1] & 0xFC) << 3 | rgb[2] >> 3;
    return __builtin_bswap16(color); // The display wants the high byte first
}

// The row runs through the eye in the direction (_cos, -_sin). These tell how many pixels it stays inside or outside
// of a box around the origin. Rather too few, never too many

inline float FaceRenderer::insideBox(float x, float y, float halfW, float halfH) const {
    if (fabsf(x) >= halfW || fabsf(y) >= halfH) return 0;
    float reach = (halfW - x) * _perCos;
    return min(reach, (halfH + (_sin > 0 ? y : -y)) * _perSin);
}

inline float FaceRenderer::outsideBox(float x, float y, float halfW, float halfH) const {
    if (x >= halfW) return FAR_AWAY;
    float reach = (-halfW - x) * _perCos;
    float above = (_sin > 0 ? y : -y) - halfH; // Positive: coming nearer, below -2 * halfH: going away
    if (above < -2 * halfH) return FAR_AWAY;
    return max(reach, above * _perSin);
}

// How many pixels to the right of this one have the same colour. Both are plain, so no edge is closer than half a pixel
inline float FaceRenderer::sameColor(const Eye& eye, float x, float y, bool isInCore) const {
    // Inside a rounded box there are two plain ones, a wide one and a high one
    float corner = max(eye.cornerTop, eye.cornerBottom);
    float reach = max(insideBox(x, y, eye.halfW - 0.5f, eye.halfH - corner), insideBox(x, y, eye.halfW - corner, eye.halfH - 0.5f));

    float upper = eye.topA + eye.topB * x - y + eye.topMargin, upperGrows = eye.topB * _cos + _sin;
    if (upperGrows > 0) reach = min(reach, -upper / upperGrows);
    float lower = y - (eye.lowA + (eye.lowB + eye.lowC * x) * x) + eye.lowMargin; // Bends away, so a straight line is on the safe side
    float lowerGrows = -_sin - (eye.lowB + 2 * eye.lowC * x) * _cos;
    if (lowerGrows > 0) reach = min(reach, -lower / lowerGrows);

    x -= eye.coreX;
    y -= eye.coreY;
    if (!isInCore) return min(reach, outsideBox(x, y, eye.coreReachX + 0.5f, eye.coreReachY + 0.5f));
    if (_core != CoreShape::SQUARE) return 0;
    return min(reach, max(insideBox(x, y, eye.coreHalfW - 0.5f, eye.coreHalfH - eye.coreCorner),
                          insideBox(x, y, eye.coreHalfW - eye.coreCorner, eye.coreHalfH - 0.5f)));
}

void FaceRenderer::renderEyeRow(const Eye& eye, int py, int x0, int x1, uint16_t* row) const {
    bool hasCore = eye.coreHalfW > 1;
    bool hasSwirl = hasCore && _core == CoreShape::SWIRL;
    float left = x0 + 0.5f - eye.x, down = py + 0.5f - eye.y;

    int px = x0;
    while (px < x1) {
        // Here x and y belong to the eye, which may be turned
        float along = left + (px - x0);
        float x = along * _cos + down * _sin;
        float y = down * _cos - along * _sin;

        float distance = eyeDistance(eye, x, y);
        if (distance >= 0.5f) {
            px += 1 + (int)(distance - 0.5f);
            continue;
        }
        float core = hasCore ? coreDistance(eye, x - eye.coreX, y - eye.coreY) : FAR_AWAY;

        float same = min(-distance, fabsf(core)) - 0.5f; // All pixels up to there have the same colour
        if (same < 0) {
            float ink = hasSwirl ? coverage(swirl(x - eye.coreX, y - eye.coreY, _swirlTurn, _scale, _perScale)) : 0;
            row[px++] = mix(coverage(distance), coverage(core), ink);
            continue;
        }
        if (same < 12) same = max(same, sameColor(eye, x, y, core < 0));
        int end = min(x1, px + 1 + (int)same);
        uint16_t color = _plain[core < 0 ? 2 : 1];
        if (!hasSwirl) {
            for (; px < end; px++) row[px] = color;
            continue;
        }
        for (; px < end; px++, x += _cos, y -= _sin) {
            float ink = coverage(swirl(x - eye.coreX, y - eye.coreY, _swirlTurn, _scale, _perScale));
            row[px] = ink == 0 ? color : ink == 1 ? _plain[0] : mix(1, core < 0 ? 1 : 0, ink);
        }
    }
}

// Sending takes about as long as calculating. So one buffer is sent while the next rows go into the other one
void FaceRenderer::sendRows(const Box& box, int firstRow, int rows) {
    if (rows == 0) return;
    int width = box.x1 - box.x0;
    _display->waitDMA(); // The other buffer has been sent, and is free after this
    _display->pushImageDMA(box.x0, firstRow, width, rows, (const lgfx::swap565_t*)sendBuffers[_buffer]);
    _buffer = 1 - _buffer;
}

Box FaceRenderer::render(const Box& box, bool send) {
    Box changed;
    uint16_t row[MAX_WIDTH];
    int width = box.x1 - box.x0;
    size_t bytes = width * sizeof(uint16_t);
    uint16_t* target = (uint16_t*)_canvas->getBuffer() + box.y0 * _canvas->width() + box.x0;

    int firstRow = 0, rows = 0, changedRows = 0; // In the buffer. The last ones may be unchanged
    for (int y = box.y0; y < box.y1; y++, target += _canvas->width()) {
        for (int x = box.x0; x < box.x1; x++) row[x] = _plain[0];
        for (const Eye& eye : _eyes) {
            if (y < eye.box.y0 || y >= eye.box.y1) continue;
            int x0 = max(box.x0, eye.box.x0), x1 = min(box.x1, eye.box.x1);
            if (x0 < x1) renderEyeRow(eye, y, x0, x1, row);
        }

        bool isSame = memcmp(target, row + box.x0, bytes) == 0;
        if (!isSame) {
            memcpy(target, row + box.x0, bytes);
            changed.add(Box(box.x0, y, box.x1, y + 1));
        }
        if (!send || (isSame && rows == 0)) continue;

        if (rows == 0) firstRow = y;
        memcpy(sendBuffers[_buffer] + rows * width, row + box.x0, bytes);
        rows++;
        if (!isSame) changedRows = rows;
        if ((rows + 1) * width > BUFFER_PIXELS || rows - changedRows >= 4) {
            sendRows(box, firstRow, changedRows);
            rows = changedRows = 0;
        }
    }
    sendRows(box, firstRow, changedRows);
    return changed;
}

Box FaceRenderer::draw(const FacePose& pose, float centerX, float centerY, float scale, const Box& limits, bool send) {
    prepare(pose, centerX, centerY, scale);

    // The old eyes have to go as well
    Box boxes[2];
    for (int i = 0; i < 2; i++) {
        boxes[i] = _last[i];
        _last[i] = _eyes[i].box;
        _last[i].clip(limits);
        if (_last[i].isEmpty()) _last[i] = Box();
        boxes[i].add(_last[i]);
        boxes[i].clip(limits);
    }
    if (boxes[0].touches(boxes[1])) {
        boxes[0].add(boxes[1]);
        boxes[1] = Box();
    }

    Box changed;
    if (send) _display->startWrite();
    for (const Box& box : boxes) if (!box.isEmpty()) changed.add(render(box, send));
    if (send) _display->endWrite(); // Waits for the last rows
    return changed;
}
