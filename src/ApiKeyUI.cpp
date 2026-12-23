#include "ApiKeyUI.h"
#include "RobotControl.h"
#include <WiFi.h>

static const size_t MIN_KEY_LENGTH = 20;
static const size_t MAX_KEY_LENGTH = 100;

void ApiKeyUI::onOpen() {
    _key = "gsk_"; // Every Groq key starts with this
    enterKey();
}

void ApiKeyUI::setState(State state) {
    _state = state;
    closeKeyboard();
}

void ApiKeyUI::enterKey() {
    setState(State::ENTER);
    Field field;
    field.text = &_key;
    field.title = "AI KEY";
    field.submitLabel = "Save";
    field.minLength = MIN_KEY_LENGTH;
    field.maxLength = MAX_KEY_LENGTH;
    field.caption = "Groq key from console.groq.com";
    field.isLong = true;
    openKeyboard(field);
}

void ApiKeyUI::onSubmit() {
    if (WiFi.status() != WL_CONNECTED) {
        save(false);
        return;
    }
    _checkStarted = false;
    setState(State::CHECKING);
}

void ApiKeyUI::onUpdate() {
    if (_state != State::CHECKING) return;

    // The check has to wait its turn if the robot is in the middle of a conversation
    if (!_checkStarted) {
        _checkStarted = startApiKeyCheck(_key);
        return;
    }

    switch (apiKeyState()) {
        case KeyState::VALID:    save(true); break;
        case KeyState::UNKNOWN:  save(false); break;
        case KeyState::REJECTED: setState(State::REJECTED); break;
        default: break;
    }
}

void ApiKeyUI::save(bool verified) {
    saveApiKey(_key);
    _key = "";
    _verified = verified;
    setState(State::SAVED);
}

void ApiKeyUI::onBack() {
    if (_state == State::ENTER || _state == State::SAVED) {
        _key = "";
        close();
    } else {
        enterKey(); // Keeps the typed key for editing
    }
}

void ApiKeyUI::onPageTap(int16_t x, int16_t y) {
    if (y >= BUTTON_Y && _state != State::CHECKING) onBack();
}

void ApiKeyUI::onPageDraw() {
    drawHeader("AI KEY");

    switch (_state) {
        case State::CHECKING:
            drawMessage("Checking the key...", "");
            break;
        case State::REJECTED:
            drawMessage("Groq rejected this key", "Look for a typo");
            drawButton(10, BUTTON_Y, 220, BUTTON_H, "Edit key", COLOR_ACCENT);
            break;
        case State::SAVED:
            drawMessage("Key saved", _verified ? "Ready to talk" : "Could not check it");
            drawButton(10, BUTTON_Y, 220, BUTTON_H, "Done", COLOR_ACCENT);
            break;
        default:
            break;
    }
}
