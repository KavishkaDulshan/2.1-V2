#include "SettingsUI.h"
#include "RobotControl.h"
#include "RobotEyes.h"

extern RobotEyes eyes;

// Grid: 2 columns of 4 tiles
static const char* const TILES[] = {"Display", "Status Bar", "Timer", "Alarm", "Weather", "Wi-Fi", "AI Key", "Reset"};
static const int TILE_COUNT = 8;
static const int TILE_Y = 48;
static const int TILE_H = 60;
static const int TILE_PITCH = 67;

// White, yellow, orange, red, green, cyan
static const uint16_t CLOCK_COLORS[] = {0xFFFF, 0xFFE0, 0xFD20, 0xF800, 0x07E0, 0x07FF};
static const int CLOCK_COLOR_COUNT = 6;
static const int SWATCH_Y = 225;
static const int SWATCH_PITCH = 37;

static const int DRUM_TOP = 80;
static const int DRUM_BOTTOM = 240;
static const int DRUM_CENTER = 160;
static const int DRUM_ITEM_H = 40;

static const int CANCEL_TIMER_Y = 200; // Away from START, so a double tap cannot cancel a new timer
static const int ERASE_Y = 170;

static String twoDigits(int value) {
    return (value < 10 ? "0" : "") + String(value);
}

// ================= DRUM =================

void SettingsUI::Drum::set(int lowest, int highest, int value) {
    minValue = lowest;
    maxValue = highest;
    velocity = 0;
    scrollY = (constrain(value, lowest, highest) - lowest) * DRUM_ITEM_H;
}

int SettingsUI::Drum::value() const {
    int index = (int)lroundf(scrollY / DRUM_ITEM_H);
    return constrain(minValue + index, minValue, maxValue);
}

void SettingsUI::Drum::drag(int16_t dy) {
    float maxScroll = (maxValue - minValue) * DRUM_ITEM_H;
    scrollY = constrain(scrollY - dy, 0.0f, maxScroll);
    velocity = -dy * 0.5f;
}

bool SettingsUI::Drum::settle() {
    if (fabsf(velocity) > 1.0f) {
        float maxScroll = (maxValue - minValue) * DRUM_ITEM_H;
        scrollY = constrain(scrollY + velocity, 0.0f, maxScroll);
        velocity *= 0.85f;
        return true;
    }
    velocity = 0;

    float target = (value() - minValue) * DRUM_ITEM_H;
    if (scrollY == target) return false;
    scrollY += (target - scrollY) * 0.3f;
    if (fabsf(target - scrollY) < 0.5f) scrollY = target;
    return true;
}

// ================= NAVIGATION =================

SettingsLink SettingsUI::takeLink() {
    SettingsLink link = _link;
    _link = SettingsLink::NONE;
    return link;
}

void SettingsUI::onOpen() {
    _link = SettingsLink::NONE;
    openMenu(LEVEL_GRID);
}

void SettingsUI::openMenu(MenuLevel menu) {
    _menu = menu;
    _activeDrum = -1;
    _needsRedraw = true;

    if (menu == LEVEL_TIMER) {
        _timerMinutesLeft = timerMinutesLeft();
        _drums[0].set(1, 120, _timerMinutes);
    } else if (menu == LEVEL_ALARM) {
        int alarm = getAlarm();
        if (alarm < 0) alarm = 7 * 60;
        _drums[0].set(0, 23, alarm / 60);
        _drums[1].set(0, 59, alarm % 60);
    }
}

void SettingsUI::onBack() {
    if (_menu == LEVEL_GRID) close();
    else openMenu(LEVEL_GRID);
}

void SettingsUI::onSwipeRight() {
    onBack();
}

int SettingsUI::drumCount() const {
    if (_menu == LEVEL_TIMER) return _timerMinutesLeft > 0 ? 0 : 1;
    if (_menu == LEVEL_ALARM) return 2;
    return 0;
}

void SettingsUI::onUpdate() {
    for (int i = 0; i < drumCount(); i++) {
        if (i != _activeDrum && _drums[i].settle()) _needsRedraw = true;
    }

    // The alarm switches itself off after ringing
    if (_menu == LEVEL_ALARM && getAlarm() != _shownAlarm) _needsRedraw = true;

    // Count down, and go back to the drum when the timer ends
    if (_menu == LEVEL_TIMER && timerMinutesLeft() != _timerMinutesLeft) {
        _timerMinutesLeft = timerMinutesLeft();
        _activeDrum = -1;
        _needsRedraw = true;
    }
}

// ================= TOUCH =================

void SettingsUI::onPress(int16_t x, int16_t y) {
    if (y < DRUM_TOP || y > DRUM_BOTTOM || drumCount() == 0) return;
    _activeDrum = (drumCount() == 2 && x >= 120) ? 1 : 0;
    _drums[_activeDrum].velocity = 0;
}

