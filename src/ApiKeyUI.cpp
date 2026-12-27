#include "ApiKeyUI.h"
#include "RobotControl.h"
#include <WiFi.h>

static const size_t MIN_KEY_LENGTH = 20;
static const size_t MAX_KEY_LENGTH = 100;

static const unsigned long PHONE_PAGE_MS = 5 * 60000UL; // Without a key from the phone
static const unsigned long LAST_WORD_MS = 10000;        // The phone asks every second whether the key was saved

// Clear of the menu tile that opens this page, so a double tap cannot reach these buttons
static const int PHONE_BUTTON_Y = 138;
static const int TYPE_BUTTON_Y = 194;

static const int CODE_VERSION = 3; // 29 x 29 squares, enough for 53 characters
static const int CODE_SIZE = 29 * 6;
static const int CODE_MARGIN = 4 * 6; // The white edge that phones need
static const int CODE_X = 9, CODE_Y = 70;

void ApiKeyUI::onOpen() {
    _hasOldKey = hasApiKey();
    choose();
}

void ApiKeyUI::choose() {
    _server.stop();
    _key = "";
    setState(State::CHOOSE);
}

void ApiKeyUI::setState(State state) {
    _state = state;
    closeKeyboard();
}

// ================= TYPED HERE =================

void ApiKeyUI::enterKey() {
    _isFromPhone = false;
    setState(State::ENTER);
    Field field;
    field.text = &_key;
    field.title = "AI key";
    field.submitLabel = "Save";
    field.minLength = MIN_KEY_LENGTH;
    field.maxLength = MAX_KEY_LENGTH;
    field.caption = "From console.groq.com";
    field.isLong = true;
    openKeyboard(field);
}

void ApiKeyUI::onSubmit() {
    if (WiFi.status() != WL_CONNECTED) {
        save(false);
        return;
    }
    checkKey();
}

// ================= PASTED ON A PHONE =================

void ApiKeyUI::showCode(const String& note) {
    if (!_server.isRunning() && !_server.start()) {
        if (WiFi.status() != WL_CONNECTED) showProblem("No Wi-Fi", "Connect it first");
        else showProblem("Could not open the page", "Try again in a moment");
        return;
    }
    _phoneNote = note;
    _phoneTimer = millis();
    setState(State::PHONE);
}

void ApiKeyUI::showProblem(const String& line1, const String& line2) {
    _server.stop();
    _problem1 = line1;
    _problem2 = line2;
    setState(State::PROBLEM);
}

void ApiKeyUI::updatePhone() {
    if (_state == State::PHONE) {
        if (_server.takeKey(_key)) {
            _isFromPhone = true;
            checkKey();
        } else if (WiFi.status() != WL_CONNECTED) {
            showProblem("The Wi-Fi is gone", "Try again");
        } else if (millis() - _phoneTimer > PHONE_PAGE_MS) {
            showProblem("Closed after 5 minutes", "Nothing was changed");
        }
    } else if (_state == State::SAVED && _server.isRunning()) {
        if (_server.hasPhoneSeenState() || millis() - _phoneTimer > LAST_WORD_MS) _server.stop();
    }
}

// The key did not work. The QR code comes back, and the page on the phone is still open
void ApiKeyUI::finishPhone(PhoneKeyServer::State result, const String& note) {
    _server.setState(result);
    _key = "";
    showCode(note);
}

// ================= CHECKING =================

void ApiKeyUI::checkKey() {
    _checkStarted = false;
    setState(State::CHECKING);
}

void ApiKeyUI::onUpdate() {
    updatePhone();
    if (_state != State::CHECKING) return;

    // The check has to wait its turn if the robot is in the middle of a conversation
    if (!_checkStarted) {
        _checkStarted = startApiKeyCheck(_key);
        return;
    }

    switch (apiKeyState()) {
        case KeyState::VALID:    save(true); break;
        case KeyState::UNKNOWN: // A pasted key is quickly sent again, a typed one is too much work to lose
            if (_isFromPhone) finishPhone(PhoneKeyServer::State::FAILED, "Could not check the key");
            else save(false);
            break;
        case KeyState::REJECTED:
            if (_isFromPhone) finishPhone(PhoneKeyServer::State::REJECTED, "Groq rejected that key");
            else setState(State::REJECTED);
            break;
        default: break;
    }
}

