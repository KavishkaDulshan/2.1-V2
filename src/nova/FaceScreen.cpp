#include "FaceScreen.h"
#include "../RobotControl.h"
#include "../RobotEyes.h"
#include "../TouchPage.h" // Fonts
#include <WiFi.h>

extern RobotEyes eyes; // What the robot feels, and the time. Both themes show the same robot
extern bool guardMode, chatActive;

static const uint32_t BACKGROUND = 0x081424; // RGB888
static const uint32_t COLOR_INFO = 0x93B4CC;
static const uint32_t COLOR_RING = 0xFFFFFF;
static const uint32_t COLOR_BAR = 0x35506C;
static const uint32_t COLOR_OFFLINE = 0xFFC14D;

static const unsigned long FRAME_US = 16000; // 60 pictures a second are enough

void FaceScreen::init(lgfx::LGFX_Device* display) {
    _display = display;
    _canvas = new LGFX_Sprite(display);
    _canvas->setColorDepth(16);
    _canvas->setPsram(true);
    if (_canvas->createSprite(240, 320) == nullptr) Serial.println("No memory for the new theme");
    _renderer.init(display, _canvas, BACKGROUND);
}

void FaceScreen::setChatOpen(bool isOpen) {
    if (isOpen == _isChatOpen) return;
    _isChatOpen = isOpen;
    _isCovered = true;
}

ExpressionId FaceScreen::wantedExpression() const {
    if (eyes.isListening) return ExpressionId::LISTENING;
    if (eyes.isThinking || eyes.isWaiting) return ExpressionId::THINKING;
    switch (eyes.getEmotion()) {
        case HAPPY:         return ExpressionId::HAPPY;
        case LOVE:          return ExpressionId::LOVE;
        case INNOCENT:      return chatActive ? ExpressionId::THINKING : ExpressionId::EXCITED; // In a chat it fills the gaps between the flags
        case EXCITED:
        case ALARM_RINGING: return ExpressionId::EXCITED;
        case CONFUSED:      return ExpressionId::CONFUSED;
        case SAD:           return ExpressionId::SAD;
        case ANGRY:         return guardMode ? ExpressionId::FURIOUS : ExpressionId::ANGRY;
        case WARNING_ANIM:  return ExpressionId::FURIOUS;
        case GUARDING:      return ExpressionId::ON_GUARD;
        case PANIC:         return ExpressionId::SCARED;
        case DIZZY:         return ExpressionId::DIZZY;
        case SLEEPY:        return ExpressionId::SLEEPY;
        case ASLEEP:        return ExpressionId::ASLEEP;
        case WAKEUP:        return ExpressionId::AWAKE;
        default:            return ExpressionId::CALM;
    }
}

int FaceScreen::eyeAt(int x, int y) const {
    for (int i = 0; i < 2; i++) {
        Box box = _renderer.eyeBox(i);
        float middle = (box.y0 + box.y1) / 2.0f;
        if (x >= box.x0 && x < box.x1 && fabsf(y - middle) < 55 * _scale) return i == 0 ? -1 : 1; // Also while it is closed
    }
    return 0;
}

// ================= TEXT AND ICONS =================
// There is only what matters now. ringText and timeString are changed by loop() alone, so reading needs no lock

String FaceScreen::info() const {
    if (_isChatOpen) {
        if (eyes.getEmotion() != ALARM_RINGING) return "";
        return eyes.ringText != nullptr ? String(eyes.ringText) : eyes.timeString;
    }
    int alarm = getAlarm() >= 0 || snoozeMinutesLeft() > 0;
    return eyes.timeString + "," + alarm + "," + timerMinutesLeft() + "," + (WiFi.status() == WL_CONNECTED);
}

Box FaceScreen::infoArea() const {
    return _isChatOpen ? Box(0, 94, 240, CHAT_Y) : Box(0, 0, 240, 32);
}

Box FaceScreen::textArea() const {
    if (!_isChatOpen) return infoArea();
    return _shownInfo.length() > 0 ? Box(40, 102, 200, 124) : Box(204, 95, 240, 125);
}

