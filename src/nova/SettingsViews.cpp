#include "SettingsViews.h"
#include "../RobotEyes.h"
#include "NovaUI.h"
#include <WiFi.h>

extern RobotEyes eyes; // The clock colour, which only loop() changes
extern String weatherCity;

static const Box ANSWER_BUTTON(6, 212, 234, 258), CANCEL_BUTTON(6, 264, 234, 312);
static const Box LEFT_BUTTON(6, 262, 117, 312), RIGHT_BUTTON(123, 262, 234, 312), WIDE_BUTTON(6, 262, 234, 312);

// ================= ROWS =================

RowsView::Row RowsView::Row::choice(const char* title, const String& value) {
    Row row(title, value, Color::accent);
    row.kind = Kind::CHOICE;
    return row;
}

RowsView::Row RowsView::Row::toggle(const char* title, const String& value, bool isOn) {
    Row row(title, value);
    row.kind = Kind::SWITCH;
    row.isOn = isOn;
    return row;
}

void RowsView::onOpen() {
    _shown.clear();
    for (int i = 0; i < rowCount(); i++) _shown.push_back(row(i));
}

void RowsView::readRows() {
    for (int i = 0; i < (int)_shown.size(); i++) {
        Row now = row(i);
        if (now == _shown[i]) continue;
        _shown[i] = now;
        redraw(rowBox(i));
    }
}

void RowsView::onUpdate(float seconds) {
    if (millis() - _lastReadMs < 250) return;
    _lastReadMs = millis();
    readRows();
}

int RowsView::rowAt(int y) const {
    for (int i = 0; i < rowCount(); i++) {
        Box box = rowBox(i);
        if (y >= box.y0 - 2 && y < box.y1 + 3) return i;
    }
    return -1;
}

Box RowsView::buttonAt(int x, int y) const {
    int index = rowAt(y);
    return index >= 0 ? rowBox(index) : Box();
}

void RowsView::onTap(int x, int y) {
    int index = rowAt(y);
    if (index < 0) return;
    choose(index);
    readRows();
}

static void drawSwitch(Painter& paint, int x, int y, bool isOn) {
    paint.card(Box::sized(x, y - 13, 46, 26), 13, isOn ? Color::accent : Color::HANDLE);
    paint.card(Box::sized(isOn ? x + 23 : x + 3, y - 10, 20, 20), 10, isOn ? Color::INK : Color::TEXT);
}

void RowsView::drawRows(Painter& paint) const {
    for (int i = 0; i < (int)_shown.size(); i++) {
        Box box = rowBox(i);
        if (!paint.sees(box)) continue;
        const Row& row = _shown[i];
        bool isHigh = box.height() >= 56;
        int left = box.x0 + 14, right = box.x1 - 14, y = box.centerY();
        paint.card(box, CORNER, buttonColor(box));
        if (row.icon != Icon::BACK) {
            paint.icon(row.icon, box.x0 + 22, y, Color::accent);
            left = box.x0 + 42;
        }
        if (row.kind == Kind::LINK) {
            paint.icon(Icon::NEXT, box.x1 - 13, y, Color::DIM);
            right = box.x1 - 22;
        } else if (row.kind == Kind::SWITCH) {
            right -= 46;
            drawSwitch(paint, right, y, row.isOn);
            right -= 6;
        }
        paint.text(row.title, left, isHigh ? y - 11 : y, Type::TEXT, Color::TEXT);
        if (row.value.length() == 0) continue;
        if (isHigh) {
            paint.text(Painter::fit(row.value, Type::SMALL, right - left), left, y + 13, Type::SMALL, row.color);
            continue;
        }
        int room = right - left - Painter::width(row.title, Type::TEXT) - 6;
        Type type = Painter::width(row.value, Type::TEXT) <= room ? Type::TEXT : Type::SMALL;
        paint.text(Painter::fit(row.value, type, room), right, y, type, row.color, Align::RIGHT);
    }
}

// ================= SWATCHES =================

int Swatches::at(int x, int y) const {
    if (y < _y - 8 || y >= _y + 48) return -1;
    return constrain((x - 6) * _count / 230, 0, _count - 1);
}