void ApiKeyUI::save(bool verified) {
    saveApiKey(_key);
    _key = "";
    _verified = verified;
    _server.setState(PhoneKeyServer::State::SAVED);
    _phoneTimer = millis();
    setState(State::SAVED);
}

// ================= TOUCH =================

void ApiKeyUI::onBack() {
    switch (_state) {
        case State::CHOOSE:
        case State::SAVED:
            _server.stop();
            close();
            break;
        case State::CHECKING:
            if (_isFromPhone) choose();
            else enterKey(); // Keeps the typed key for editing
            break;
        case State::REJECTED:
            enterKey();
            break;
        default:
            choose();
            break;
    }
}

void ApiKeyUI::onPageTap(int16_t x, int16_t y) {
    if (_state == State::CHOOSE) {
        if (y >= PHONE_BUTTON_Y && y < PHONE_BUTTON_Y + BUTTON_H) {
            showCode("");
        } else if (y >= TYPE_BUTTON_Y && y < TYPE_BUTTON_Y + BUTTON_H) {
            _key = "gsk_"; // Every Groq key starts with this
            enterKey();
        }
    } else if (y >= BUTTON_Y && (_state == State::PROBLEM || _state == State::REJECTED || _state == State::SAVED)) {
        onBack();
    }
}

// ================= DRAWING =================

void ApiKeyUI::drawCode() {
    drawText(_phoneNote.length() > 0 ? _phoneNote : String("Scan me with your phone"), 120, 57, _style->normal,
             _phoneNote.length() > 0 ? _style->warning : _style->text);
    _sprite->fillRect(CODE_X, CODE_Y, CODE_SIZE + 2 * CODE_MARGIN, CODE_SIZE + 2 * CODE_MARGIN, TFT_WHITE);
    _sprite->qrcode(_server.url(), CODE_X + CODE_MARGIN, CODE_Y + CODE_MARGIN, CODE_SIZE, CODE_VERSION);
    _sprite->setFont(_style->normal.font);
    drawText(fitText("Same Wi-Fi: " + WiFi.SSID(), 232), 120, 305, _style->normal, _style->dim);
}

void ApiKeyUI::onPageDraw() {
    drawHeader("AI key");

    switch (_state) {
        case State::CHOOSE:
            drawText(_hasOldKey ? "A key is saved" : "No key yet", 120, 64, _style->bold, _hasOldKey ? _style->on : _style->warning);
            drawText("You get a key at", 120, 92, _style->normal, _style->text);
            drawText("console.groq.com", 120, 114, _style->normal, _style->text);
            drawButton(6, PHONE_BUTTON_Y, 228, BUTTON_H, "Use my phone", _style->accent);
            drawButton(6, TYPE_BUTTON_Y, 228, BUTTON_H, "Type it here", _style->tile);
            break;
        case State::PHONE:
            drawCode();
            break;
        case State::PROBLEM:
            drawMessage(_problem1, _problem2, PageMood::BAD);
            drawButton(6, BUTTON_Y, 228, BUTTON_H, "OK", _style->accent);
            break;
        case State::CHECKING:
            drawMessage("Checking the key...", "");
            break;
        case State::REJECTED:
            drawMessage("Groq rejected this key", "Look for a typo", PageMood::BAD);
            drawButton(6, BUTTON_Y, 228, BUTTON_H, "Edit key", _style->accent);
            break;
        case State::SAVED:
            drawMessage("Key saved", _verified ? "Ready to talk" : "Could not check it", PageMood::GOOD);
            drawButton(6, BUTTON_Y, 228, BUTTON_H, "Done", _style->accent);
            break;
        default:
            break;
    }
}
