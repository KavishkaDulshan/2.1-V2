#include "ChatUI.h"
#include "TouchPage.h" // Colors and fonts

static const int AREA_Y = 128; // Below the face
static const int AREA_H = 192;

static const int LINE_H = 20;
static const int PADDING = 8;
static const int GAP = 6;             // Between two bubbles
static const int MAX_TEXT_WIDTH = 206;

static const int SNOOZE_Y = 6; // Buttons while the robot rings, inside the area
static const int STOP_Y = 100;
static const int RING_BUTTON_H = 86;

void ChatUI::init(lgfx::LGFX_Device* display) {
    _display = display;
    _sprite = new LGFX_Sprite(_display);
    _sprite->setPsram(true);
    _sprite->createSprite(240, AREA_H);
    _sprite->setFont(FONT_TEXT);
}

std::vector<ChatMessage> ChatUI::getMessages() {
    std::lock_guard<std::recursive_mutex> lock(_mutex);
    return _messages;
}

void ChatUI::addMessage(String text, bool isUser) {
    std::lock_guard<std::recursive_mutex> lock(_mutex);
    if (_messages.size() >= MAX_MESSAGES) {
        _totalHeight -= _bubbles.front().height + GAP;
        _messages.erase(_messages.begin());
        _bubbles.erase(_bubbles.begin());
    }
    _messages.push_back({text, isUser});
    _bubbles.push_back(Bubble());
    _totalHeight += GAP;
    onLastMessageChanged();
}

void ChatUI::appendLastMessage(String text) {
    std::lock_guard<std::recursive_mutex> lock(_mutex);
    if (_messages.empty() || _messages.back().isUser) {
        addMessage(text, false);
        return;
    }
    _messages.back().text += text;
    onLastMessageChanged();
}

void ChatUI::updateLastMessage(String text) {
    std::lock_guard<std::recursive_mutex> lock(_mutex);
    if (_messages.empty() || _messages.back().isUser) {
        addMessage(text, false);
        return;
    }
    _messages.back().text = text;
    onLastMessageChanged();
}

void ChatUI::onLastMessageChanged() {
    _totalHeight -= _bubbles.back().height;
    _bubbles.back() = wrap(_messages.back().text);
    _totalHeight += _bubbles.back().height;

    _scrollOffsetY = max(0, _totalHeight - AREA_H);
    _velocity = 0;
    _needsRedraw = true;
}

// Breaks at spaces and line breaks, and inside a word only if it is longer than a line
ChatUI::Bubble ChatUI::wrap(const String& text) const {
    Bubble bubble;
    int length = text.length();
    int start = 0;
    int fits = 0;     // End of the part of this line that is known to fit
    int fitsWidth = 0;

    auto endLine = [&](int next) {
        bubble.lines.push_back({(uint16_t)start, (uint16_t)(fits - start)});
        bubble.width = max(bubble.width, fitsWidth);
        start = fits = next;
        fitsWidth = 0;
    };

    int pos = 0;
    while (pos < length) {
        int end = pos; // Of the next word
        while (end < length && text[end] != ' ' && text[end] != '\n') end++;

        int width = _sprite->textWidth(text.substring(start, end));
        if (width <= MAX_TEXT_WIDTH) {
            fits = end;
            fitsWidth = width;
        } else if (fits > start) {
            endLine(pos); // This word goes to the next line
            continue;
        } else {
            while (fits < end && (width = _sprite->textWidth(text.substring(start, fits + 1))) <= MAX_TEXT_WIDTH) {
                fits++;
                fitsWidth = width;
            }
            endLine(fits);
            pos = start;
            continue;
        }

        pos = end + 1;
        if (end < length && text[end] == '\n') endLine(pos);
    }
    if (fits > start || bubble.lines.empty()) endLine(length);

    bubble.width = max(bubble.width, 20) + 2 * PADDING;
    bubble.height = bubble.lines.size() * LINE_H + 2 * PADDING - 4;
    return bubble;
}