void FaceScreen::drawInfo() {
    _canvas->setFont(FONT_BOLD);
    _canvas->setTextSize(1);

    if (_isChatOpen) {
        if (eyes.getEmotion() != ALARM_RINGING) {
            drawMenuButton(_canvas);
            return;
        }
        _canvas->setTextDatum(textdatum_t::middle_center);
        _canvas->setTextColor(COLOR_RING);
        _canvas->drawString(_shownInfo, 120, 113);
        return;
    }

    _canvas->setTextColor(COLOR_INFO);
    if (isClockSet()) {
        _canvas->setTextDatum(textdatum_t::middle_left);
        _canvas->drawString(eyes.timeString, 10, 17);
    }

    int x = 222; // From the right, and only what matters now
    if (WiFi.status() != WL_CONNECTED) {
        _canvas->fillCircle(x, 24, 2, COLOR_OFFLINE);
        _canvas->fillArc(x, 24, 8, 10, 225, 315, COLOR_OFFLINE);
        _canvas->fillArc(x, 24, 15, 17, 225, 315, COLOR_OFFLINE);
        x -= 36;
    }
    if (getAlarm() >= 0 || snoozeMinutesLeft() > 0) { // Bell
        _canvas->fillCircle(x, 14, 6, COLOR_INFO);
        _canvas->fillRect(x - 6, 14, 13, 7, COLOR_INFO);
        _canvas->fillRect(x - 9, 20, 19, 2, COLOR_INFO);
        _canvas->fillCircle(x, 24, 2, COLOR_INFO);
        x -= 32;
    }
    int timer = timerMinutesLeft();
    if (timer > 0) {
        _canvas->setTextDatum(textdatum_t::middle_right);
        _canvas->drawString(String(timer) + " min", x + 10, 17);
    }
}

// ================= DRAWING =================

void FaceScreen::push(const Box& box) {
    _display->setClipRect(box.x0, box.y0, box.x1 - box.x0, box.y1 - box.y0);
    _canvas->pushSprite(_display, 0, 0);
    _display->clearClipRect();
}

void FaceScreen::draw() {
    unsigned long now = micros();
    if ((long)(now - _nextDrawUs) < 0 && !_isCovered) return;
    _nextDrawUs += FRAME_US; // From the planned time, so a late picture does not delay all the others
    if ((long)(now - _nextDrawUs) > 0) _nextDrawUs = now;
    float seconds = (now - _lastDrawUs) / 1e6f;
    _lastDrawUs = now;

    face.setExpression(wantedExpression());
    face.update(seconds);

    // The eyes travel to their place instead of jumping
    float step = min(1.0f, seconds * 11);
    _x += (120 - _x) * step;
    _y += ((_isChatOpen ? 54 : 150) - _y) * step;
    _scale += ((_isChatOpen ? 0.66f : 1.0f) - _scale) * step;

    Box screen(0, 0, 240, _isChatOpen ? CHAT_Y : 320);
    bool isAllNew = _isCovered;
    bool isInfoNew = isAllNew || info() != _shownInfo;
    if (isAllNew) {
        _isCovered = false;
        _canvas->fillScreen(BACKGROUND);
        if (!_isChatOpen) _canvas->fillRoundRect(96, 306, 48, 5, 2, COLOR_BAR);
        _renderer.forget();
    } else if (isInfoNew) {
        Box area = infoArea();
        _canvas->fillRect(area.x0, area.y0, area.x1 - area.x0, area.y1 - area.y0, BACKGROUND);
    }
    if (isInfoNew) _shownInfo = info();

    Box changed = _renderer.draw(face.pose(), _x, _y, _scale, screen, !isAllNew);

    // On their way to another place the eyes can cross the text, which has to stay on top
    bool isTextCrossed = changed.touches(textArea());
    if (isInfoNew || isTextCrossed) drawInfo();
    if (isAllNew) push(screen);
    else if (isInfoNew) push(infoArea());
    else if (isTextCrossed) push(textArea());
}
