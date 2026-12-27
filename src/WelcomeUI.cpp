#include "WelcomeUI.h"
#include "RobotControl.h"
#include "RobotEyes.h"
#include <WiFi.h>

extern String weatherCity;

static const int LINE_COUNT = 5;
static const int LINE_Y = 70;
static const int LINE_PITCH = 24;
static const int STATE_Y = 196;
static const int DOTS_Y = 242;
static const unsigned long DOUBLE_TAP_MS = 350;

struct StepText { const char* title; const char* lines[LINE_COUNT]; };
static const StepText TEXTS[] = {
    {"Hello!",       {"I am Two Point One.", "Let us get me ready.", "", "It takes a few minutes, and", "you can skip any step."}},
    {"Wi-Fi",        {"I need Wi-Fi to answer", "questions, and to know the", "time and the weather.", "", ""}},
    {"Your city",    {"It sets my clock and", "the weather I show.", "", "", ""}},
    {"AI key",       {"It lets me understand you", "and answer. You get a key", "at console.groq.com", "", ""}},
    {"Talk to me",   {"Hold my touch sensor and", "ask a question. I answer", "when you stop speaking.", "", "A short tap is just a hello."}},
    {"Tips",         {"You can also say", "\"Hey two point one\"", "\"Go to sleep\"", "\"Guard my desk\"", ""}},
};

void WelcomeUI::onOpen() {
    _hasCity = hasCity();
    _hasApiKey = hasApiKey();
    goTo(_step);
}

void WelcomeUI::goTo(int step) {
    _step = step;
    _stepOpenedMs = millis();
    _needsRedraw = true;
}

void WelcomeUI::finish() {
    finishWelcome();
    close();
}

void WelcomeUI::onUpdate() {
    bool isOnline = WiFi.status() == WL_CONNECTED;
    if (isOnline != _isOnline) _needsRedraw = true;
    _isOnline = isOnline;
}

// ================= STEPS =================

PageLink WelcomeUI::setupPage() const {
    switch (_step) {
        case WIFI:   return PageLink::WIFI;
        case CITY:   return PageLink::WEATHER;
        case AI_KEY: return PageLink::AI_KEY;
        default:     return PageLink::NONE;
    }
}

bool WelcomeUI::isStepDone() const {
    switch (_step) {
        case WIFI:   return _isOnline;
        case CITY:   return _hasCity;
        case AI_KEY: return _hasApiKey;
        default:     return true;
    }
}

bool WelcomeUI::isStepPossible() const {
    return _step == WIFI || _isOnline;
}

void WelcomeUI::onBack() {
    if (_step == HELLO) finish();
    else goTo(_step - 1);
}

void WelcomeUI::onSwipeRight() {
    if (_step != HELLO) onBack(); // Skipping the whole guide needs a button
}

void WelcomeUI::onPress(int16_t x, int16_t y) {
    _isDoubleTap = millis() - _stepOpenedMs < DOUBLE_TAP_MS;
}

void WelcomeUI::onTap(int16_t x, int16_t y) {
    if (y < BUTTON_Y || _isDoubleTap) return;
    bool isLeft = x < 120;

    if (_step == HELLO && isLeft) {
        finish();
    } else if (_step == STEP_COUNT - 1) {
        finish();
    } else if (setupPage() != PageLink::NONE && isStepPossible() && isLeft == isStepDone()) {
        openLink(setupPage()); // "Set up" is on the right, "Change" on the left
    } else {
        goTo(_step + 1);
    }
}

// ================= DRAWING =================

void WelcomeUI::onDraw() {
    const StepText& text = TEXTS[_step];
    drawHeader(text.title);
    for (int i = 0; i < LINE_COUNT; i++) {
        drawText(text.lines[i], 120, LINE_Y + i * LINE_PITCH, _style->normal, _style->text);
    }

    for (int i = 0; i < STEP_COUNT; i++) {
        fillDot(120 + (2 * i - STEP_COUNT + 1) * 9, DOTS_Y, i == _step ? 5 : 3, i == _step ? _style->text : _style->off);
    }

    if (_step == HELLO) {
        _eyeRoom = EyeRoom::BELOW;
        drawButton(6, BUTTON_Y, 111, BUTTON_H, "Skip", _style->tile);
        drawButton(123, BUTTON_Y, 111, BUTTON_H, "Start", _style->accent);
        return;
    }
    if (setupPage() == PageLink::NONE) {
        bool isLast = (_step == STEP_COUNT - 1);
        if (isLast) {
            if (_style == &CLASSIC_STYLE) drawMenuButton(_sprite, 42, STATE_Y - 12);
            else fillCard(24, STATE_Y - 2, 48, 5, 2, _style->dim); // The bar at the bottom of the face
            drawText("opens the menu.", 82, STATE_Y, _style->normal, _style->text, middle_left);
        }
        else _eyeRoom = EyeRoom::BELOW;
        drawButton(6, BUTTON_Y, 228, BUTTON_H, isLast ? "Done" : "Next", _style->accent);
        return;
    }

    String state;
    if (_step == WIFI) {
        state = _isOnline ? "Connected to " + WiFi.SSID() : String("Not connected yet");
    } else if (isStepDone()) {
        state = _step == CITY ? weatherCity : String("Your key is saved");
    } else {
        state = !_isOnline ? "Needs Wi-Fi first" : _step == CITY ? "No city yet" : "No key yet";
    }
    _sprite->setFont(_style->bold.font);
    drawText(fitText(state, 228), 120, STATE_Y, _style->bold, isStepDone() ? _style->on : _style->warning);

    if (!isStepPossible()) {
        drawButton(6, BUTTON_Y, 228, BUTTON_H, "Next", _style->accent);
    } else {
        drawButton(6, BUTTON_Y, 111, BUTTON_H, isStepDone() ? "Change" : "Later", _style->tile);
        drawButton(123, BUTTON_Y, 111, BUTTON_H, isStepDone() ? "Next" : "Set up", _style->accent);
    }
}