void Swatches::draw(Painter& paint, const String& title, int chosen, uint32_t (*color)(int index)) const {
    paint.text(title, 14, _y - 14, Type::SMALL, Color::DIM);
    int pitch = 230 / _count;
    for (int i = 0; i < _count; i++) {
        int x = 6 + i * pitch;
        if (i == chosen) {
            paint.card(Box::sized(x, _y, pitch - 2, 42), 12, Color::TEXT);
            paint.card(Box::sized(x + 2, _y + 2, pitch - 6, 38), 10, Color::BACKGROUND);
        }
        paint.card(Box::sized(x + 5, _y + 5, pitch - 12, 32), 8, color(i));
    }
}

// ================= THE FIVE GROUPS =================

RowsView::Row SettingsView::row(int index) const {
    bool isOnline = WiFi.status() == WL_CONNECTED;
    switch (index) {
        case 0:  return Row("Connection", isOnline ? "Online" : "Offline", isOnline ? Color::GOOD : Color::WARNING, Icon::WIFI);
        case 1:  return Row("Face", EYE_PALETTES[getViewSettings().eyeColor].name, Color::DIM, Icon::FACE);
        case 2:  return Row("Sound", isQuiet() ? String("Quiet") : getVolume() > 0 ? String(getVolume()) + "%" : String("Off"), Color::DIM, Icon::SOUND);
        case 3:  return Row("Clock, weather", "", Color::DIM, Icon::CLOCK);
        default: return Row("System", "", Color::DIM, Icon::INFO);
    }
}

void SettingsView::choose(int index) {
    static const Page PAGES[] = {Page::CONNECTION, Page::LOOK, Page::SOUND, Page::TIME, Page::SYSTEM};
    _ui.open(PAGES[index]);
}

void SettingsView::draw(Painter& paint) {
    drawHeader(paint, "Settings");
    drawRows(paint);
}

// ================= CONNECTION =================

void ConnectionView::onOpen() {
    _hasApiKey = hasApiKey(); // Reads the flash
    RowsView::onOpen();
}

RowsView::Row ConnectionView::row(int index) const {
    if (index == 1) return Row("AI key", _hasApiKey ? "Saved" : "Missing", _hasApiKey ? Color::GOOD : Color::WARNING, Icon::KEY);
    bool isOnline = WiFi.status() == WL_CONNECTED;
    return Row("Wi-Fi", isOnline ? WiFi.SSID() : String("Not connected"), isOnline ? Color::GOOD : Color::WARNING, Icon::WIFI);
}

void ConnectionView::choose(int index) {
    _ui.openLink(index == 0 ? PageLink::WIFI : PageLink::AI_KEY);
}

void ConnectionView::draw(Painter& paint) {
    drawHeader(paint, "Connection");
    drawRows(paint);
}

// ================= FACE =================

static uint32_t eyeColor(int index) {
    const uint8_t* rgb = EYE_PALETTES[index].awake.outer;
    return (uint32_t)rgb[0] << 16 | rgb[1] << 8 | rgb[2];
}

RowsView::Row LookView::row(int index) const {
    static const char* const NAMES[] = {"Calm", "Normal", "Playful"}; // By Liveliness
    if (index == 0) return Row::choice("Theme", "New");
    return Row::choice("Liveliness", NAMES[(int)getLiveliness()]);
}

void LookView::choose(int index) {
    if (index == 0) setTheme(Theme::CLASSIC); // Its Display page opens then, with the same button
    else setLiveliness((Liveliness)(((int)getLiveliness() + 1) % 3));
}

void LookView::onTap(int x, int y) {
    int color = _swatches.at(x, y);
    if (color < 0) {
        RowsView::onTap(x, y);
        return;
    }
    ViewSettings settings = getViewSettings();
    settings.eyeColor = color;
    setViewSettings(settings); // NovaUI sees it and draws everything again
}

void LookView::draw(Painter& paint) {
    int color = getViewSettings().eyeColor;
    drawHeader(paint, "Face");
    if (paint.sees(_swatches.box())) _swatches.draw(paint, String("Eye colour: ") + EYE_PALETTES[color].name, color, eyeColor);
    drawRows(paint);
}

// ================= SOUND AND TOUCH =================

void SoundView::onOpen() {
    _volume.open();
    RowsView::onOpen();
}

bool SoundView::onPress(int x, int y) {
    bool isVolume = _volume.press(x, y);
    onDrag(x, y);
    return isVolume;
}

void SoundView::onDrag(int x, int y) {
    if (_volume.slide(x)) redraw(_volume.box());
}

