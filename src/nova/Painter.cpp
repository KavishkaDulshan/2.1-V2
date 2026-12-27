#include "Painter.h"
#include <math.h>

uint32_t Color::accent = 0x00F0FF, Color::accentDark = 0x08697C;

void Color::setAccent(uint8_t red, uint8_t green, uint8_t blue) {
    accent = (uint32_t)red << 16 | green << 8 | blue;
    accentDark = Painter::mix(CARD, accent, 0.33f);
}

bool Painter::loadFonts() {
    bool isLoaded = true;
    for (int i = 0; i < (int)Type::COUNT; i++) isLoaded = typefaces[i].load() && isLoaded;
    return isLoaded;
}

void Painter::begin(LGFX_Sprite* target, const Box& area) {
    _target = target;
    _area = _whole = area;
    _target->setClipRect(area.x0, area.y0, area.width(), area.height());
    _target->fillRect(area.x0, area.y0, area.width(), area.height(), Color::BACKGROUND);
}

void Painter::end() {
    _target->clearClipRect();
}

void Painter::clip(const Box& box) {
    _area = _whole;
    _area.clip(box);
    if (_area.isEmpty()) _area = Box();
    _target->setClipRect(_area.x0, _area.y0, _area.width(), _area.height());
}

void Painter::unclip() {
    clip(_whole);
}

void Painter::card(const Box& box, int corner, uint32_t color) {
    if (sees(box)) _target->fillSmoothRoundRect(box.x0, box.y0, box.width(), box.height(), corner, color);
}

// ================= TEXT =================

int Painter::width(const String& text, Type type) {
    // Every glyph of these fonts begins where the one before ends, so the library's textWidth() is not needed,
    // which works on a sprite and leaves out the space around the last letter
    int width = 0;
    lgfx::FontMetrics metrics;
    for (size_t i = 0; i < text.length(); i++) {
        typefaces[(int)type].vlw.updateFontMetric(&metrics, (uint8_t)text[i]);
        width += metrics.x_advance;
    }
    return width;
}

String Painter::fit(String text, Type type, int maxWidth) {
    if (width(text, type) <= maxWidth) return text;
    while (text.length() > 0 && width(text + "..", type) > maxWidth) text.remove(text.length() - 1);
    text.trim();
    return text + "..";
}

void Painter::text(const String& text, int x, int y, Type type, uint32_t color, Align align) {
    const Font& font = typefaces[(int)type];
    if (y + font.capital < _area.y0 || y - font.capital > _area.y1) return;
    _target->setFont(&font.vlw);
    _target->setTextSize(1);
    _target->setTextColor(color);
    _target->setTextDatum(align == Align::LEFT ? textdatum_t::baseline_left : align == Align::RIGHT ? textdatum_t::baseline_right : textdatum_t::baseline_center);
    _target->drawString(text, x, y + (font.capital + 1) / 2);
}

void Painter::icon(Icon icon, int x, int y, uint32_t color) {
    if (!sees(Box::sized(x - 14, y - 14, 28, 28))) return;
    const char glyph[] = {(char)0xEE, (char)0x80, (char)(0x80 + (int)icon), 0}; // U+E000 and up
    _target->setFont(&typefaces[(int)Type::ICONS].vlw);
    _target->setTextSize(1);
    _target->setTextColor(color);
    _target->setTextDatum(textdatum_t::top_left);
    _target->drawString(glyph, x - 14, y - 14);
}

// ================= COLOURS AND RING =================

uint32_t Painter::mix(uint32_t from, uint32_t to, float part) {
    uint32_t color = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int a = from >> shift & 0xFF, b = to >> shift & 0xFF;
        color |= (uint32_t)(a + (b - a) * part) << shift;
    }
    return color;
}

uint32_t Painter::fromRgb565(uint16_t color) {
    uint32_t red = (color >> 11) * 255 / 31, green = (color >> 5 & 63) * 255 / 63, blue = (color & 31) * 255 / 31;
    return red << 16 | green << 8 | blue;
}

static float coverage(float distance) { // Of a pixel, by a shape whose edge is this far away
    return constrain(0.5f - distance, 0.0f, 1.0f);
}

void Painter::ring(int x, int y, float radius, float thickness, float part, uint32_t color, uint32_t restColor) {
    float half = thickness / 2;
    int reach = (int)ceilf(radius + half) + 1;
    Box box(x - reach, y - reach, x + reach, y + reach);
    box.clip(_area);
    int inner = max(0, (int)(radius - half) - 1), innerSquare = inner * inner, outerSquare = reach * reach;

    part = constrain(part, 0.0f, 1.0f);
    float angle = part * 2 * (float)PI, endX = sinf(angle), endY = -cosf(angle);
    for (int py = box.y0; py < box.y1; py++) {
        int dy = py - y;
        for (int px = box.x0; px < box.x1; px++) {
            int dx = px - x, square = dx * dx + dy * dy;
            if (square < innerSquare || square > outerSquare) continue;
            float cover = coverage(fabsf(sqrtf(square) - radius) - half);
            if (cover <= 0) continue;

            // Clockwise from the top, up to the end. Both ends are round
            bool isRight = dx >= 0, isBeforeEnd = dx * endY - dy * endX >= 0;
            float first = part >= 1 || (part > 0 && (part <= 0.5f ? isRight && isBeforeEnd : isRight || isBeforeEnd)) ? 1 : 0;
            if (part > 0 && first < 1) {
                float ex = dx - endX * radius, ey = dy - endY * radius, sy = dy + radius;
                first = max(coverage(sqrtf(ex * ex + ey * ey) - half), coverage(sqrtf(dx * dx + sy * sy) - half));
            }
            _target->drawPixel(px, py, mix(Color::BACKGROUND, mix(restColor, color, first), cover));
        }
    }
}