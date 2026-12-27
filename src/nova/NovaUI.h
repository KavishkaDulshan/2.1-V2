#ifndef NOVA_UI_H
#define NOVA_UI_H

#include "Views.h"

class Behaviour;

// What the person has opened. HOME is the face, or the clock if that was chosen
enum class Page : uint8_t { HOME, PANEL, CHAT, WEATHER, TIMER, ALARM };

// A settings page that loop() should open
enum class PageRequest : uint8_t { NONE, SETTINGS, WIFI };

// What the robot is doing, from loop()
struct NovaState {
    bool isTouched = false;       // The screen
    int x = 0, y = 0;
    bool isChatting = false, isListening = false;
    float voiceLevel = 0;         // 0 to 1, while it listens
    float spokenPart = 1;         // Of the answer
    bool isRinging = false;
    const char* ringText = nullptr; // nullptr = the alarm
    bool isClockHome = false;
    bool needsWifi = false;       // Nobody has set it up yet
};

// Everything on the display in the New theme, except for the settings pages. A chat and the ringing cover the page that
// the person has opened, which comes back afterwards. Only loop() may use it
class NovaUI {
public:
    Stage stage;

    NovaUI();
    void init(lgfx::LGFX_Device* display, Behaviour* behaviour);
    void show(bool isTouched);            // Something else was on the display. isTouched: this touch still belongs to it
    void update(const NovaState& state);  // In every loop

    void open(Page page) { _page = page; }
    void back();
    void requestSettings() { _request = PageRequest::SETTINGS; }
    void requestWifi() { _request = PageRequest::WIFI; }
    PageRequest takeRequest();

    const NovaState& state() const { return _state; }
    Behaviour& behaviour() { return *_behaviour; }
    int pokedEye() const { return _view == &_face ? _face.pokedEye() : 0; }
    bool isSnoozeButton(int y) const { return _ring.isSnoozeButton(y); }
    ExpressionId calmLook() const;        // Of a robot that has nothing else to show

private:
    Behaviour* _behaviour = nullptr;
    NovaState _state;

    FaceView _face;
    ChatView _chat;
    PanelView _panel;
    ClockView _clock;
    WeatherView _weather;
    TimerView _timer;
    AlarmView _alarm;
    RingView _ring;
    View* _view = nullptr;

    Page _page = Page::HOME;
    bool _isChatShown = false, _wasChatting = false;
    unsigned long _chatEndMs = 0;
    PageRequest _request = PageRequest::NONE;
    unsigned long _lastPictureMs = 0;

    bool _isTouching = false, _isTouchIgnored = false, _isTouchTaken = false;
    unsigned long _lastTouchMs = 0, _lastUseMs = 0;
    int _firstX = 0, _firstY = 0, _lastX = 0, _lastY = 0;

    View* currentView();
    bool isHome() const { return _view == &_face || _view == &_clock; }
    void trackChat();
    void trackTouch();
    void trackTimeout();
    void endTouch();
    void tap(int x, int y);
};

#endif // NOVA_UI_H