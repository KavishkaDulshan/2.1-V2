#include "DashboardUI.h"
#include <WiFi.h>

// Color Palette
#define COLOR_BG      0x18E3 // Dark Gray/Blue background
#define COLOR_TILE    0x2124 // Lighter Gray for tiles
#define COLOR_WARN    0xF800 // Red for errors/disconnects
#define COLOR_DANGER  0xB800 // Dark red for the restart button
#define COLOR_SUCCESS 0x07E0 // Green for connected/OK
#define COLOR_VOLUME  0xFCA0 // Orange
#define COLOR_TEXT    0xFFFF // White

static const unsigned long RELEASE_DEBOUNCE_MS = 40; // Resistive panel drops out briefly mid-press

static const int SLIDER_X = 20;
static const int SLIDER_Y = 70;
static const int SLIDER_W = 200;
static const int SLIDER_H = 40;

static const int TILE_Y = 130;
static const int TILE_H = 80;
static const int RESTART_Y = 225; // The restart tile. "Cancel" takes its place, so a double tap cannot restart
static const int RESTART_H = 75;
static const int CONFIRM_Y = 140;
static const int CONFIRM_H = 60;

void DashboardUI::init(lgfx::LGFX_Device* display) {
    _display = display;
    _sprite = new LGFX_Sprite(_display);

    // 240x320 full screen sprite
    _sprite->setPsram(true);
    _sprite->createSprite(240, 320);
    _sprite->setTextDatum(middle_center);
}

void DashboardUI::reset(bool isTouched, int16_t touchX, int16_t touchY) {
    _wantsToClose = false;
    _needsRedraw = true;
    _isConfirmingRestart = false;
    _wasTouched = isTouched;
    _lastTouchMs = millis();
    _firstTouchX = touchX;
    _isDraggingVolume = false;
}

// ================= STATE =================

void DashboardUI::setVolume(uint8_t volume) {
    if (volume == _volume) return;
    _volume = volume;
    _needsRedraw = true;
}

void DashboardUI::setWifiStatus(bool connected, const String& ssid) {
    if (connected == _wifiConnected && ssid == _wifiSsid) return;
    _wifiConnected = connected;
    _wifiSsid = ssid;
    _needsRedraw = true;
}

void DashboardUI::setApiStatus(bool hasKey) {
    if (hasKey == _hasApiKey) return;
    _hasApiKey = hasKey;
    _needsRedraw = true;
}

bool DashboardUI::takeVolumeChange() {
    bool hasChange = _hasVolumeChange;
    _hasVolumeChange = false;
    return hasChange;
}

// ================= TOUCH =================

void DashboardUI::update(bool isTouched, int16_t touchX, int16_t touchY) {
    if (!isTouched) {
        if (!_wasTouched || millis() - _lastTouchMs <= RELEASE_DEBOUNCE_MS) return;
        _wasTouched = false;
        if (_isDraggingVolume && _volume != _volumeBeforeDrag) _hasVolumeChange = true;
        _isDraggingVolume = false;
        return;
    }

    _lastTouchMs = millis();
    if (!_wasTouched) {
        _wasTouched = true;
        _firstTouchX = touchX;
        onPress(touchX, touchY);
    }

    if (_isDraggingVolume) {
        setVolume(constrain(touchX - SLIDER_X, 0, SLIDER_W) * 100 / SLIDER_W);
    } else if (touchX - _firstTouchX < -50) { // Swipe left to close
        _wantsToClose = true;
    }
}

void DashboardUI::onPress(int16_t x, int16_t y) {
    if (x > 200 && y < 40) {
        _wantsToClose = true;
    } else if (_isConfirmingRestart) {
        if (y >= CONFIRM_Y && y < CONFIRM_Y + CONFIRM_H) {
            ESP.restart();
        } else if (y >= RESTART_Y) {
            _isConfirmingRestart = false;
            _needsRedraw = true;
        }
    } else if (y >= SLIDER_Y - 10 && y < SLIDER_Y + SLIDER_H + 10) {
        _isDraggingVolume = true;
        _volumeBeforeDrag = _volume;
    } else if (y >= TILE_Y && y < TILE_Y + TILE_H) {
        if (x < 120) WiFi.reconnect();
    } else if (y >= RESTART_Y) {
        _isConfirmingRestart = true;
        _needsRedraw = true;
    }
}

// ================= DRAWING =================

void DashboardUI::draw() {
    if (!_needsRedraw) return;
    _needsRedraw = false;

    _sprite->fillSprite(COLOR_BG);

    // Header
    _sprite->setTextSize(1.5);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString("CONTROL CENTER", 120, 20);
    drawCloseButton();

    if (_isConfirmingRestart) drawRestartQuestion();
    else drawControls();

    _sprite->pushSprite(0, 0);
}

void DashboardUI::drawControls() {
    drawVolumeSlider();

    drawTile(10, TILE_Y, 105, TILE_H, _wifiConnected ? COLOR_SUCCESS : COLOR_WARN, "Wi-Fi", _wifiConnected ? _wifiSsid : "Offline");
    drawTile(125, TILE_Y, 105, TILE_H, _hasApiKey ? COLOR_SUCCESS : COLOR_WARN, "API Key", _hasApiKey ? "Ready" : "Missing");
    drawTile(10, RESTART_Y, 220, RESTART_H, COLOR_WARN, "System", "RESTART");
}

void DashboardUI::drawRestartQuestion() {
    _sprite->setTextSize(1.5);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString("Restart the robot?", 120, 80);
    _sprite->drawString("Settings are kept.", 120, 105);

    _sprite->fillRoundRect(10, CONFIRM_Y, 220, CONFIRM_H, 8, COLOR_DANGER);
    _sprite->drawString("Restart", 120, CONFIRM_Y + CONFIRM_H / 2);
    _sprite->fillRoundRect(10, RESTART_Y, 220, RESTART_H, 8, COLOR_TILE);
    _sprite->drawString("Cancel", 120, RESTART_Y + RESTART_H / 2);
}

void DashboardUI::drawTile(int x, int y, int w, int h, uint16_t color, const String& label, const String& value) {
    _sprite->fillRoundRect(x, y, w, h, 8, COLOR_TILE);

    _sprite->setTextSize(1);
    _sprite->setTextColor(color);
    _sprite->drawString(label, x + w / 2, y + 25);

    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString(value, x + w / 2, y + 50);
}

void DashboardUI::drawVolumeSlider() {
    _sprite->setTextSize(1.5);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString("Volume " + String(_volume) + "%", 120, SLIDER_Y - 15);

    _sprite->fillRoundRect(SLIDER_X, SLIDER_Y, SLIDER_W, SLIDER_H, SLIDER_H / 2, COLOR_TILE);
    int fillW = SLIDER_W * _volume / 100;
    if (fillW > SLIDER_H) {
        _sprite->fillRoundRect(SLIDER_X, SLIDER_Y, fillW, SLIDER_H, SLIDER_H / 2, COLOR_VOLUME);
    } else if (fillW > 0) {
        _sprite->fillCircle(SLIDER_X + SLIDER_H / 2, SLIDER_Y + SLIDER_H / 2, SLIDER_H / 2, COLOR_VOLUME);
    }
}

void DashboardUI::drawCloseButton() {
    _sprite->fillCircle(215, 20, 15, COLOR_TILE);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString("X", 215, 20);
}
