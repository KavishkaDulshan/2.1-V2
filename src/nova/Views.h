#ifndef NOVA_VIEWS_H
#define NOVA_VIEWS_H

#include <vector>
#include "../ChatUI.h"       // ChatMessage
#include "../RobotControl.h"
#include "Controls.h"
#include "Expressions.h"
#include "Stage.h"

// The screens of the New theme. NovaUI decides which one is shown, and turns touches into the calls below.
// A view looks at the robot before every picture (onUpdate), and has the parts drawn again that have changed

class NovaUI;

class View : public Screen {
public:
    explicit View(NovaUI& ui);

    virtual void onOpen() {}
    virtual void onUpdate(float seconds) {}
    virtual bool onPress(int x, int y) { return false; } // True = the view needs the whole touch: no tap and no swipe
    virtual void onDrag(int x, int y) {}                 // For every reading until the finger lets go
    virtual void onRelease() {}
    virtual void onTap(int x, int y) {}
    virtual Box buttonAt(int x, int y) const { return Box(); } // Is lit while it is pressed
    virtual bool hasHeader() const { return false; }           // A tap on its arrow goes back
    virtual ExpressionId look() const { return ExpressionId::CALM; } // Of a robot that has nothing else to show

    void press(int x, int y);
    void release();

protected:
    enum { CORNER = 14 };

    NovaUI& _ui;
    Stage& _stage;

    void redraw(const Box& box) { _stage.redraw(box); }
    uint32_t buttonColor(const Box& button, uint32_t color = Color::CARD) const; // Also while it is pressed
    void drawButton(Painter& paint, const Box& button, const String& label, uint32_t textColor, uint32_t color = Color::CARD) const;
    void drawHeader(Painter& paint, const String& title, int maxWidth = 170) const;

private:
    Box _pressed;
};

String clockText(int minuteOfDay, bool hasSuffix = true); // "19:05", or "7:05 PM"

// Two wheels side by side, for a time or for two of them
class WheelsView : public View {
public:
    using View::View;
    bool hasHeader() const override { return true; }
    void onOpen() override { _turning = nullptr; }
    void onUpdate(float seconds) override;
    bool onPress(int x, int y) override;
    void onDrag(int x, int y) override;
    void onRelease() override;

protected:
    Wheel _left, _right;

    bool tapWheel(int x, int y); // False = the tap was somewhere else

private:
    Wheel* _turning = nullptr;
    int _lastY = 0;
};

class FaceView : public View {
public:
    using View::View;
    EyePlace eyePlace() const override { return {120, 150, 1}; }
    void onOpen() override;
    void onUpdate(float seconds) override;
    bool onPress(int x, int y) override;
    void onDrag(int x, int y) override;
    void onRelease() override;
    void onTap(int x, int y) override;
    void draw(Painter& paint) override;

    int pokedEye() const { return _pokedEye; } // -1 = left, 1 = right, 0 = none

private:
    bool _isEye = false, _isStroke = false; // What this touch can still be
    int _lastX = 0, _lastY = 0, _strokeLength = 0;
    int _pokedEye = 0;
    String _shown;

    static String time(); // Empty = not on the face
    String info() const;
};

class ChatView : public View {
public:
    using View::View;
    EyePlace eyePlace() const override;
    void onOpen() override;
    void onUpdate(float seconds) override;
    bool onPress(int x, int y) override;
    void onDrag(int x, int y) override;
    void onRelease() override { _scroll.isHeld = false; }
    void draw(Painter& paint) override;

    bool hasNews() const { return _hasNews; }  // Something to read has arrived since the chat began
    unsigned long readingMs() const;           // How long the answer should stay

private:
    enum class Part { LISTENING, THINKING, TEXT };
    struct Line { uint8_t message; uint16_t start, length; int y; }; // y: its middle, from the start of the conversation

    Part _part = Part::TEXT;
    bool _wasChatting = false, _hasNews = false;
    bool _wasUnderstood = false;               // The question of this chat is among the messages
    std::vector<ChatMessage> _messages;
    std::vector<Line> _lines;
    int _height = 0, _answerY = 0;             // Of the conversation, and where its last answer begins
    Glide _scroll;
    int _shownScroll = 0;
    bool _isScrolledByHand = false;
    int _lastDragY = 0;
    int _spoken = 0;                           // Letters of the last answer
    unsigned long _lastReadMs = 0;
    float _time = 0, _level = 0;

