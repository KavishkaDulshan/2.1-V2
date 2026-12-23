#include "TouchPage.h"

static const int TAP_TOLERANCE = 15;
static const int SWIPE_DISTANCE = 60;
static const unsigned long RELEASE_DEBOUNCE_MS = 40; // Resistive panel drops out briefly mid-press

void TouchPage::open(bool isTouched) {
    _wantsToClose = false;
    _needsRedraw = true;
    _touching = false;
    _ignoreTouch = isTouched;
    _lastTouchMs = millis();
    onOpen();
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
        if (_firstTouchX < 60 && _firstTouchY < 40) onBack();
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

void TouchPage::drawHeader(const String& title) {
    _sprite->setTextSize(1.5);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->setTextDatum(middle_center);
    _sprite->drawString(title, 120, 20);
    _sprite->fillCircle(25, 20, 15, COLOR_TILE);
    _sprite->drawString("<", 25, 20);
}

void TouchPage::drawMessage(const String& line1, const String& line2) {
    _sprite->setTextSize(1.5);
    _sprite->setTextDatum(middle_center);
    _sprite->setTextColor(COLOR_DIM);
    _sprite->drawString(line1, 120, 140);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString(fitText(line2, 220), 120, 165);
}

void TouchPage::drawButton(int x, int y, int w, int h, const String& label, uint16_t color) {
    _sprite->fillRoundRect(x, y, w, h, 8, color);
    _sprite->setTextSize(1.5);
    _sprite->setTextDatum(middle_center);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString(label, x + w / 2, y + h / 2);
}

void TouchPage::drawRow(int row, const String& text, int maxWidth, uint16_t color) {
    int y = ROW_Y + row * ROW_PITCH;
    _sprite->fillRoundRect(10, y, 220, ROW_H, 8, color);
    _sprite->setTextSize(1.5);
    _sprite->setTextDatum(middle_left);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString(fitText(text, maxWidth), 20, y + ROW_H / 2);
}

int TouchPage::rowAt(int16_t y) {
    if (y < ROW_Y) return -1;
    int row = (y - ROW_Y) / ROW_PITCH;
    return row < ROWS_PER_PAGE ? row : -1;
}
