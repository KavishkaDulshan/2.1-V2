#ifndef SETTINGS_UI_H
#define SETTINGS_UI_H

#include "RobotControl.h"
#include "TouchPage.h"

enum MenuLevel {
    LEVEL_GRID = 0,
    LEVEL_SOUND,
    LEVEL_DISPLAY,
    LEVEL_STATUS_BAR,
    LEVEL_TIMER,
    LEVEL_ALARM,
    LEVEL_SYSTEM,
    LEVEL_RESTART,
    LEVEL_RESET
};

// Settings that need a keyboard have their own page, opened by the main loop
enum class SettingsLink { NONE, WIFI, WEATHER, AI_KEY };

// The robot's menu
class SettingsUI : public TouchPage {
public:
    SettingsLink takeLink();

private:
    // A scrolling number wheel
    struct Drum {
        int minValue = 0;
        int maxValue = 0;
        float scrollY = 0;
        float velocity = 0;

        void set(int lowest, int highest, int value);
        int value() const;
        void drag(int16_t dy);
        bool settle(); // One step of coasting to a stop on a number. False = already at rest
    };

    MenuLevel _menu = LEVEL_GRID;
    unsigned long _menuOpenedMs = 0;
    bool _isDoubleTap = false; // This touch still belongs to the tap that opened the menu
    SettingsLink _link = SettingsLink::NONE;

    Drum _drums[2];        // Timer: minutes. Alarm: hour and minute
    int _activeDrum = -1;  // Being dragged, -1 = none
    int _timerMinutes = 25; // Last chosen length
    AlarmRepeat _repeat = AlarmRepeat::ONCE; // Chosen, but not saved until "Set"

    int _volume = 0;
    bool _isSliding = false; // The volume slider is being dragged
    bool _hasApiKey = false;
    String _shownState;      // What the page showed about the robot when it was last drawn

    void onOpen() override;
    void onUpdate() override;
    void onPress(int16_t x, int16_t y) override;
    void onDrag(int16_t dy) override;
    void onRelease() override;
    void onTap(int16_t x, int16_t y) override;
    void onSwipeRight() override;
    void onBack() override;
    void onDraw() override;

    void openMenu(MenuLevel menu);
    int drumCount() const;
    int drumCenter() const;
    String robotState() const;
    void slideVolume();

    void handleGridTap(int16_t x, int16_t y);
    void handleDisplayTap(int16_t x, int16_t y);
    void handleStatusBarTap(int16_t y);
    void handleTimerTap(int16_t y);
    void handleAlarmTap(int16_t x, int16_t y);
    void handleSystemTap(int16_t y);
    void handleQuestionTap(int16_t y);

    void drawGrid();
    void drawSoundMenu();
    void drawDisplayMenu();
    void drawStatusBarMenu();
    void drawTimerMenu();
    void drawAlarmMenu();
    void drawSystemMenu();
    void drawQuestion(const String& title, const String& question, const String& detail1, const String& detail2, const String& answer);
    void drawTile(int index, const String& label, const String& state, uint16_t stateColor);
    void drawToggle(int row, const String& label, bool state);
    void drawDrum(const Drum& drum, int cx, int w, const String& unit);
};

#endif // SETTINGS_UI_H