RowsView::Row SoundView::row(int index) const {
    if (index == 0) return Row::toggle("Vibration", "Purrs and alarms", isVibrationOn());
    if (index == 1) return Row::toggle("Quiet mode", "Only alarms ring", isQuiet());
    QuietNights nights = getQuietNights();
    return Row("Quiet at night", nights.isOn ? clockText(nights.from) + " - " + clockText(nights.to) : String("Off"));
}

void SoundView::choose(int index) {
    if (index == 0) setVibration(!isVibrationOn());
    else if (index == 1) setQuiet(!isQuiet());
    else _ui.open(Page::NIGHT);
}

void SoundView::draw(Painter& paint) {
    drawHeader(paint, "Sound");
    _volume.draw(paint, CORNER);
    drawRows(paint);
}

// ================= CLOCK AND WEATHER =================

RowsView::Row TimeView::row(int index) const {
    const ViewSettings& settings = getViewSettings();
    switch (index) {
        case 0: {
            int comma = weatherCity.indexOf(','); // "Paris,FR"
            return Row("City", comma > 0 ? weatherCity.substring(0, comma) : weatherCity);
        }
        case 1:  return Row::choice("Hours", settings.is12Hours ? "12, AM/PM" : "24");
        case 2:  return Row::choice("Degrees", settings.isFahrenheit ? "Fahrenheit" : "Celsius");
        default: return Row::toggle("Time on my face", "", settings.hasTimeOnFace);
    }
}

void TimeView::choose(int index) {
    if (index == 0) {
        _ui.openLink(PageLink::WEATHER);
        return;
    }
    ViewSettings settings = getViewSettings();
    if (index == 1) settings.is12Hours = !settings.is12Hours;
    else if (index == 2) settings.isFahrenheit = !settings.isFahrenheit;
    else settings.hasTimeOnFace = !settings.hasTimeOnFace;
    setViewSettings(settings);
}

void TimeView::onTap(int x, int y) {
    int color = _swatches.at(x, y);
    if (color < 0) {
        RowsView::onTap(x, y);
        return;
    }
    setClockColor(CLOCK_COLORS[color].color);
    redraw(_swatches.box());
}

void TimeView::draw(Painter& paint) {
    drawHeader(paint, "Clock");
    if (paint.sees(_swatches.box())) {
        int chosen = 0;
        for (int i = 0; i < CLOCK_COLOR_COUNT; i++) if (CLOCK_COLORS[i].color == eyes.clockColor) chosen = i;
        _swatches.draw(paint, String("Clock colour: ") + CLOCK_COLORS[chosen].name, chosen, [](int i) { return Painter::fromRgb565(CLOCK_COLORS[i].color); });
    }
    drawRows(paint);
}

// ================= SYSTEM =================

RowsView::Row SystemView::row(int index) const {
    static const char* const TITLES[] = {"Welcome guide", "Restart", "Erase all settings"};
    return Row(TITLES[index]);
}

void SystemView::choose(int index) {
    if (index == 0) _ui.openLink(PageLink::WELCOME);
    else _ui.open(index == 1 ? Page::RESTART : Page::ERASE);
}

void SystemView::draw(Painter& paint) {
    drawHeader(paint, "System");
    drawRows(paint);
}

// ================= A QUESTION =================

Box QuestionView::buttonAt(int x, int y) const {
    return y >= CANCEL_BUTTON.y0 - 3 ? CANCEL_BUTTON : y >= ANSWER_BUTTON.y0 - 3 ? ANSWER_BUTTON : Box();
}

void QuestionView::onTap(int x, int y) {
    static const unsigned long DOUBLE_TAP_MS = 400;
    if (y < ANSWER_BUTTON.y0 - 3 || millis() - _openedMs < DOUBLE_TAP_MS) return;
    if (y >= CANCEL_BUTTON.y0 - 3) _ui.back();
    else if (_erases) factoryReset();
    else restartRobot();
}

void QuestionView::draw(Painter& paint) {
    drawHeader(paint, _erases ? "Erase" : "Restart");
    paint.text(_erases ? "Erase everything?" : "Restart me?", 120, 150, Type::TITLE, Color::TEXT, Align::CENTER);
    paint.text(_erases ? "Wi-Fi, AI key, city" : "Your settings", 120, 176, Type::SMALL, Color::DIM, Align::CENTER);
    paint.text(_erases ? "and all other settings" : "are kept.", 120, 196, Type::SMALL, Color::DIM, Align::CENTER);
    drawButton(paint, ANSWER_BUTTON, _erases ? "Erase and restart" : "Restart", _erases ? Color::BAD : Color::TEXT);
    drawButton(paint, CANCEL_BUTTON, "Cancel", Color::INK, Color::accent);
}

