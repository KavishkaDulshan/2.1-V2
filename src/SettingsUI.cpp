#include "SettingsUI.h"
#include "RobotEyes.h"
#include <WiFi.h>

extern RobotEyes eyes;
extern String weatherCity;

// Grid: 2 columns of 4 tiles
static const int TILE_Y = 46;
static const int TILE_W = 111;
static const int TILE_H = 64;
static const int TILE_PITCH = 68;

struct ClockColor { uint16_t color; const char* name; };
static const ClockColor CLOCK_COLORS[] = {{0xFFFF, "White"}, {0xFFE0, "Yellow"}, {0xFD20, "Orange"},
                                          {0xF800, "Red"}, {0x07E0, "Green"}, {0x07FF, "Cyan"}};
static const int CLOCK_COLOR_COUNT = 6;
static const int SWATCH_Y = 136;
static const int SWATCH_H = 46;
static const int SWATCH_PITCH = 38;

static const int SLIDER_X = 20;
static const int SLIDER_Y = 82;
static const int SLIDER_W = 200;
static const int SLIDER_H = 48;

static const int DRUM_ITEM_H = 44;
static const int DRUM_REACH = 66; // How far the wheel is visible above and below its center

static const int REPEAT_Y = 212;
static const int CANCEL_TIMER_Y = 200; // Away from Start, so a double tap cannot cancel a new timer
static const int ANSWER_Y = 196;       // Away from the button that asks, so a double tap cannot confirm

static const unsigned long DOUBLE_TAP_MS = 350;

static String twoDigits(int value) {
    return (value < 10 ? "0" : "") + String(value);
}

static String clockTime(int minuteOfDay) {
    return twoDigits(minuteOfDay / 60) + ":" + twoDigits(minuteOfDay % 60);
}