void ChatUI::update(bool isTouched, int touchY) {
    std::lock_guard<std::recursive_mutex> lock(_mutex);
    unsigned long now = millis();
    float maxScroll = max(0, _totalHeight - AREA_H);

    if (isTouched) {
        if (!_isDragging) {
            _isDragging = true;
            _velocity = 0;
        } else {
            // Delta Y: dragging UP scrolls down into messages (natural scrolling)
            float delta = _lastTouchY - touchY;
            if (delta != 0) {
                _scrollOffsetY += delta;
                _needsRedraw = true;

                float dt = (now - _lastTouchTime) / 1000.0f;
                if (dt > 0.001f && dt < 0.1f) {
                    // Reduce instantaneous sensitivity and clamp maximum fling velocity
                    float instantVel = (delta / dt) * 0.35f;
                    if (instantVel > 450.0f) instantVel = 450.0f;
                    if (instantVel < -450.0f) instantVel = -450.0f;
                    // Smooth velocity using a low-pass filter
                    _velocity = (_velocity * 0.7f) + (instantVel * 0.3f);
                }
            } else if (now - _lastTouchTime > 25) {
                // Finger stopped moving before release; kill momentum
                _velocity *= 0.3f;
            }
        }
        _lastTouchY = touchY;
        _lastTouchTime = now;
    } else {
        _isDragging = false;

        // Apply smooth kinetic friction with stronger damping
        if (fabsf(_velocity) > 5.0f) {
            _scrollOffsetY += _velocity * 0.016f;
            _velocity *= 0.82f; // Increased friction to prevent over-shooting and sliding too far
            _needsRedraw = true;
        } else {
            _velocity = 0;
        }
    }

    // Clamp scroll
    float oldScroll = _scrollOffsetY;
    if (_scrollOffsetY < 0) {
        _scrollOffsetY = 0;
        _velocity = 0;
    } else if (_scrollOffsetY > maxScroll) {
        _scrollOffsetY = maxScroll;
        _velocity = 0;
    }
    if (_scrollOffsetY != oldScroll) {
        _needsRedraw = true;
    }
}

// ================= RINGING =================

void ChatUI::showRingButtons(bool canSnooze) {
    std::lock_guard<std::recursive_mutex> lock(_mutex);
    _isRinging = true;
    _canSnooze = canSnooze;
    _needsRedraw = true;
}

void ChatUI::hideRingButtons() {
    std::lock_guard<std::recursive_mutex> lock(_mutex);
    _isRinging = false;
    _needsRedraw = true;
}

bool ChatUI::isSnoozeButton(int touchY) const {
    return _isRinging && _canSnooze && touchY >= AREA_Y && touchY < AREA_Y + STOP_Y - 4;
}

// ================= DRAWING =================

void ChatUI::draw() {
    std::unique_lock<std::recursive_mutex> lock(_mutex);
    if (!_needsRedraw) return;
    _needsRedraw = false;

    _sprite->fillSprite(TFT_BLACK);
    if (_isRinging) drawRingButtons();
    else drawMessages();

    lock.unlock(); // Text that arrives during the slow transfer is drawn next time
    _sprite->pushSprite(0, AREA_Y);
}

void ChatUI::drawRingButtons() {
    _sprite->setFont(FONT_TITLE);
    _sprite->setTextDatum(middle_center);
    _sprite->setTextColor(COLOR_TEXT);
    if (_canSnooze) {
        _sprite->fillRoundRect(6, SNOOZE_Y, 228, RING_BUTTON_H, 12, COLOR_OFF);
        _sprite->drawString("Snooze 10 min", 120, SNOOZE_Y + RING_BUTTON_H / 2);
    }
    int y = _canSnooze ? STOP_Y : SNOOZE_Y;
    int h = STOP_Y + RING_BUTTON_H - y;
    _sprite->fillRoundRect(6, y, 228, h, 12, COLOR_DANGER);
    _sprite->drawString("Stop", 120, y + h / 2);
    _sprite->setFont(FONT_TEXT); // wrap() measures with it
}

void ChatUI::drawMessages() {
    _sprite->setTextDatum(top_left);
    _sprite->setTextColor(TFT_WHITE);

    int y = 5 - (int)_scrollOffsetY;
    for (size_t i = 0; i < _messages.size() && y < AREA_H; i++) {
        const ChatMessage& message = _messages[i];
        const Bubble& bubble = _bubbles[i];
        if (y + bubble.height > 0) {
            int x = message.isUser ? 240 - bubble.width - 5 : 5; // The user on the right, the robot on the left
            uint16_t color = message.isUser ? _sprite->color565(28, 112, 48) : _sprite->color565(60, 60, 60);
            _sprite->fillRoundRect(x, y, bubble.width, bubble.height, 8, color);

            if (message.text.length() == 0) _sprite->drawString("...", x + PADDING, y + PADDING - 2); // The answer is on its way
            int lineY = y + PADDING - 2;
            for (const Line& line : bubble.lines) {
                if (lineY > -LINE_H && lineY < AREA_H) {
                    _sprite->drawString(message.text.substring(line.start, line.start + line.length), x + PADDING, lineY);
                }
                lineY += LINE_H;
            }
        }
        y += bubble.height + GAP;
    }
}
