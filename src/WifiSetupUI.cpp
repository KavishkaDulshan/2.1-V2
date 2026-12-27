#include "WifiSetupUI.h"
#include <WiFi.h>

static const size_t MAX_NETWORKS = 20;
static const int MAX_SCAN_ATTEMPTS = 3;
static const unsigned long SCAN_SETTLE_MS = 300;

static const size_t MAX_SSID_LENGTH = 32;
static const size_t MIN_PASSWORD_LENGTH = 8;
static const size_t MAX_PASSWORD_LENGTH = 64;

static const unsigned long RADIO_SETTLE_MS = 500;
static const unsigned long DISCONNECT_TIMEOUT_MS = 2000;
static const unsigned long JOIN_GRACE_MS = 8000;    // Ignore early errors, the driver retries by itself
static const unsigned long JOIN_TIMEOUT_MS = 20000;

void WifiSetupUI::onOpen() {
    clearCredentials();
    startScan();
}

void WifiSetupUI::clearCredentials() {
    _hasNewCredentials = false;
    _password = "";
}

void WifiSetupUI::setState(State state) {
    _state = state;
    closeKeyboard();
}

void WifiSetupUI::enterSsid() {
    setState(State::ENTER_SSID);
    Field field;
    field.text = &_ssid;
    field.title = "Network name";
    field.submitLabel = "Next";
    field.maxLength = MAX_SSID_LENGTH;
    openKeyboard(field);
}

void WifiSetupUI::enterPassword() {
    setState(State::ENTER_PASSWORD);
    Field field;
    field.text = &_password;
    field.title = "Password";
    field.submitLabel = "Join";
    field.minLength = MIN_PASSWORD_LENGTH;
    field.maxLength = MAX_PASSWORD_LENGTH;
    field.allowEmpty = _isManualSsid; // A typed-in network may be open
    field.caption = _ssid;
    field.hint = "At least 8 characters";
    field.canHide = true;
    openKeyboard(field);
}

void WifiSetupUI::onSubmit() {
    if (_state == State::ENTER_SSID) enterPassword();
    else startJoin();
}

void WifiSetupUI::onBack() {
    switch (_state) {
        case State::ENTER_PASSWORD:
            if (_isManualSsid) enterSsid();
            else setState(State::LIST);
            break;
        case State::CONNECTING:
            WiFi.disconnect(); // The main loop goes back to the saved network
            setState(State::LIST);
            break;
        case State::ENTER_SSID:
        case State::FAILED:
            setState(State::LIST);
            break;
        default:
            setState(State::CLOSED);
            close();
            break;
    }
}

void WifiSetupUI::onUpdate() {
    bool isOnline = WiFi.status() == WL_CONNECTED;
    if (isOnline != _isOnline) _needsRedraw = true; // The list marks the network in use
    _isOnline = isOnline;
    updateScan();
    updateJoin();
}

// ================= SCANNING =================

void WifiSetupUI::startScan() {
    _networks.clear();
    _page = 0;
    _scanRunning = false;
    _scanFailed = false;
    _scanAttempts = 0;
    _scanTimer = millis();

    WiFi.mode(WIFI_STA);
    // The driver refuses to scan while it is trying to connect
    if (WiFi.status() != WL_CONNECTED) WiFi.disconnect();
    setState(State::SCANNING);
}

void WifiSetupUI::updateScan() {
    if (_state != State::SCANNING) return;

    if (!_scanRunning) {
        if (millis() - _scanTimer < SCAN_SETTLE_MS) return;
        _scanRunning = (WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING);
    }

    int count = _scanRunning ? WiFi.scanComplete() : WIFI_SCAN_FAILED;
    if (count == WIFI_SCAN_RUNNING) return;

    if (count >= 0) {
        collectScanResults(count);
        setState(State::LIST);
        return;
    }

    _scanRunning = false;
    if (++_scanAttempts < MAX_SCAN_ATTEMPTS) {
        if (WiFi.status() != WL_CONNECTED) WiFi.disconnect();
        _scanTimer = millis();
    } else {
        Serial.println("Wi-Fi setup: scan failed");
        _scanFailed = true;
        setState(State::LIST);
    }
}