static const char* repeatName(AlarmRepeat repeat) {
    switch (repeat) {
        case AlarmRepeat::DAILY:    return "Every day";
        case AlarmRepeat::WEEKDAYS: return "Weekdays";
        default:                    return "Once";
    }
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

void SettingsUI::onOpen() {
    _hasApiKey = hasApiKey();
    openMenu(LEVEL_GRID);
}

void SettingsUI::openMenu(MenuLevel menu) {
    _menu = menu;
    _menuOpenedMs = millis();
    _activeDrum = -1;
    _isSliding = false;
    _needsRedraw = true;

    if (menu == LEVEL_SOUND) {
        _volume = getVolume();
    } else if (menu == LEVEL_TIMER) {
        _drums[0].set(1, 120, _timerMinutes);
    } else if (menu == LEVEL_ALARM) {
        int alarm = getAlarm();
        if (alarm < 0) alarm = 7 * 60;
        _drums[0].set(0, 23, alarm / 60);
        _drums[1].set(0, 59, alarm % 60);
        _repeat = getAlarmRepeat();
    }
}

void SettingsUI::onBack() {
    switch (_menu) {
        case LEVEL_GRID:       close(); break;
        case LEVEL_STATUS_BAR: openMenu(LEVEL_DISPLAY); break;
        case LEVEL_RESTART:
        case LEVEL_RESET:      openMenu(LEVEL_SYSTEM); break;
        default:               openMenu(LEVEL_GRID); break;
    }
}

void SettingsUI::onSwipeRight() {
    if (_isSliding) _isSliding = false; // That was the volume slider
    else onBack();
}

int SettingsUI::drumCount() const {
    if (_menu == LEVEL_TIMER) return timerMinutesLeft() > 0 ? 0 : 1;
    if (_menu == LEVEL_ALARM) return 2;
    return 0;
}

int SettingsUI::drumCenter() const {
    return _menu == LEVEL_ALARM ? 141 : 155;
}

// Everything on this page that can change without a touch, so onUpdate() knows when to draw again
String SettingsUI::robotState() const {
    switch (_menu) {
        case LEVEL_GRID:  return String(timerMinutesLeft()) + "," + getAlarm() + "," + snoozeMinutesLeft() + "," + (WiFi.status() == WL_CONNECTED);
        case LEVEL_TIMER: return String(timerMinutesLeft());
        case LEVEL_ALARM: return String(getAlarm()) + "," + snoozeMinutesLeft() + "," + isClockSet();
        default:          return "";
    }
}

void SettingsUI::onUpdate() {
    for (int i = 0; i < drumCount(); i++) {
        if (i != _activeDrum && _drums[i].settle()) _needsRedraw = true;
    }
    if (robotState() != _shownState) _needsRedraw = true;
}

// ================= TOUCH =================

void SettingsUI::onPress(int16_t x, int16_t y) {
    _isDoubleTap = millis() - _menuOpenedMs < DOUBLE_TAP_MS;
    _isSliding = (!_isDoubleTap && _menu == LEVEL_SOUND && y >= SLIDER_Y - 10 && y < SLIDER_Y + SLIDER_H + 10);
    if (_isSliding) slideVolume();

    if (abs(y - drumCenter()) > DRUM_REACH || drumCount() == 0) return;
    _activeDrum = (drumCount() == 2 && x >= 120) ? 1 : 0;
    _drums[_activeDrum].velocity = 0;
}

void SettingsUI::onDrag(int16_t dy) {
    if (_isSliding) slideVolume();
    if (_activeDrum == -1) return;
    _drums[_activeDrum].drag(dy);
    if (dy != 0) _needsRedraw = true;
}

void SettingsUI::slideVolume() {
    int volume = constrain(touchX() - SLIDER_X, 0, SLIDER_W) * 100 / SLIDER_W;
    if (volume != _volume) _needsRedraw = true;
    _volume = volume;
}

void SettingsUI::onRelease() {
    _activeDrum = -1; // onUpdate() lets it coast from here
    if (_isSliding && _volume != getVolume()) setVolume(_volume); // Only now, because saving every step would wear out the flash
}

void SettingsUI::onTap(int16_t x, int16_t y) {
    if (_isDoubleTap) return;
    switch (_menu) {
        case LEVEL_GRID:       handleGridTap(x, y); break;
        case LEVEL_SOUND:      if (rowAt(y) == 2) setVibration(!isVibrationOn()); break;
        case LEVEL_DISPLAY:    handleDisplayTap(x, y); break;
        case LEVEL_STATUS_BAR: handleStatusBarTap(y); break;
        case LEVEL_TIMER:      handleTimerTap(y); break;
        case LEVEL_ALARM:      handleAlarmTap(x, y); break;
        case LEVEL_SYSTEM:     handleSystemTap(y); break;
        case LEVEL_RESTART:
        case LEVEL_RESET:      handleQuestionTap(y); break;
    }
    _needsRedraw = true;
}

void SettingsUI::handleGridTap(int16_t x, int16_t y) {
    if (y < TILE_Y) return;
    int tile = (y - TILE_Y) / TILE_PITCH * 2 + (x < 120 ? 0 : 1);
    switch (tile) {
        case 0: openMenu(LEVEL_SOUND); break;
        case 1: openMenu(LEVEL_DISPLAY); break;
        case 2: openMenu(LEVEL_TIMER); break;
        case 3: openMenu(LEVEL_ALARM); break;
        case 4: openLink(PageLink::WEATHER); break;
        case 5: openLink(PageLink::WIFI); break;
        case 6: openLink(PageLink::AI_KEY); break;
        case 7: openMenu(LEVEL_SYSTEM); break;
    }
}

void SettingsUI::handleDisplayTap(int16_t x, int16_t y) {
    if (y >= ROW_Y && y < ROW_Y + ROW_H) {
        setClockMode(x >= 120);
    } else if (y >= SWATCH_Y && y < SWATCH_Y + SWATCH_H && x >= 6) {
        int index = (x - 6) / SWATCH_PITCH;
        if (index < CLOCK_COLOR_COUNT) setClockColor(CLOCK_COLORS[index].color);
    } else if (rowAt(y) == 3) {
        if (getTheme() == Theme::CLASSIC) openMenu(LEVEL_STATUS_BAR);
        else setLiveliness((Liveliness)(((int)getLiveliness() + 1) % 3));
    } else if (y >= BUTTON_Y) {
        setTheme(getTheme() == Theme::CLASSIC ? Theme::NEW : Theme::CLASSIC);
    }
}

void SettingsUI::handleStatusBarTap(int16_t y) {
    bool enabled = eyes.enableStatusBar, wifi = eyes.sbShowWifi, time = eyes.sbShowTime;
    int row = rowAt(y);
    if (row == 0) enabled = !enabled;
    else if (enabled && row == 1) wifi = !wifi;
    else if (enabled && row == 2) time = !time;
    else return;
    setStatusBar(enabled, wifi, time);
}

void SettingsUI::handleTimerTap(int16_t y) {
    if (timerMinutesLeft() > 0) {
        if (y >= CANCEL_TIMER_Y && y < CANCEL_TIMER_Y + BUTTON_H) stopTimer();
    } else if (y >= BUTTON_Y) {
        _timerMinutes = _drums[0].value();
        startTimer(_timerMinutes);
    }
}

void SettingsUI::handleAlarmTap(int16_t x, int16_t y) {
    if (y >= BUTTON_Y) {
        if (x >= 120) setAlarm(_drums[0].value() * 60 + _drums[1].value(), _repeat);
        else if (snoozeMinutesLeft() > 0) stopSnooze();
        else setAlarm(-1, _repeat);
    } else if (y >= REPEAT_Y) {
        _repeat = _repeat == AlarmRepeat::ONCE ? AlarmRepeat::DAILY
                : _repeat == AlarmRepeat::DAILY ? AlarmRepeat::WEEKDAYS : AlarmRepeat::ONCE;
    }
}

void SettingsUI::handleSystemTap(int16_t y) {
    switch (rowAt(y)) {
        case 0: openLink(PageLink::WELCOME); break;
        case 1: openMenu(LEVEL_RESTART); break;
        case 2: openMenu(LEVEL_RESET); break;
    }
}

void SettingsUI::handleQuestionTap(int16_t y) {
    if (y >= BUTTON_Y) {
        openMenu(LEVEL_SYSTEM);
    } else if (y >= ANSWER_Y && y < ANSWER_Y + BUTTON_H) {
        if (_menu == LEVEL_RESET) factoryReset();
        else restartRobot();
    }
}

// ================= DRAWING =================

void SettingsUI::onDraw() {
    _shownState = robotState();
    switch (_menu) {
        case LEVEL_GRID:       drawGrid(); break;
        case LEVEL_SOUND:      drawSoundMenu(); break;
        case LEVEL_DISPLAY:    drawDisplayMenu(); break;
        case LEVEL_STATUS_BAR: drawStatusBarMenu(); break;
        case LEVEL_TIMER:      drawTimerMenu(); break;
        case LEVEL_ALARM:      drawAlarmMenu(); break;
        case LEVEL_SYSTEM:     drawSystemMenu(); break;
        case LEVEL_RESTART:    drawQuestion("Restart", "Restart the robot?", "Your settings", "are kept.", "Restart"); break;
        case LEVEL_RESET:      drawQuestion("Erase all", "Erase everything?", "Wi-Fi, AI key, city", "and all other settings", "Erase and restart"); break;
    }
}

void SettingsUI::drawTile(int index, const String& label, const String& state, uint16_t stateColor) {
    int x = index % 2 == 0 ? 6 : 123;
    int y = TILE_Y + index / 2 * TILE_PITCH;
    _sprite->fillRoundRect(x, y, TILE_W, TILE_H, 8, COLOR_TILE);
    drawText(label, x + TILE_W / 2, y + 21, FONT_BOLD, COLOR_TEXT);
    _sprite->setFont(FONT_TEXT);
    drawText(fitText(state, TILE_W - 8), x + TILE_W / 2, y + 45, FONT_TEXT, stateColor);
}

void SettingsUI::drawGrid() {
    int timer = timerMinutesLeft(), snooze = snoozeMinutesLeft(), alarm = getAlarm();
    bool isOnline = WiFi.status() == WL_CONNECTED;
    int comma = weatherCity.indexOf(',');

    drawHeader("Menu");
    drawTile(0, "Sound", getVolume() > 0 ? String(getVolume()) + "%" : String("Off"), COLOR_DIM);
    drawTile(1, "Display", eyes.baseEmotion == CLOCK_MODE ? "Clock" : "Eyes", COLOR_DIM);
    drawTile(2, "Timer", timer > 0 ? String(timer) + " min left" : String("Off"), timer > 0 ? COLOR_ON : COLOR_DIM);
    drawTile(3, "Alarm", snooze > 0 ? "Snooze " + String(snooze) : alarm >= 0 ? clockTime(alarm) : String("Off"),
             snooze > 0 || alarm >= 0 ? COLOR_ON : COLOR_DIM);
    drawTile(4, "Weather", comma > 0 ? weatherCity.substring(0, comma) : weatherCity, COLOR_DIM);
    drawTile(5, "Wi-Fi", isOnline ? "Connected" : "Offline", isOnline ? COLOR_ON : COLOR_WARN);
    drawTile(6, "AI key", _hasApiKey ? "Saved" : "Missing", _hasApiKey ? COLOR_ON : COLOR_WARN);
    drawTile(7, "System", "Guide, reset", COLOR_DIM);
}

void SettingsUI::drawToggle(int row, const String& label, bool state) {
    int midY = ROW_Y + row * ROW_PITCH + ROW_H / 2;
    drawRow(row, label, 120, COLOR_TILE);
    drawText(state ? "On" : "Off", 172, midY, FONT_TEXT, state ? COLOR_ON : COLOR_DIM, middle_right);
    _sprite->fillRoundRect(180, midY - 12, 44, 24, 12, state ? COLOR_ACCENT : COLOR_OFF);
    _sprite->fillCircle(state ? 212 : 192, midY, 9, COLOR_TEXT);
}

void SettingsUI::drawSoundMenu() {
    drawHeader("Sound");
    drawText(_volume > 0 ? "Volume " + String(_volume) + "%" : String("Volume off"), 120, 63, FONT_BOLD, COLOR_TEXT);

    _sprite->fillRoundRect(SLIDER_X, SLIDER_Y, SLIDER_W, SLIDER_H, 12, COLOR_TILE);
    _sprite->setClipRect(SLIDER_X, SLIDER_Y, SLIDER_W * _volume / 100, SLIDER_H);
    _sprite->fillRoundRect(SLIDER_X, SLIDER_Y, SLIDER_W, SLIDER_H, 12, COLOR_ACCENT);
    _sprite->clearClipRect();

    drawToggle(2, "Vibration", isVibrationOn());
    if (_volume == 0) drawText("The alarm makes no sound.", 120, 222, FONT_TEXT, COLOR_WARN);
}

void SettingsUI::drawDisplayMenu() {
    bool isClock = (eyes.baseEmotion == CLOCK_MODE);
    drawHeader("Display");
    drawButton(6, ROW_Y, TILE_W, ROW_H, "Eyes", isClock ? COLOR_TILE : COLOR_ACCENT);
    drawButton(123, ROW_Y, TILE_W, ROW_H, "Clock", isClock ? COLOR_ACCENT : COLOR_TILE);

    String name = "";
    for (int i = 0; i < CLOCK_COLOR_COUNT; i++) {
        int x = 6 + i * SWATCH_PITCH;
        _sprite->fillRoundRect(x + 4, SWATCH_Y + 4, 30, SWATCH_H - 8, 5, CLOCK_COLORS[i].color);
        if (eyes.clockColor != CLOCK_COLORS[i].color) continue;
        name = CLOCK_COLORS[i].name;
        _sprite->drawRoundRect(x, SWATCH_Y, 38, SWATCH_H, 8, COLOR_TEXT);
        _sprite->drawRoundRect(x + 1, SWATCH_Y + 1, 36, SWATCH_H - 2, 7, COLOR_TEXT);
    }
    drawText("Clock colour: " + name, 120, 119, FONT_TEXT, COLOR_TEXT);

    if (getTheme() == Theme::CLASSIC) {
        drawRow(3, "Status bar", 180, COLOR_TILE);
        drawText(">", 218, ROW_Y + 3 * ROW_PITCH + ROW_H / 2, FONT_BOLD, COLOR_DIM);
    } else { // It has no status bar
        static const char* const NAMES[] = {"Calm", "Normal", "Playful"};
        drawRow(3, String("Liveliness: ") + NAMES[(int)getLiveliness()], 210, COLOR_TILE);
    }
    drawButton(6, BUTTON_Y, 228, BUTTON_H, getTheme() == Theme::CLASSIC ? "Theme: Classic" : "Theme: New", COLOR_TILE);
}

void SettingsUI::drawStatusBarMenu() {
    drawHeader("Status bar");
    drawToggle(0, "Show bar", eyes.enableStatusBar);
    if (eyes.enableStatusBar) {
        drawToggle(1, "Wi-Fi", eyes.sbShowWifi);
        drawToggle(2, "Time", eyes.sbShowTime);
    }
}

void SettingsUI::drawDrum(const Drum& drum, int cx, int w, const String& unit) {
    int center = drumCenter();
    _sprite->fillRoundRect(cx - w / 2, center - DRUM_ITEM_H / 2, w, DRUM_ITEM_H, 8, COLOR_ACCENT);
    _sprite->setClipRect(cx - w / 2, center - DRUM_REACH, w, 2 * DRUM_REACH);

    for (int value = drum.minValue; value <= drum.maxValue; value++) {
        float y = center + (value - drum.minValue) * DRUM_ITEM_H - drum.scrollY;
        float distance = fabsf(y - center);
        if (distance > DRUM_REACH + DRUM_ITEM_H / 2) continue;

        bool isChosen = distance < DRUM_ITEM_H / 2;
        String label = unit.length() == 0 ? twoDigits(value) : String(value) + (isChosen ? unit : String());
        drawText(label, cx, (int)y, isChosen ? &fonts::FreeSansBold18pt7b : FONT_TITLE, isChosen ? COLOR_TEXT : COLOR_DIM);
    }
    _sprite->clearClipRect();
}

void SettingsUI::drawTimerMenu() {
    drawHeader("Timer");
    int left = timerMinutesLeft();
    if (left > 0) {
        drawText(String(left) + " min", 120, 110, &fonts::FreeSansBold24pt7b, COLOR_TEXT);
        drawText("left", 120, 150, FONT_TEXT, COLOR_DIM);
        drawButton(6, CANCEL_TIMER_Y, 228, BUTTON_H, "Cancel timer", COLOR_TILE);
    } else {
        drawDrum(_drums[0], 120, 160, " min");
        drawButton(6, BUTTON_Y, 228, BUTTON_H, "Start", COLOR_ACCENT);
    }
}

void SettingsUI::drawAlarmMenu() {
    drawHeader("Alarm");

    int alarm = getAlarm(), snooze = snoozeMinutesLeft();
    if (!isClockSet()) {
        drawText("Needs Wi-Fi to know the time", 120, 58, FONT_TEXT, COLOR_WARN);
    } else if (snooze > 0) {
        drawText("Rings again in " + String(snooze) + " min", 120, 58, FONT_TEXT, COLOR_ON);
    } else if (alarm < 0) {
        drawText("The alarm is off", 120, 58, FONT_TEXT, COLOR_DIM);
    } else {
        String repeat = repeatName(getAlarmRepeat());
        repeat.toLowerCase();
        drawText("Rings at " + clockTime(alarm) + ", " + repeat, 120, 58, FONT_TEXT, COLOR_ON);
    }

    drawDrum(_drums[0], 65, 90, "");
    drawDrum(_drums[1], 175, 90, "");
    drawText(":", 120, drumCenter() - 2, &fonts::FreeSansBold18pt7b, COLOR_TEXT);

    drawButton(6, REPEAT_Y, 228, 46, String("Repeat: ") + repeatName(_repeat), COLOR_TILE);
    drawButton(6, BUTTON_Y, TILE_W, BUTTON_H, snooze > 0 ? "End snooze" : "Turn off", COLOR_TILE);
    drawButton(123, BUTTON_Y, TILE_W, BUTTON_H, "Set", COLOR_ACCENT);
}

void SettingsUI::drawSystemMenu() {
    drawHeader("System");
    drawRow(0, "Welcome guide", 200, COLOR_TILE);
    drawRow(1, "Restart", 200, COLOR_TILE);
    drawRow(2, "Erase all settings", 200, COLOR_TILE);
}

void SettingsUI::drawQuestion(const String& title, const String& question, const String& detail1, const String& detail2, const String& answer) {
    drawHeader(title);
    drawText(question, 120, 90, FONT_BOLD, COLOR_TEXT);
    drawText(detail1, 120, 124, FONT_TEXT, COLOR_DIM);
    drawText(detail2, 120, 146, FONT_TEXT, COLOR_DIM);
    drawButton(6, ANSWER_Y, 228, BUTTON_H, answer, COLOR_DANGER);
    drawButton(6, BUTTON_Y, 228, BUTTON_H, "Cancel", COLOR_TILE);
}