void SettingsUI::onDrag(int16_t dy) {
    if (_activeDrum == -1) return;
    _drums[_activeDrum].drag(dy);
    if (dy != 0) _needsRedraw = true;
}

void SettingsUI::onRelease() {
    _activeDrum = -1; // onUpdate() lets it coast from here
}

void SettingsUI::onTap(int16_t x, int16_t y) {
    switch (_menu) {
        case LEVEL_GRID:       handleGridTap(x, y); break;
        case LEVEL_DISPLAY:    handleDisplayTap(x, y); break;
        case LEVEL_STATUS_BAR: handleStatusBarTap(y); break;
        case LEVEL_TIMER:      handleTimerTap(y); break;
        case LEVEL_ALARM:      handleAlarmTap(x, y); break;
        case LEVEL_RESET:      handleResetTap(y); break;
    }
    _needsRedraw = true;
}

void SettingsUI::handleGridTap(int16_t x, int16_t y) {
    if (y < TILE_Y) return;
    int tile = (y - TILE_Y) / TILE_PITCH * 2 + (x < 120 ? 0 : 1);
    switch (tile) {
        case 0: openMenu(LEVEL_DISPLAY); break;
        case 1: openMenu(LEVEL_STATUS_BAR); break;
        case 2: openMenu(LEVEL_TIMER); break;
        case 3: openMenu(LEVEL_ALARM); break;
        case 4: _link = SettingsLink::WEATHER; break;
        case 5: _link = SettingsLink::WIFI; break;
        case 6: _link = SettingsLink::AI_KEY; break;
        case 7: openMenu(LEVEL_RESET); break;
    }
}

void SettingsUI::handleDisplayTap(int16_t x, int16_t y) {
    if (y > 60 && y < 110) {
        setClockMode(true);
    } else if (y > 120 && y < 170) {
        setClockMode(false);
    } else if (y >= SWATCH_Y && y < SWATCH_Y + 40 && x >= 10) {
        int index = (x - 10) / SWATCH_PITCH;
        if (index < CLOCK_COLOR_COUNT) setClockColor(CLOCK_COLORS[index]);
    }
}

void SettingsUI::handleStatusBarTap(int16_t y) {
    bool enabled = eyes.enableStatusBar, wifi = eyes.sbShowWifi, time = eyes.sbShowTime;
    if (y > 60 && y < 110) enabled = !enabled;
    else if (enabled && y > 120 && y < 170) wifi = !wifi;
    else if (enabled && y > 180 && y < 230) time = !time;
    else return;
    setStatusBar(enabled, wifi, time);
}

void SettingsUI::handleTimerTap(int16_t y) {
    if (_timerMinutesLeft > 0) {
        if (y >= CANCEL_TIMER_Y && y < CANCEL_TIMER_Y + BUTTON_H) stopTimer();
    } else if (y >= BUTTON_Y) {
        _timerMinutes = _drums[0].value();
        startTimer(_timerMinutes);
    }
}

void SettingsUI::handleAlarmTap(int16_t x, int16_t y) {
    if (y < BUTTON_Y) return;
    if (x < 120) setAlarm(-1);
    else setAlarm(_drums[0].value() * 60 + _drums[1].value());
}

void SettingsUI::handleResetTap(int16_t y) {
    if (y >= BUTTON_Y) openMenu(LEVEL_GRID);
    else if (y >= ERASE_Y && y < ERASE_Y + BUTTON_H) factoryReset();
}

// ================= DRAWING =================

void SettingsUI::onDraw() {
    switch (_menu) {
        case LEVEL_GRID:       drawGrid(); break;
        case LEVEL_DISPLAY:    drawDisplayMenu(); break;
        case LEVEL_STATUS_BAR: drawStatusBarMenu(); break;
        case LEVEL_TIMER:      drawTimerMenu(); break;
        case LEVEL_ALARM:      drawAlarmMenu(); break;
        case LEVEL_RESET:      drawResetMenu(); break;
    }
}

void SettingsUI::drawGrid() {
    drawHeader("SETTINGS");
    for (int i = 0; i < TILE_COUNT; i++) {
        drawButton(i % 2 == 0 ? 10 : 125, TILE_Y + i / 2 * TILE_PITCH, 105, TILE_H, TILES[i], COLOR_TILE);
    }
}