void WifiSetupUI::collectScanResults(int count) {
    // Results arrive strongest first, so the first entry per name is the best one
    for (int i = 0; i < count && _networks.size() < MAX_NETWORKS; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue; // Hidden network

        bool known = false;
        for (const auto& network : _networks) {
            if (network.ssid == ssid) { known = true; break; }
        }
        if (!known) _networks.push_back({ssid, WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
    }
    WiFi.scanDelete();
    Serial.printf("Wi-Fi setup: %u networks found\n", (unsigned int)_networks.size());
}

int WifiSetupUI::pageCount() const {
    int count = _networks.size();
    return count == 0 ? 1 : (count + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
}

// ================= JOINING =================

void WifiSetupUI::startJoin() {
    _joinStep = JoinStep::PREPARE;
    setState(State::CONNECTING);
}

void WifiSetupUI::updateJoin() {
    if (_state != State::CONNECTING) return;

    unsigned long elapsed = millis() - _joinTimer;
    wl_status_t status = WiFi.status();

    switch (_joinStep) {
        case JoinStep::PREPARE:
            WiFi.mode(WIFI_STA);
            WiFi.disconnect();
            _joinTimer = millis();
            _joinStep = JoinStep::WAIT_DISCONNECT;
            break;

        case JoinStep::WAIT_DISCONNECT:
            // Wait for the old link to drop, otherwise its status looks like success
            if (elapsed < RADIO_SETTLE_MS) break;
            if (status == WL_CONNECTED && elapsed < DISCONNECT_TIMEOUT_MS) break;
            Serial.println("Wi-Fi setup: joining " + _ssid);
            WiFi.begin(_ssid.c_str(), _password.c_str());
            _joinTimer = millis();
            _joinStep = JoinStep::JOINING;
            break;

        case JoinStep::JOINING:
            if (status == WL_CONNECTED) {
                _hasNewCredentials = true;
                setState(State::CONNECTED);
            } else if (elapsed > JOIN_GRACE_MS && status == WL_NO_SSID_AVAIL) {
                failJoin("Network not found");
            } else if (elapsed > JOIN_TIMEOUT_MS ||
                       (elapsed > JOIN_GRACE_MS && (status == WL_CONNECT_FAILED || status == WL_CONNECTION_LOST))) {
                failJoin(_password.length() > 0 ? "Check the password" : "No response");
            }
            break;
    }
}

void WifiSetupUI::failJoin(const String& reason) {
    Serial.println("Wi-Fi setup: join failed - " + reason);
    WiFi.disconnect(); // Stop the driver retrying with the rejected credentials
    _failReason = reason;
    setState(State::FAILED);
}

// ================= TOUCH =================

void WifiSetupUI::onPageTap(int16_t x, int16_t y) {
    switch (_state) {
        case State::LIST:
            handleListTap(x, y);
            break;
        case State::CONNECTED:
            if (y >= BUTTON_Y) onBack();
            break;
        case State::FAILED:
            if (y < BUTTON_Y) break;
            if (x < 120) setState(State::LIST);
            else if (_isSecured) enterPassword(); // Keeps the typed password for editing
            else startJoin();
            break;
        default:
            break;
    }
}

void WifiSetupUI::handleListTap(int16_t x, int16_t y) {
    if (y >= BUTTON_Y) {
        if (x < 81) {
            startScan();
        } else if (x < 159) {
            _isManualSsid = true;
            _isSecured = true;
            _ssid = "";
            _password = "";
            enterSsid();
        } else {
            _page = (_page + 1) % pageCount();
            _needsRedraw = true;
        }
        return;
    }

    int row = rowAt(y);
    size_t index = _page * ROWS_PER_PAGE + row;
    if (row == -1 || index >= _networks.size()) return;

    _isManualSsid = false;
    _isSecured = _networks[index].secured;
    _ssid = _networks[index].ssid;
    _password = "";
    if (_isSecured) enterPassword();
    else startJoin();
}

// ================= DRAWING =================

void WifiSetupUI::onPageDraw() {
    drawHeader("Wi-Fi");

    switch (_state) {
        case State::SCANNING:
            drawMessage("Scanning...", "");
            break;
        case State::LIST:
            drawList();
            break;
        case State::CONNECTING:
            drawMessage("Connecting to", _ssid);
            break;
        case State::CONNECTED:
            drawMessage("Connected to", _ssid, PageMood::GOOD);
            drawButton(6, BUTTON_Y, 228, BUTTON_H, "Done", _style->accent);
            break;
        case State::FAILED:
            drawMessage("Could not connect", _failReason, PageMood::BAD);
            drawButton(6, BUTTON_Y, 111, BUTTON_H, "Networks", _style->tile);
            drawButton(123, BUTTON_Y, 111, BUTTON_H, "Try again", _style->accent);
            break;
        default:
            break;
    }
}

void WifiSetupUI::drawSignal(int x, int y, int32_t rssi) {
    int level = (rssi > -55) ? 4 : (rssi > -67) ? 3 : (rssi > -78) ? 2 : 1;
    for (int i = 0; i < 4; i++) {
        int h = 4 + i * 4;
        _sprite->fillRect(x + i * 5, y + 8 - h, 3, h, i < level ? _style->text : _style->dim);
    }
}

void WifiSetupUI::drawList() {
    if (_networks.empty()) {
        drawMessage(_scanFailed ? "Scan failed" : "No networks found", "Tap Rescan", PageMood::BAD);
    }

    String currentSsid = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : String();
    for (int row = 0; row < ROWS_PER_PAGE; row++) {
        size_t index = _page * ROWS_PER_PAGE + row;
        if (index >= _networks.size()) break;

        const Network& network = _networks[index];
        int midY = rowTop(row) + ROW_H / 2;
        drawRow(row, network.ssid, network.secured ? 170 : 122, network.ssid == currentSsid ? _style->chosen : _style->tile);
        if (!network.secured) drawText("open", 193, midY, _style->normal, _style->text, middle_right);
        drawSignal(203, midY, network.rssi);
    }

    drawButton(6, BUTTON_Y, 72, BUTTON_H, "Rescan", _style->tile);
    drawButton(84, BUTTON_Y, 72, BUTTON_H, "Other", _style->tile);
    if (pageCount() > 1) {
        drawButton(162, BUTTON_Y, 72, BUTTON_H, "More", _style->tile);
    }
}
