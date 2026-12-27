#include "KeyboardPage.h"

// Non-printable key codes
#define KEY_SHIFT     1
#define KEY_MODE      2
#define KEY_BACKSPACE 8
#define KEY_SUBMIT    13

// Five 40px rows filling the bottom of the screen
static const int KEYBOARD_Y = 120;
static const int KEY_W = 24;
static const int KEY_H = 40;

static const int LONG_FIELD_LINES = 3;

void KeyboardPage::openKeyboard(const Field& field) {
    _field = field;
    _typing = true;
    _shift = false;
    _symbols = false;
    _pressedKey = -1;
    _needsRedraw = true;
    buildKeys();
}

void KeyboardPage::closeKeyboard() {
    _typing = false;
    _pressedKey = -1;
    _needsRedraw = true;
}

void KeyboardPage::buildKeys() {
    static const char* const LETTERS[4] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char* const SYMBOLS[4] = {"!@#$%^&*()", "-_=+[]{}\\|", ";:'\"/?<>~`", ""};
    const char* const* rows = _symbols ? SYMBOLS : LETTERS;

    _keys.clear();
    for (int row = 0; row < 4; row++) {
        int length = strlen(rows[row]);
        int16_t x = (240 - length * KEY_W) / 2;
        int16_t y = KEYBOARD_Y + row * KEY_H;
        for (int i = 0; i < length; i++) {
            char c = _shift ? (char)toupper(rows[row][i]) : rows[row][i];
            _keys.push_back({x, y, KEY_W, KEY_H, c});
            x += KEY_W;
        }
    }

    const int16_t row4 = KEYBOARD_Y + 3 * KEY_H;
    const int16_t row5 = KEYBOARD_Y + 4 * KEY_H;
    if (!_symbols) _keys.push_back({0, row4, 36, KEY_H, KEY_SHIFT});
    _keys.push_back({204, row4, 36, KEY_H, KEY_BACKSPACE});
    _keys.push_back({0, row5, 48, KEY_H, KEY_MODE});
    _keys.push_back({48, row5, KEY_W, KEY_H, ','});
    _keys.push_back({72, row5, 72, KEY_H, ' '});
    _keys.push_back({144, row5, KEY_W, KEY_H, '.'});
    _keys.push_back({168, row5, 72, KEY_H, KEY_SUBMIT});
}

int KeyboardPage::keyAt(int16_t x, int16_t y) const {
    for (size_t i = 0; i < _keys.size(); i++) {
        const Key& key = _keys[i];
        if (x >= key.x && x < key.x + key.w && y >= key.y && y < key.y + key.h) return i;
    }
    return -1;
}

bool KeyboardPage::canSubmit() const {
    size_t length = _field.text->length();
    return length >= _field.minLength || (_field.allowEmpty && length == 0);
}

void KeyboardPage::pressKey(char code) {
    String& text = *_field.text;
    _needsRedraw = true;

    switch (code) {
        case KEY_SHIFT:
            _shift = !_shift;
            buildKeys();
            break;
        case KEY_MODE:
            _symbols = !_symbols;
            _shift = false;
            buildKeys();
            break;
        case KEY_BACKSPACE:
            if (text.length() > 0) text.remove(text.length() - 1);
            break;
        case KEY_SUBMIT:
            if (canSubmit()) onSubmit();
            break;
        default:
            if (text.length() < _field.maxLength) text += code;
            break;
    }
}

// ================= TOUCH =================

void KeyboardPage::onPress(int16_t x, int16_t y) {
    if (!_typing) return;
    _pressedKey = keyAt(x, y);
    if (_pressedKey != -1) _needsRedraw = true;
}

void KeyboardPage::onDrag(int16_t dy) {
    if (!isTap()) cancelPress(); // Slid off the key
}

void KeyboardPage::onRelease() {
    cancelPress();
}

void KeyboardPage::cancelPress() {
    if (_pressedKey == -1) return;
    _pressedKey = -1;
    _needsRedraw = true;
}