void SettingsUI::drawDisplayMenu() {
    bool isClock = (eyes.baseEmotion == CLOCK_MODE);
    drawHeader("DISPLAY");
    drawButton(10, 60, 220, 50, "Clock Mode", isClock ? COLOR_ACCENT : COLOR_TILE);
    drawButton(10, 120, 220, 50, "Robot Eyes", isClock ? COLOR_TILE : COLOR_ACCENT);

    _sprite->setTextColor(COLOR_DIM);
    _sprite->drawString("Clock colour", 120, 205);
    for (int i = 0; i < CLOCK_COLOR_COUNT; i++) {
        int x = 10 + i * SWATCH_PITCH;
        _sprite->fillRoundRect(x + 4, SWATCH_Y + 4, 27, 32, 5, CLOCK_COLORS[i]);
        if (eyes.clockColor == CLOCK_COLORS[i]) _sprite->drawRoundRect(x, SWATCH_Y, 35, 40, 8, COLOR_TEXT);
    }
}

void SettingsUI::drawToggleItem(int y, const String& label, bool state) {
    _sprite->fillRoundRect(10, y, 220, 50, 8, COLOR_TILE);
    _sprite->setTextSize(1.5);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->setTextDatum(middle_left);
    _sprite->drawString(label, 20, y + 25);

    _sprite->fillRoundRect(180, y + 15, 30, 20, 10, state ? COLOR_ON : COLOR_DIM);
    _sprite->fillCircle(state ? 200 : 190, y + 25, 8, COLOR_TEXT);
}

void SettingsUI::drawStatusBarMenu() {
    drawHeader("STATUS BAR");
    drawToggleItem(60, "Enable Bar", eyes.enableStatusBar);
    if (eyes.enableStatusBar) {
        drawToggleItem(120, "Show Wi-Fi", eyes.sbShowWifi);
        drawToggleItem(180, "Show Time", eyes.sbShowTime);
    }
}

void SettingsUI::drawDrum(const Drum& drum, int cx, int w, const String& unit) {
    _sprite->drawRoundRect(cx - w / 2, DRUM_CENTER - DRUM_ITEM_H / 2, w, DRUM_ITEM_H, 8, COLOR_ACCENT);
    _sprite->setTextDatum(middle_center);
    _sprite->setClipRect(0, DRUM_TOP, 240, DRUM_BOTTOM - DRUM_TOP);

    for (int value = drum.minValue; value <= drum.maxValue; value++) {
        float y = DRUM_CENTER + (value - drum.minValue) * DRUM_ITEM_H - drum.scrollY;
        float distance = fabsf(y - DRUM_CENTER);
        if (distance > 100) continue;

        _sprite->setTextSize(2.0f - distance / 100.0f); // Smaller further away
        _sprite->setTextColor(distance < DRUM_ITEM_H / 2 ? COLOR_TEXT : COLOR_DIM);
        _sprite->drawString((unit.length() == 0 ? twoDigits(value) : String(value)) + unit, cx, (int)y);
    }
    _sprite->clearClipRect();
}

void SettingsUI::drawTimerMenu() {
    drawHeader("TIMER");
    if (_timerMinutesLeft > 0) {
        drawMessage("Timer running", String(_timerMinutesLeft) + " min left");
        drawButton(10, CANCEL_TIMER_Y, 220, BUTTON_H, "Cancel timer", COLOR_TILE);
    } else {
        drawDrum(_drums[0], 120, 130, " min");
        drawButton(10, BUTTON_Y, 220, BUTTON_H, "START", COLOR_ACCENT);
    }
}

void SettingsUI::drawAlarmMenu() {
    drawHeader("ALARM");

    int alarm = _shownAlarm = getAlarm();
    String status = alarm < 0 ? String("Alarm is off") : "Rings at " + twoDigits(alarm / 60) + ":" + twoDigits(alarm % 60);
    _sprite->setTextColor(alarm < 0 ? COLOR_DIM : COLOR_ON);
    _sprite->drawString(status, 120, 52);
    if (!isClockSet()) {
        _sprite->setTextSize(1);
        _sprite->setTextColor(COLOR_DIM);
        _sprite->drawString("Needs Wi-Fi to know the time", 120, 68);
    }

    drawDrum(_drums[0], 70, 80, "");
    drawDrum(_drums[1], 170, 80, "");
    _sprite->setTextSize(2);
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString(":", 120, DRUM_CENTER);

    drawButton(10, BUTTON_Y, 105, BUTTON_H, "Turn off", COLOR_TILE);
    drawButton(125, BUTTON_Y, 105, BUTTON_H, "Set", COLOR_ACCENT);
}

void SettingsUI::drawResetMenu() {
    drawHeader("RESET");
    _sprite->setTextColor(COLOR_TEXT);
    _sprite->drawString("Erase everything?", 120, 80);
    _sprite->setTextColor(COLOR_DIM);
    _sprite->drawString("Wi-Fi, AI key, city", 120, 110);
    _sprite->drawString("and all other settings", 120, 130);
    drawButton(10, ERASE_Y, 220, BUTTON_H, "Erase and restart", COLOR_DANGER);
    drawButton(10, BUTTON_Y, 220, BUTTON_H, "Cancel", COLOR_TILE);
}
