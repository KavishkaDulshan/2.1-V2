#ifndef NOVA_SETTINGS_VIEWS_H
#define NOVA_SETTINGS_VIEWS_H

#include "../TouchPage.h"
#include "Views.h"

// The settings of the New theme: a page with the five groups, a page for each group, and what these open

// Rows to tap, one below the other. A high row has room for a second line
class RowsView : public View {
public:
    using View::View;
    bool hasHeader() const override { return true; }
    void onOpen() override;
    void onUpdate(float seconds) override;
    void onTap(int x, int y) override;
    Box buttonAt(int x, int y) const override;

protected:
    enum class Kind { LINK, CHOICE, SWITCH };
    struct Row {
        const char* title;
        String value;
        uint32_t color;       // Of the value
        Kind kind;
        bool isOn;            // For a SWITCH
        Icon icon;            // BACK = none

        Row(const char* title, const String& value = "", uint32_t color = Color::DIM, Icon icon = Icon::BACK)
            : title(title), value(value), color(color), kind(Kind::LINK), isOn(false), icon(icon) {}
        static Row choice(const char* title, const String& value);
        static Row toggle(const char* title, const String& value, bool isOn);
        bool operator==(const Row& other) const { return value == other.value && color == other.color && isOn == other.isOn; }
    };

    virtual int rowCount() const = 0;
    virtual Box rowBox(int index) const = 0;
    virtual Row row(int index) const = 0;
    virtual void choose(int index) = 0;
    void drawRows(Painter& paint) const;

private:
    std::vector<Row> _shown;
    unsigned long _lastReadMs = 0;

    int rowAt(int y) const; // -1 = none
    void readRows();
};

// Colours side by side
class Swatches {
public:
    Swatches(int y, int count) : _y(y), _count(count) {}
    Box box() const { return Box(0, _y - 26, 240, _y + 42); } // With the line above it
    int at(int x, int y) const;                               // -1 = none
    void draw(Painter& paint, const String& title, int chosen, uint32_t (*color)(int index)) const;

private:
    int _y, _count;
};

class SettingsView : public RowsView {
public:
    using RowsView::RowsView;
    EyePlace eyePlace() const override { return {200, 27, 0.24f}; }
    void draw(Painter& paint) override;

protected:
    int rowCount() const override { return 5; }
    Box rowBox(int index) const override { return Box::sized(6, 54 + index * 53, 228, 48); }
    Row row(int index) const override;
    void choose(int index) override;
};

class ConnectionView : public RowsView {
public:
    using RowsView::RowsView;
    EyePlace eyePlace() const override { return {120, 252, 0.74f}; }
    void onOpen() override;
    void draw(Painter& paint) override;

protected:
    int rowCount() const override { return 2; }
    Box rowBox(int index) const override { return Box::sized(6, 54 + index * 68, 228, 62); }
    Row row(int index) const override;
    void choose(int index) override;

private:
    bool _hasApiKey = false;
};

class LookView : public RowsView { // Of the face
public:
    using RowsView::RowsView;
    EyePlace eyePlace() const override { return {120, 92, 0.62f}; }
    void onTap(int x, int y) override;
    void draw(Painter& paint) override;

protected:
    int rowCount() const override { return 2; }
    Box rowBox(int index) const override { return Box::sized(6, 214 + index * 52, 228, 47); }
    Row row(int index) const override;
    void choose(int index) override;

private:
    Swatches _swatches{161, EYE_PALETTE_COUNT};
};

class SoundView : public RowsView {
public:
    using RowsView::RowsView;
    EyePlace eyePlace() const override { return {200, 27, 0.24f}; }
    void onOpen() override;
    bool onPress(int x, int y) override;
    void onDrag(int x, int y) override;
    void onRelease() override { _volume.release(); }
    void draw(Painter& paint) override;

protected:
    int rowCount() const override { return 3; }
    Box rowBox(int index) const override { return Box::sized(6, 118 + index * 65, 228, 60); }
    Row row(int index) const override;
    void choose(int index) override;

private:
    VolumeBar _volume{Box(6, 54, 234, 113)};
};

class TimeView : public RowsView { // Clock and weather
public:
    using RowsView::RowsView;
    EyePlace eyePlace() const override { return {200, 27, 0.24f}; }
    void onTap(int x, int y) override;
    void draw(Painter& paint) override;

protected:
    int rowCount() const override { return 4; }
    Box rowBox(int index) const override { return Box::sized(6, index == 0 ? 54 : 122 + index * 49, 228, 44); }
    Row row(int index) const override;
    void choose(int index) override;

private:
    Swatches _swatches{124, CLOCK_COLOR_COUNT};
};

class SystemView : public RowsView {
public:
    using RowsView::RowsView;
    EyePlace eyePlace() const override { return {120, 262, 0.7f}; }
    void draw(Painter& paint) override;

protected:
    int rowCount() const override { return 3; }
    Box rowBox(int index) const override { return Box::sized(6, 54 + index * 53, 228, 48); } // Clear of the answers in QuestionView
    Row row(int index) const override;
    void choose(int index) override;
};

// Asks before a restart or before everything is erased
class QuestionView : public View {
public:
    QuestionView(NovaUI& ui, bool erases) : View(ui), _erases(erases) {}
    EyePlace eyePlace() const override { return {120, 96, 0.62f}; }
    bool hasHeader() const override { return true; }
    ExpressionId look() const override { return _erases ? ExpressionId::SAD : ExpressionId::CURIOUS; }
    void onOpen() override { _openedMs = millis(); }
    void onTap(int x, int y) override;
    Box buttonAt(int x, int y) const override;
    void draw(Painter& paint) override;

private:
    bool _erases;
    unsigned long _openedMs = 0;
};

// The two times between which quiet mode is on
class NightView : public WheelsView {
public:
    using WheelsView::WheelsView;
    EyePlace eyePlace() const override { return {200, 27, 0.24f}; }
    void onOpen() override;
    void onTap(int x, int y) override;
    Box buttonAt(int x, int y) const override;
    void draw(Painter& paint) override;

private:
    bool _isOn = false;
};

// One of the setup pages that both themes share. It draws itself, and gets the robot's eyes
class SetupView : public View {
public:
    using View::View;
    void setPage(TouchPage* page) { _page = page; }
    TouchPage* page() const { return _page; }
    EyePlace eyePlace() const override;
    ExpressionId look() const override;
    void draw(Painter& paint) override;

private:
    TouchPage* _page = nullptr;
};

const PageStyle& novaPageStyle(); // For the setup pages, in the colour of the eyes

#endif // NOVA_SETTINGS_VIEWS_H
