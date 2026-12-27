#include "TouchPage.h"

const PageStyle CLASSIC_STYLE = {
    false,
    COLOR_BG, COLOR_TILE, COLOR_ACCENT, COLOR_TEXT, COLOR_ACCENT, COLOR_TEXT, COLOR_DIM, COLOR_OFF, COLOR_ON, COLOR_WARN,
    FONT_TITLE, FONT_BOLD, FONT_TEXT, FONT_TITLE, &fonts::Font2, &fonts::FreeSansBold24pt7b,
    8, 48, 54, 66, 16, 130
};

static const int TAP_TOLERANCE = 15;
static const int SWIPE_DISTANCE = 60;
static const unsigned long RELEASE_DEBOUNCE_MS = 40; // Resistive panel drops out briefly mid-press

void TouchPage::open(bool isTouched) {
    _link = PageLink::NONE;
    _wantsToClose = false;
    _needsRedraw = true;
    _touching = false;
    _ignoreTouch = isTouched;
    _lastTouchMs = millis();
    onOpen();
}

PageLink TouchPage::takeLink() {
    PageLink link = _link;
    _link = PageLink::NONE;
    return link;
}

bool TouchPage::isTap() const {
    return abs(_lastTouchX - _firstTouchX) < TAP_TOLERANCE && abs(_lastTouchY - _firstTouchY) < TAP_TOLERANCE;
}

void TouchPage::update(bool isTouched, int16_t touchX, int16_t touchY) {
    onUpdate();

    if (isTouched) {
        _lastTouchMs = millis();
        if (_ignoreTouch) return;

        if (!_touching) {
            _touching = true;
            _firstTouchX = _lastTouchX = touchX;
            _firstTouchY = _lastTouchY = touchY;
            onPress(touchX, touchY);
        } else {
            int16_t dy = touchY - _lastTouchY;
            _lastTouchX = touchX;
            _lastTouchY = touchY;
            onDrag(dy);
        }
        return;
    }

    if (millis() - _lastTouchMs <= RELEASE_DEBOUNCE_MS) return;
    _ignoreTouch = false;
    if (!_touching) return;

    // Touch up: tx/ty are 0 now, so only the stored positions are usable
    _touching = false;
    onRelease();
    int dx = _lastTouchX - _firstTouchX;
    int dy = _lastTouchY - _firstTouchY;
    if (isTap()) {
        if (_firstTouchX < 70 && _firstTouchY < 46) onBack();
        else onTap(_firstTouchX, _firstTouchY);
    } else if (dx > SWIPE_DISTANCE && abs(dy) < dx / 2) {
        onSwipeRight();
    }
}

void TouchPage::draw() {
    if (!takeRedraw()) return;
    _sprite->fillSprite(_style->background);
    drawOn(_sprite);
    _sprite->pushSprite(0, 0);
}

bool TouchPage::takeRedraw() {
    bool needsRedraw = _needsRedraw;
    _needsRedraw = false;
    return needsRedraw;
}

void TouchPage::drawOn(LGFX_Sprite* target) {
    LGFX_Sprite* own = _sprite;
    _sprite = target;
    _eyeRoom = EyeRoom::HEADER;
    _mood = PageMood::NONE;
    onDraw();
    _sprite = own;
}

// ================= DRAWING HELPERS =================

String fitText(LGFX_Sprite* sprite, String text, int maxWidth) {
    if (sprite->textWidth(text) <= maxWidth) return text;
    while (text.length() > 0 && sprite->textWidth(text + "..") > maxWidth) text.remove(text.length() - 1);
    return text + "..";
}

void TouchPage::drawText(const String& text, int x, int y, const PageFont& font, uint16_t color, textdatum_t datum) {
    if (font.capital > 0) {
        y += (font.capital + 1) / 2;
        datum = datum == middle_left ? baseline_left : datum == middle_right ? baseline_right : baseline_center;
    }
    _sprite->setFont(font.font);
    _sprite->setTextDatum(datum);
    _sprite->setTextColor(color);
    _sprite->drawString(text, x, y);
}

void TouchPage::fillCard(int x, int y, int w, int h, int corner, uint16_t color) {
    if (_style->isSmooth) _sprite->fillSmoothRoundRect(x, y, w, h, corner, color);
    else _sprite->fillRoundRect(x, y, w, h, corner, color);
}

void TouchPage::fillDot(int x, int y, int radius, uint16_t color) {
    if (_style->isSmooth) _sprite->fillSmoothCircle(x, y, radius, color);
    else _sprite->fillCircle(x, y, radius, color);
}

void TouchPage::drawHeader(const String& title) {
    _title = title;
    if (_style != &CLASSIC_STYLE) return; // The New theme draws its own
    drawText(title, 130, 22, FONT_TITLE, COLOR_TEXT);
    _sprite->fillRoundRect(6, 3, 46, 38, 8, COLOR_TILE);
    for (int i = 0; i < 3; i++) { // Back arrow
        _sprite->drawLine(32 + i, 13, 23 + i, 22, COLOR_TEXT);
        _sprite->drawLine(23 + i, 22, 32 + i, 31, COLOR_TEXT);
    }
}

void TouchPage::drawMessage(const String& line1, const String& line2, PageMood mood) {
    _eyeRoom = EyeRoom::MIDDLE;
    _mood = mood;
    drawText(line1, 120, _style->messageY, _style->normal, _style->dim);
    _sprite->setFont(_style->bold.font);
    drawText(fitText(line2, 224), 120, _style->messageY + 28, _style->bold, _style->text);
}

void TouchPage::drawButton(int x, int y, int w, int h, const String& label, uint16_t color) {
    fillCard(x, y, w, h, _style->corner, color);
    _sprite->setFont(_style->bold.font);
    bool isWide = _style->isSmooth && _sprite->textWidth(label) > w - 8;
    drawText(label, x + w / 2, y + h / 2, isWide ? _style->normal : _style->bold, textOn(color));
}

void TouchPage::drawRow(int row, const String& text, int maxWidth, uint16_t color) {
    int y = rowTop(row);
    fillCard(6, y, 228, ROW_H, _style->corner, color);
    _sprite->setFont(_style->bold.font);
    const PageFont& font = _style->isSmooth && _sprite->textWidth(text) > maxWidth ? _style->normal : _style->bold;
    _sprite->setFont(font.font);
    drawText(fitText(text, maxWidth), 18, y + ROW_H / 2, font, textOn(color), middle_left);
}

int TouchPage::rowAt(int16_t y) const {
    if (y < _style->rowY) return -1;
    int row = (y - _style->rowY) / ROW_PITCH;
    return row < ROWS_PER_PAGE ? row : -1;
}
