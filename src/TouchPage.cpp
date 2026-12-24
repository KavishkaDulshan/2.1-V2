#include "TouchPage.h"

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
    if (!_needsRedraw) return;
    _needsRedraw = false;

    _sprite->fillSprite(COLOR_BG);
    onDraw();
    _sprite->pushSprite(0, 0);
}

// ================= DRAWING HELPERS =================

String fitText(LGFX_Sprite* sprite, String text, int maxWidth) {
    if (sprite->textWidth(text) <= maxWidth) return text;
    while (text.length() > 0 && sprite->textWidth(text + "..") > maxWidth) text.remove(text.length() - 1);
    return text + "..";
}

void TouchPage::drawText(const String& text, int x, int y, const lgfx::IFont* font, uint16_t color, textdatum_t datum) {
    _sprite->setFont(font);
    _sprite->setTextDatum(datum);
    _sprite->setTextColor(color);
    _sprite->drawString(text, x, y);
}

void TouchPage::drawHeader(const String& title) {
    drawText(title, 130, 22, FONT_TITLE, COLOR_TEXT);
    _sprite->fillRoundRect(6, 3, 46, 38, 8, COLOR_TILE);
    for (int i = 0; i < 3; i++) { // Back arrow
        _sprite->drawLine(32 + i, 13, 23 + i, 22, COLOR_TEXT);
        _sprite->drawLine(23 + i, 22, 32 + i, 31, COLOR_TEXT);
    }
}

void TouchPage::drawMessage(const String& line1, const String& line2) {
    drawText(line1, 120, 130, FONT_TEXT, COLOR_DIM);
    _sprite->setFont(FONT_BOLD);
    drawText(fitText(line2, 224), 120, 158, FONT_BOLD, COLOR_TEXT);
}

void TouchPage::drawButton(int x, int y, int w, int h, const String& label, uint16_t color) {
    _sprite->fillRoundRect(x, y, w, h, 8, color);
    drawText(label, x + w / 2, y + h / 2, FONT_BOLD, COLOR_TEXT);
}

void TouchPage::drawRow(int row, const String& text, int maxWidth, uint16_t color) {
    int y = ROW_Y + row * ROW_PITCH;
    _sprite->fillRoundRect(6, y, 228, ROW_H, 8, color);
    _sprite->setFont(FONT_BOLD);
    drawText(fitText(text, maxWidth), 18, y + ROW_H / 2, FONT_BOLD, COLOR_TEXT, middle_left);
}

int TouchPage::rowAt(int16_t y) {
    if (y < ROW_Y) return -1;
    int row = (y - ROW_Y) / ROW_PITCH;
    return row < ROWS_PER_PAGE ? row : -1;
}