    void readMessages();
    void wrap(size_t message, int& y);
    void setPart(Part part);
    int spokenLetters() const;
    int firstLineOfLast() const;               // -1 = none
    int lineOfLetter(int letter) const;
    Box lineBox(const Line& line) const;
    int questionIndex() const;
    void drawConversation(Painter& paint);
};

class PanelView : public View {
public:
    using View::View;
    EyePlace eyePlace() const override { return {120, 58, 0.60f}; }
    void onOpen() override;
    void onUpdate(float seconds) override;
    bool onPress(int x, int y) override;
    void onDrag(int x, int y) override;
    void onRelease() override;
    void onTap(int x, int y) override;
    Box buttonAt(int x, int y) const override;
    void draw(Painter& paint) override;

private:
    enum { TIMER, ALARM, CLOCK, CHAT, QUIET, SETTINGS, TILES };
    VolumeBar _volume{Box(6, 130, 234, 178)};
    String _shown[TILES];

    static Box tileBox(int tile);
    static int tileAt(int x, int y); // -1 = none
    static String label(int tile);
    bool isActive(int tile) const;
};

class ClockView : public View {
public:
    using View::View;
    EyePlace eyePlace() const override { return {120, 66, 0.55f}; }
    void onOpen() override;
    void onUpdate(float seconds) override;
    void onTap(int x, int y) override;
    Box buttonAt(int x, int y) const override;
    void draw(Painter& paint) override;

private:
    String _time, _date, _status;
    uint16_t _color = 0;
    bool _isQuiet = false;
    Weather _weather;
    unsigned long _lastReadMs = 0;

    static void read(String& time, String& date);
};

class WeatherView : public View {
public:
    using View::View;
    EyePlace eyePlace() const override { return {176, 100, 0.42f}; }
    void onOpen() override { _weather = getWeather(); }
    void onUpdate(float seconds) override;
    void draw(Painter& paint) override;
    bool hasHeader() const override { return true; }
    ExpressionId look() const override; // How the robot likes this weather

private:
    Weather _weather;
    unsigned long _lastReadMs = 0;
};

class TimerView : public View {
public:
    using View::View;
    bool hasHeader() const override { return true; }
    EyePlace eyePlace() const override;
    void onOpen() override;
    void onUpdate(float seconds) override;
    bool onPress(int x, int y) override;
    void onDrag(int x, int y) override;
    void onRelease() override { _wheel.release(); }
    void onTap(int x, int y) override;
    Box buttonAt(int x, int y) const override;
    void draw(Painter& paint) override;

private:
    Wheel _wheel;
    int _minutes = 5;     // Last chosen
    bool _isTurning = false;
    int _lastY = 0;
    int _seconds = -1;    // Shown, 0 = not running
    float _part = 0;

    static Box chipBox(int chip);
    static Box ringEnd(float part);
};

class AlarmView : public WheelsView { // Hour and minute
public:
    using WheelsView::WheelsView;
    EyePlace eyePlace() const override { return {200, 27, 0.24f}; }
    void onOpen() override;
    void onUpdate(float seconds) override;
    void onTap(int x, int y) override;
    Box buttonAt(int x, int y) const override;
    void draw(Painter& paint) override;

private:
    bool _isAfternoon = false; // Shown beside the wheels in the 12-hour format
    AlarmRepeat _repeat = AlarmRepeat::ONCE;
    bool _isSnoozing = false;

    static Box chipBox(int chip);
};

class RingView : public View {
public:
    using View::View;
    EyePlace eyePlace() const override { return {120, 84, 0.84f}; }
    void onOpen() override;
    void onUpdate(float seconds) override;
    void draw(Painter& paint) override;
    bool isSnoozeButton(int y) const; // Everywhere else stops the ringing

private:
    String _shown;

    String title() const;
};

#endif // NOVA_VIEWS_H