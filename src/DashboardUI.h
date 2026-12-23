#ifndef DASHBOARD_UI_H
#define DASHBOARD_UI_H

#include <Arduino.h>
#include <LovyanGFX.hpp>

class DashboardUI {
public:
    // Initialize with the main display pointer
    void init(lgfx::LGFX_Device* display);

    // Reset state when opening, seed with current touch state to prevent accidental immediate clicks
    void reset(bool isTouched, int16_t touchX, int16_t touchY);

    void update(bool isTouched, int16_t touchX, int16_t touchY);
    void draw();
    void forceRedraw() { _needsRedraw = true; }

    // Check if the user wants to close the dashboard
    bool wantsToClose() const { return _wantsToClose; }

    // True once when the volume slider is let go at a new value. Saving on every step would wear out the flash
    bool takeVolumeChange();
    uint8_t getVolume() const { return _volume; }

    // Setters for external state
    void setVolume(uint8_t volume);
    void setWifiStatus(bool connected, const String& ssid);
    void setApiStatus(bool hasKey);

private:
    lgfx::LGFX_Device* _display = nullptr;
    LGFX_Sprite* _sprite = nullptr;

    bool _needsRedraw = true;
    bool _wantsToClose = false;
    bool _isConfirmingRestart = false;

    // States
    uint8_t _volume = 50;
    bool _wifiConnected = false;
    String _wifiSsid = "Disconnected";
    bool _hasApiKey = false;

    // Touch Interaction state
    bool _wasTouched = false;
    unsigned long _lastTouchMs = 0;
    int16_t _firstTouchX = 0;
    bool _isDraggingVolume = false;
    uint8_t _volumeBeforeDrag = 0;
    bool _hasVolumeChange = false;

    void onPress(int16_t x, int16_t y);

    // Helper functions for drawing
    void drawControls();
    void drawRestartQuestion();
    void drawTile(int x, int y, int w, int h, uint16_t color, const String& label, const String& value);
    void drawVolumeSlider();
    void drawCloseButton();
};

#endif // DASHBOARD_UI_H