// ================= QUIET NIGHTS =================

static const int HALF_HOURS = 48;

static String halfHourLabel(int halfHour) {
    return clockText(halfHour * 30);
}

void NightView::onOpen() {
    WheelsView::onOpen();
    QuietNights nights = getQuietNights();
    _isOn = nights.isOn;
    _left.init(6, 78, 111, halfHourLabel, Type::TITLE);
    _right.init(123, 78, 111, halfHourLabel, Type::TITLE);
    _left.set(0, HALF_HOURS - 1, nights.from / 30, true);
    _right.set(0, HALF_HOURS - 1, nights.to / 30, true);
}

Box NightView::buttonAt(int x, int y) const {
    if (y < WIDE_BUTTON.y0 - 6) return Box();
    return !_isOn ? WIDE_BUTTON : x < 120 ? LEFT_BUTTON : RIGHT_BUTTON;
}

void NightView::onTap(int x, int y) {
    if (y < WIDE_BUTTON.y0 - 6) {
        tapWheel(x, y);
        return;
    }
    setQuietNights({!_isOn || x >= 120, _left.value() * 30, _right.value() * 30});
    _ui.back();
}

void NightView::draw(Painter& paint) {
    drawHeader(paint, "At night");
    paint.text("Quiet from", _left.box().centerX(), 66, Type::SMALL, Color::DIM, Align::CENTER);
    paint.text("until", _right.box().centerX(), 66, Type::SMALL, Color::DIM, Align::CENTER);
    _left.draw(paint);
    _right.draw(paint);
    paint.text("Alarms still ring.", 120, 241, Type::SMALL, Color::DIM, Align::CENTER);
    if (!_isOn) {
        drawButton(paint, WIDE_BUTTON, "Turn on", Color::INK, Color::accent);
        return;
    }
    drawButton(paint, LEFT_BUTTON, "Turn off", Color::BAD);
    drawButton(paint, RIGHT_BUTTON, "Set", Color::INK, Color::accent);
}

// ================= SETUP PAGES =================

EyePlace SetupView::eyePlace() const {
    switch (_page->eyeRoom()) {
        case EyeRoom::MIDDLE: return {120, 122, 0.78f};
        case EyeRoom::BELOW:  return {120, 206, 0.52f};
        default:              return {211, 27, 0.21f};
    }
}

ExpressionId SetupView::look() const {
    switch (_page->mood()) {
        case PageMood::BUSY: return ExpressionId::THINKING;
        case PageMood::GOOD: return ExpressionId::HAPPY;
        case PageMood::BAD:  return ExpressionId::CONFUSED;
        default:             return ExpressionId::CALM;
    }
}

void SetupView::draw(Painter& paint) {
    _page->drawOn(paint.target());
    drawHeader(paint, _page->title(), 122); // The eyes are beside it
}

const PageStyle& novaPageStyle() {
    static PageStyle style;
    auto color = [](uint32_t rgb) { return lgfx::color565(rgb >> 16, rgb >> 8, rgb); };
    auto font = [](Type type) { return PageFont(&typefaces[(int)type].vlw, typefaces[(int)type].capital); };
    style.isSmooth = true;
    style.background = color(Color::BACKGROUND);
    style.tile = color(Color::CARD);
    style.accent = color(Color::accent);
    style.onAccent = color(Color::INK);
    style.chosen = color(Color::accentDark);
    style.text = color(Color::TEXT);
    style.dim = color(Color::DIM);
    style.off = color(Color::HANDLE);
    style.on = color(Color::GOOD);
    style.warning = color(Color::WARNING);
    style.title = font(Type::TITLE);
    style.bold = style.key = font(Type::TEXT);
    style.normal = style.small = font(Type::SMALL);
    style.large = font(Type::LARGE);
    style.corner = 14;
    style.rowY = 54;
    style.noteY = 55;
    style.fieldY = 68;
    style.linePitch = 15;
    style.messageY = 200;
    return style;
}