void KeyboardPage::onTap(int16_t x, int16_t y) {
    if (!_typing) {
        onPageTap(x, y);
        return;
    }

    int key = keyAt(x, y);
    if (key != -1) {
        pressKey(_keys[key].code);
    } else if (_field.canHide && x > 170 && y > 50 && y < 108) {
        _hidden = !_hidden;
        _needsRedraw = true;
    }
}

// ================= DRAWING =================

void KeyboardPage::onDraw() {
    if (!_typing) {
        onPageDraw();
        return;
    }
    drawHeader(_field.title);
    drawField();
    drawKeys();
}

void KeyboardPage::drawField() {
    // The line above the field explains what is still missing, otherwise what the text is for
    _sprite->setFont(_style->normal.font);
    bool needsHint = !canSubmit() && _field.hint[0] != 0;
    drawText(fitText(needsHint ? String(_field.hint) : _field.caption, 228), 120, _style->noteY, _style->normal, needsHint ? _style->warning : _style->dim);

    const int fieldY = _style->fieldY, fieldH = KEYBOARD_Y - 4 - fieldY, middleY = fieldY + fieldH / 2;
    fillCard(6, fieldY, 228, fieldH, _style->corner * 3 / 4, _style->tile);
    String text = *_field.text;
    if (_field.canHide && _hidden) {
        for (size_t i = 0; i < text.length(); i++) text.setCharAt(i, '*');
    }
    text += "_";

    // Text that is too long for the field shows its end, where the typing happens
    if (_field.isLong) {
        _sprite->setFont(_style->small.font);
        std::vector<String> lines(1);
        for (size_t i = 0; i < text.length(); i++) {
            if (_sprite->textWidth(lines.back() + text[i]) > 212) lines.push_back("");
            lines.back() += text[i];
        }
        size_t first = lines.size() > LONG_FIELD_LINES ? lines.size() - LONG_FIELD_LINES : 0;
        for (size_t i = first; i < lines.size(); i++) {
            drawText(lines[i], 14, middleY + ((int)(i - first) - 1) * _style->linePitch, _style->small, _style->text, middle_left);
        }
    } else {
        _sprite->setFont(_style->bold.font);
        int fieldWidth = _field.canHide ? 140 : 208;
        while (_sprite->textWidth(text) > fieldWidth) text.remove(0, 1);
        drawText(text, 16, middleY, _style->bold, _style->text, middle_left);
    }

    if (_field.canHide) drawButton(172, fieldY + 4, 58, fieldH - 8, _hidden ? "Show" : "Hide", _style->off);
}

void KeyboardPage::drawKeys() {
    for (size_t i = 0; i < _keys.size(); i++) {
        const Key& key = _keys[i];
        bool highlighted = ((int)i == _pressedKey) ||
                           (key.code == KEY_SHIFT && _shift) ||
                           (key.code == KEY_SUBMIT && canSubmit());
        uint16_t color = highlighted ? _style->accent : _style->tile;
        fillCard(key.x + 1, key.y + 1, key.w - 2, key.h - 2, _style->corner / 2, color);

        String label;
        switch (key.code) {
            case KEY_SHIFT:     label = "Aa"; break;
            case KEY_MODE:      label = _symbols ? "abc" : "#+="; break;
            case KEY_BACKSPACE: label = "Del"; break;
            case KEY_SUBMIT:    label = _field.submitLabel; break;
            case ' ':           label = "space"; break;
            default:            label = String(key.code); break;
        }
        drawText(label, key.x + key.w / 2, key.y + key.h / 2, label.length() == 1 ? _style->key : _style->bold,
                 key.code == KEY_SUBMIT && !canSubmit() ? _style->dim : textOn(color));
    }

    // The finger covers these small keys, so show the pressed character above it
    if (_pressedKey != -1 && _keys[_pressedKey].code > ' ') {
        const Key& key = _keys[_pressedKey];
        int x = constrain(key.x + key.w / 2 - 22, 0, 196);
        fillCard(x, key.y - 50, 44, 48, _style->corner * 3 / 4, _style->accent);
        drawText(String(key.code), x + 22, key.y - 26, _style->large, _style->onAccent);
    }
}
