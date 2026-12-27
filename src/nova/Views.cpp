#include "Views.h"
#include "../RobotEyes.h"
#include "Behaviour.h"
#include "NovaUI.h"
#include <WiFi.h>
#include <math.h>

extern RobotEyes eyes; // The clock colour, which only loop() changes
extern ChatUI chatUI;  // The messages

static const int HEADER_Y = 27;

// ================= FOR ALL VIEWS =================

View::View(NovaUI& ui) : _ui(ui), _stage(ui.stage) {}

void View::press(int x, int y) {
    _pressed = buttonAt(x, y);
    if (!_pressed.isEmpty()) redraw(_pressed);
}

void View::release() {
    if (_pressed.isEmpty()) return;
    redraw(_pressed);
    _pressed = Box();
}

uint32_t View::buttonColor(const Box& button, uint32_t color) const {
    bool isPressed = !_pressed.isEmpty() && _pressed.x0 == button.x0 && _pressed.y0 == button.y0;
    return isPressed ? Painter::mix(color, 0xFFFFFF, 0.2f) : color;
}

void View::drawButton(Painter& paint, const Box& button, const String& label, uint32_t textColor, uint32_t color) const {
    if (!paint.sees(button)) return;
    paint.card(button, CORNER, buttonColor(button, color));
    Type type = Painter::width(label, Type::TEXT) <= button.width() - 16 ? Type::TEXT : Type::SMALL;
    paint.text(label, button.centerX(), button.centerY(), type, textColor, Align::CENTER);
}

void View::drawHeader(Painter& paint, const String& title, int maxWidth) const {
    paint.card(Box::sized(6, 5, 48, 43), 12, Color::CARD);
    paint.icon(Icon::BACK, 30, HEADER_Y, Color::TEXT);
    Type type = Painter::width(title, Type::TITLE) <= maxWidth ? Type::TITLE : Painter::width(title, Type::TEXT) <= maxWidth ? Type::TEXT : Type::SMALL;
    paint.text(Painter::fit(title, type, maxWidth), 64, HEADER_Y, type, Color::TEXT);
}

// The icons in the upper right corner. There is only what matters now
static const Box STATUS_BOX(80, 0, 240, 34);

static bool hasAlarm() {
    return getAlarm() >= 0 || snoozeMinutesLeft() > 0;
}

static String status() {
    return String(hasAlarm()) + "," + timerMinutesLeft() + "," + (WiFi.status() == WL_CONNECTED);
}

static void drawStatus(Painter& paint) {
    if (!paint.sees(STATUS_BOX)) return;
    int x = 222;
    if (WiFi.status() != WL_CONNECTED) {
        paint.icon(Icon::NO_WIFI, x, 18, Color::WARNING);
        x -= 32;
    }
    if (hasAlarm()) {
        paint.icon(Icon::ALARM, x, 18, Color::DIM);
        x -= 32;
    }
    int timer = timerMinutesLeft();
    if (timer > 0) paint.text(String(timer) + " min", x + 10, 18, Type::SMALL, Color::DIM, Align::RIGHT);
}

static int hourOn12(int hour) {
    return hour % 12 == 0 ? 12 : hour % 12;
}

String clockText(int minuteOfDay, bool hasSuffix) {
    int hour = minuteOfDay / 60, minute = minuteOfDay % 60;
    char text[24];
    if (getViewSettings().is12Hours) snprintf(text, sizeof(text), "%d:%02d%s", hourOn12(hour), minute, !hasSuffix ? "" : hour < 12 ? " AM" : " PM");
    else snprintf(text, sizeof(text), "%02d:%02d", hour, minute);
    return text;
}

static String timeNow(bool hasSuffix) {
    struct tm now;
    return getClockTime(&now) ? clockText(now.tm_hour * 60 + now.tm_min, hasSuffix) : String("--:--");
}

static String timeLeft(int seconds) {
    char text[16];
    snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
    return text;
}

static Icon weatherIcon(const Weather& weather) {
    switch (weather.code / 100) {
        case 2:  return Icon::STORM;
        case 3:
        case 5:  return Icon::RAIN;
        case 6:  return Icon::SNOW;
        default: return weather.code != 800 ? Icon::CLOUD : weather.isNight ? Icon::MOON : Icon::SUN;
    }
}

static String withDegree(float celsius) {
    return String((int)lroundf(getViewSettings().isFahrenheit ? celsius * 1.8f + 32 : celsius)) + "\xC2\xB0";
}

// ================= TWO WHEELS =================

void WheelsView::onUpdate(float seconds) {
    if (_left.update(seconds)) redraw(_left.box());
    if (_right.update(seconds)) redraw(_right.box());
}

bool WheelsView::onPress(int x, int y) {
    _lastY = y;
    _turning = _left.box().contains(x, y) ? &_left : _right.box().contains(x, y) ? &_right : nullptr;
    return false;
}

void WheelsView::onDrag(int x, int y) {
    if (_turning != nullptr) _turning->drag(y - _lastY);
    _lastY = y;
}

void WheelsView::onRelease() {
    _left.release();
    _right.release();
}

bool WheelsView::tapWheel(int x, int y) {
    Wheel* wheel = _left.box().contains(x, y) ? &_left : _right.box().contains(x, y) ? &_right : nullptr;
    if (wheel != nullptr) wheel->tap(y);
    return wheel != nullptr;
}

// ================= FACE =================

static const int BAR_TOUCH_Y = 262; // From here down a tap opens the panel
static const Box FACE_TIME(0, 0, 90, 34), FACE_END(0, 270, 240, 320);

String FaceView::time() {
    return isClockSet() && getViewSettings().hasTimeOnFace ? timeNow(true) : String();
}

String FaceView::info() const {
    return time() + "," + status() + "," + _ui.state().needsWifi;
}

void FaceView::onOpen() {
    _shown = info();
}

void FaceView::onUpdate(float seconds) {
    String now = info();
    if (now == _shown) return;
    _shown = now;
    redraw(FACE_TIME);
    redraw(STATUS_BOX);
    redraw(FACE_END);
}

void FaceView::draw(Painter& paint) {
    paint.text(time(), 12, 18, Type::SMALL, Color::DIM);
    drawStatus(paint);
    if (_ui.state().needsWifi) paint.text("Tap here to set up Wi-Fi", 120, 285, Type::SMALL, Color::WARNING, Align::CENTER);
    paint.card(Box::sized(96, 306, 48, 5), 2, Color::BAR);
}

// By where the touch began, so a stroke across the eyes is no poke, and a swipe from the edge is neither
bool FaceView::onPress(int x, int y) {
    static const int EDGE = 30;
    _isEye = _stage.eyeAt(x, y) != 0;
    _isStroke = y < BAR_TOUCH_Y && x >= EDGE && x <= 240 - EDGE;
    _strokeLength = 0;
    _lastX = x;
    _lastY = y;
    onDrag(x, y);
    return false;
}

void FaceView::onDrag(int x, int y) {
    static const int STROKE_LENGTH = 90;
    if (_isStroke) {
        _strokeLength += abs(x - _lastX) + abs(y - _lastY);
        if (_strokeLength > STROKE_LENGTH / 3) _isEye = false;
        if (_strokeLength > STROKE_LENGTH) {
            _isStroke = false;
            _ui.behaviour().feelStroke();
        }
    }
    _lastX = x;
    _lastY = y;

    int eye = _isEye ? _stage.eyeAt(x, y) : 0;
    if (eye != 0 && eye != _pokedEye) _ui.behaviour().feelPoke(eye);
    _pokedEye = eye;
    _stage.face.setPokedEye(eye);
}

void FaceView::onRelease() {
    _pokedEye = 0;
    _stage.face.setPokedEye(0);
}

void FaceView::onTap(int x, int y) {
    if (y < BAR_TOUCH_Y) return;
    if (_ui.state().needsWifi) _ui.openLink(PageLink::WIFI);
    else _ui.open(Page::PANEL);
}

// ================= CHAT =================

static const int LINE_H = 26, FIRST_LINE = 16, MESSAGE_GAP = 12, TEXT_X = 18, TEXT_W = 204;
static const Box CHAT_CARD(6, 138, 234, 314), CHAT_TEXT(6, 146, 234, 306); // The conversation scrolls inside of the second one
static const Box SOUND_BARS(50, 226, 192, 272), DOTS(88, 232, 156, 258);
static const size_t MOST_MESSAGES = 12;
static const int ALL_LETTERS = 30000;

EyePlace ChatView::eyePlace() const {
    return _part == Part::TEXT ? EyePlace{120, 62, 0.62f} : EyePlace{120, 92, 0.86f};
}

void ChatView::onOpen() {
    _wasChatting = false;
    _hasNews = false;
    _isScrolledByHand = false;
    _part = Part::TEXT;
    _spoken = ALL_LETTERS;
    readMessages();
    _scroll.set(_answerY);
    _shownScroll = _answerY;
}

void ChatView::setPart(Part part) {
    if (part == _part) return;
    _part = part;
    if (part == Part::TEXT) _stage.slideIn();
    redraw(WHOLE_SCREEN);
}

// Breaks at spaces and line breaks, and inside a word only if it is longer than a line
void ChatView::wrap(size_t message, int& y) {
    const String& text = _messages[message].text;
    int length = text.length(), start = 0;
    while (start < length) {
        int fits = start, next = start, used = 0;
        while (next < length) {
            int end = next; // Of the next word
            while (end < length && text[end] != ' ' && text[end] != '\n') end++;
            used += Painter::width(text.substring(next, end), Type::TEXT);
            if (used > TEXT_W) break;
            fits = end;
            if (end == length || text[end] == '\n') break;
            used += Painter::width(" ", Type::TEXT);
            next = end + 1;
        }
        bool isWordCut = fits == start && text[start] != ' ' && text[start] != '\n';
        if (isWordCut) {
            used = 0;
            while (fits < length && (used += Painter::width(text.substring(fits, fits + 1), Type::TEXT)) <= TEXT_W) fits++;
        }
        _lines.push_back({(uint8_t)message, (uint16_t)start, (uint16_t)(fits - start), y});
        y += LINE_H;
        start = isWordCut ? fits : fits + 1;
    }
}

void ChatView::readMessages() {
    std::vector<ChatMessage> messages = chatUI.getMessages();
    if (messages.size() > MOST_MESSAGES) messages.erase(messages.begin(), messages.end() - MOST_MESSAGES);

    size_t same = 0; // The first ones that have not changed
    while (same < messages.size() && same < _messages.size() && messages[same].isUser == _messages[same].isUser
           && messages[same].text == _messages[same].text) same++;
    if (same == messages.size() && same == _messages.size()) return;
    _messages.swap(messages);

    while (!_lines.empty() && _lines.back().message >= same) _lines.pop_back();
    for (size_t i = same; i < _messages.size(); i++) {
        int y = _lines.empty() ? FIRST_LINE : _lines.back().y + LINE_H + MESSAGE_GAP;
        wrap(i, y);
    }
    _height = _lines.empty() ? 0 : _lines.back().y + FIRST_LINE;

    bool isAnswer = !_messages.empty() && !_messages.back().isUser && _messages.back().text.length() > 0;
    _hasNews = _wasChatting && isAnswer;
    int first = firstLineOfLast();
    int answerY = first >= 0 ? _lines[first].y - FIRST_LINE : 0;
    if (answerY != _answerY) {
        _answerY = answerY;
        if (!_isScrolledByHand) _scroll.set(_answerY);
    }
    redraw(WHOLE_SCREEN);
}

int ChatView::firstLineOfLast() const {
    for (size_t i = 0; i < _lines.size(); i++) if (_lines[i].message + 1u == _messages.size()) return i;
    return -1;
}

int ChatView::spokenLetters() const {
    float part = _ui.state().spokenPart;
    if (part >= 1 || _messages.empty()) return ALL_LETTERS;
    const String& text = _messages.back().text;
    int letters = text.length() * part;
    while (letters > 0 && letters < (int)text.length() && text[letters] != ' ') letters++; // Whole words
    return letters;
}

int ChatView::lineOfLetter(int letter) const {
    int found = firstLineOfLast();
    for (int i = found; i >= 0 && i < (int)_lines.size() && _lines[i].start <= letter; i++) found = i;
    return found;
}

Box ChatView::lineBox(const Line& line) const {
    int y = CHAT_TEXT.y0 + line.y - _shownScroll;
    Box box(CHAT_TEXT.x0, y - LINE_H / 2, CHAT_TEXT.x1, y + LINE_H / 2);
    box.clip(CHAT_TEXT);
    return box.isEmpty() ? Box() : box;
}

void ChatView::onUpdate(float seconds) {
    const NovaState& state = _ui.state();
    _time += seconds;
    if (_time > 1000) _time = 0;

    if (state.isChatting && !_wasChatting) { // A new question
        _isScrolledByHand = false;
        _hasNews = false;
        readMessages(); // What was there before
        _wasUnderstood = false;
        _wasChatting = true;
    }
    if (_wasChatting && (millis() - _lastReadMs > 100 || !state.isChatting)) {
        _lastReadMs = millis();
        size_t count = _messages.size();
        String last = count > 0 ? _messages.back().text : String();
        bool wasUser = count > 0 && _messages.back().isUser;
        readMessages();
        // The question comes first, then an empty answer that grows
        if (!_messages.empty() && (_messages.size() != count || _messages.back().isUser != wasUser || _messages.back().text != last)) _wasUnderstood = true;
        if (!_wasUnderstood) _hasNews = false;
    }
    _wasChatting = state.isChatting;

    setPart(state.isListening ? Part::LISTENING : state.isChatting && !_hasNews ? Part::THINKING : Part::TEXT);
    if (_part == Part::LISTENING) {
        _level += (state.voiceLevel - _level) * min(1.0f, seconds * (state.voiceLevel > _level ? 25 : 8));
        redraw(SOUND_BARS);
        return;
    }
    if (_part == Part::THINKING) {
        redraw(DOTS);
        return;
    }

    int spoken = spokenLetters();
    int line = lineOfLetter(spoken);
    if (spoken != _spoken && line >= 0) {
        for (int i = lineOfLetter(min(spoken, _spoken)); i <= lineOfLetter(max(spoken, _spoken)); i++) redraw(lineBox(_lines[i]));
    }
    _spoken = spoken;

    // The line that is being spoken stays in view. By hand the older messages can be reached
    float lowest = max(_answerY, _height - CHAT_TEXT.height());
    if (_isScrolledByHand) {
        _scroll.roll(seconds);
        _scroll.limit(0, lowest);
    } else if (state.spokenPart < 1 && line >= 0) {
        float goal = min(lowest, (float)max(_answerY, _lines[line].y - FIRST_LINE - 4 * LINE_H));
        _scroll.position += (goal - _scroll.position) * min(1.0f, 8 * seconds);
        if (fabsf(goal - _scroll.position) < 1) _scroll.position = goal;
    }
    if ((int)_scroll.position == _shownScroll) return;
    _shownScroll = (int)_scroll.position;
    redraw(Box(0, 108, 240, 320));
}

bool ChatView::onPress(int x, int y) {
    _lastDragY = y;
    return false;
}

void ChatView::onDrag(int x, int y) {
    if (_part != Part::TEXT || _height == 0) return;
    if (y != _lastDragY) _isScrolledByHand = true;
    _scroll.drag(_lastDragY - y);
    _lastDragY = y;
}

unsigned long ChatView::readingMs() const {
    unsigned long letters = _messages.empty() || _messages.back().isUser ? 0 : _messages.back().text.length();
    return max(10000UL, letters * 70);
}

// The one that the last answer belongs to, -1 = none
int ChatView::questionIndex() const {
    int last = (int)_messages.size() - 1;
    if (last >= 0 && _messages[last].isUser) return last;
    return last >= 1 && _messages[last - 1].isUser ? last - 1 : -1;
}

void ChatView::drawConversation(Painter& paint) {
    bool isOlder = _shownScroll < _answerY - LINE_H / 2;
    int question = questionIndex();
    String title = isOlder ? String("Earlier messages") : question >= 0 ? Painter::fit(_messages[question].text, Type::SMALL, 216) : String();
    paint.text(title, 12, 122, Type::SMALL, Color::DIM);

    paint.card(CHAT_CARD, CORNER, Color::CARD);
    paint.clip(CHAT_TEXT);
    if (_lines.empty()) {
        paint.text("Hold the touch sensor", TEXT_X, CHAT_TEXT.y0 + FIRST_LINE, Type::TEXT, Color::DIM);
        paint.text("and ask a question.", TEXT_X, CHAT_TEXT.y0 + FIRST_LINE + LINE_H, Type::TEXT, Color::DIM);
    }
    for (const Line& line : _lines) {
        Box box = lineBox(line);
        if (box.isEmpty() || !paint.sees(box)) continue;
        const ChatMessage& message = _messages[line.message];
        int y = CHAT_TEXT.y0 + line.y - _shownScroll;
        String text = message.text.substring(line.start, line.start + line.length);
        if (message.isUser) {
            paint.text(text, TEXT_X, y, Type::TEXT, Color::accent);
            continue;
        }
        bool isLast = line.message + 1u == _messages.size();
        int spoken = isLast ? constrain(_spoken - line.start, 0, (int)line.length) : line.length;
        String before = text.substring(0, spoken);
        if (spoken > 0) paint.text(before, TEXT_X, y, Type::TEXT, Color::TEXT);
        if (spoken < line.length) paint.text(text.substring(spoken), TEXT_X + Painter::width(before, Type::TEXT), y, Type::TEXT, Color::DIM);
    }
    paint.unclip();
}

void ChatView::draw(Painter& paint) {
    if (_part == Part::TEXT) {
        drawConversation(paint);
        return;
    }
    if (_part == Part::LISTENING) {
        paint.text("Listening", 120, 196, Type::TITLE, Color::TEXT, Align::CENTER);
        for (int i = 0; paint.sees(SOUND_BARS) && i < 17; i++) {
            float wave = fabsf(sinf(_time * 7 + i * 0.8f) * sinf(i * 0.37f + _time * 2.3f));
            int half = 3 + (int)(3 * fabsf(sinf(_time * 2 + i * 0.5f)) + 16 * min(1.0f, _level * 1.3f) * wave);
            paint.card(Box(53 + i * 8, 249 - half, 58 + i * 8, 249 + half), 2, Color::accent);
        }
        return;
    }

    // What the robot has understood, on two lines at most
    int question = _wasUnderstood ? questionIndex() : -1;
    int first = 0, count = 0;
    for (size_t i = 0; i < _lines.size(); i++) {
        if (_lines[i].message != question) continue;
        if (count++ == 0) first = i;
    }
    for (int i = 0; i < min(count, 2); i++) {
        const Line& line = _lines[first + i];
        String text = _messages[question].text.substring(line.start, line.start + line.length);
        if (i == 1 && count > 2) text += "..";
        paint.text(text, 120, (count > 1 ? 180 : 196) + i * LINE_H, Type::TEXT, Color::DIM, Align::CENTER);
    }
    for (int i = 0; paint.sees(DOTS) && i < 3; i++) {
        int y = 248 - (int)(7 * max(0.0f, sinf(_time * 6 - i * 0.7f)));
        paint.card(Box::sized(92 + i * 22, y - 6, 12, 12), 6, Color::accent);
    }
}

// ================= QUICK PANEL =================

static const Box SHEET(0, 112, 240, 340);
static const int TILES_Y = 184, TILE_PITCH_Y = 67;

Box PanelView::tileBox(int tile) {
    return Box::sized(5 + tile % 3 * 78, TILES_Y + tile / 3 * TILE_PITCH_Y, 74, 62);
}

int PanelView::tileAt(int x, int y) {
    if (y < TILES_Y - 3) return -1;
    return min(x / 80, 2) + (y < TILES_Y + TILE_PITCH_Y - 3 ? 0 : 3);
}

Box PanelView::buttonAt(int x, int y) const {
    int tile = tileAt(x, y);
    return tile >= 0 ? tileBox(tile) : Box();
}

String PanelView::label(int tile) {
    switch (tile) {
        case TIMER: return timerSecondsLeft() > 0 ? timeLeft(timerSecondsLeft()) : String("Timer");
        case ALARM:
            if (snoozeMinutesLeft() > 0) return String(snoozeMinutesLeft()) + " min";
            return getAlarm() >= 0 ? clockText(getAlarm()) : String("Alarm");
        case CLOCK: return "Clock";
        case CHAT:  return "Chat";
        case QUIET: return "Quiet";
        default:    return "Settings";
    }
}

bool PanelView::isActive(int tile) const {
    switch (tile) {
        case TIMER: return timerSecondsLeft() > 0;
        case ALARM: return hasAlarm();
        case CLOCK: return _ui.state().isClockHome;
        case QUIET: return isQuiet();
        default:    return false;
    }
}

void PanelView::onOpen() {
    _volume.open();
    for (int i = 0; i < TILES; i++) _shown[i] = label(i) + isActive(i);
}

void PanelView::onUpdate(float seconds) {
    for (int i = 0; i < TILES; i++) {
        String now = label(i) + isActive(i);
        if (now == _shown[i]) continue;
        _shown[i] = now;
        redraw(tileBox(i));
    }
}

bool PanelView::onPress(int x, int y) {
    bool isVolume = _volume.press(x, y);
    onDrag(x, y);
    return isVolume;
}

void PanelView::onDrag(int x, int y) {
    if (_volume.slide(x)) redraw(_volume.box());
}

void PanelView::onRelease() {
    _volume.release();
}

void PanelView::onTap(int x, int y) {
    if (y < _volume.box().y0) {
        _ui.open(Page::HOME);
        return;
    }
    switch (tileAt(x, y)) {
        case TIMER:    _ui.open(Page::TIMER); break;
        case ALARM:    _ui.open(Page::ALARM); break;
        case CLOCK:    setClockMode(!_ui.state().isClockHome); break; // Changes the home screen, which comes then
        case CHAT:     _ui.open(Page::CHAT); break;
        case QUIET:    setQuiet(!isQuiet()); break;
        case SETTINGS: _ui.open(Page::SETTINGS); break;
    }
}

void PanelView::draw(Painter& paint) {
    static const Icon ICONS[TILES] = {Icon::TIMER, Icon::ALARM, Icon::CLOCK, Icon::CHAT, Icon::MOON, Icon::SETTINGS};
    paint.card(SHEET, 18, Color::SHEET);
    paint.card(Box::sized(98, 118, 44, 4), 2, Color::HANDLE);

    _volume.draw(paint, CORNER);
    for (int i = 0; i < TILES; i++) {
        Box box = tileBox(i);
        if (!paint.sees(box)) continue;
        uint32_t color = isActive(i) ? Color::GOOD : Color::TEXT;
        paint.card(box, CORNER, buttonColor(box));
        paint.icon(ICONS[i], box.centerX(), box.y0 + 21, color);
        paint.text(label(i), box.centerX(), box.y0 + 46, Type::SMALL, color, Align::CENTER);
    }
}

// ================= CLOCK =================

static const Box CLOCK_TIME(0, 126, 240, 214), CLOCK_DATE(0, 214, 240, 240), CLOCK_WEATHER(6, 254, 234, 312);

void ClockView::read(String& time, String& date) {
    static const char* const DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char* const MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    struct tm now;
    if (!getClockTime(&now)) {
        time = "--:--";
        date = "Waiting for Wi-Fi";
        return;
    }
    time = clockText(now.tm_hour * 60 + now.tm_min);
    date = String(DAYS[now.tm_wday]) + " " + now.tm_mday + " " + MONTHS[now.tm_mon];
}

void ClockView::onOpen() {
    read(_time, _date);
    _color = eyes.clockColor;
    _isQuiet = isQuiet();
    _weather = getWeather();
    _status = status();
}

void ClockView::onUpdate(float seconds) {
    if (millis() - _lastReadMs < 250) return;
    _lastReadMs = millis();
    String time, date;
    read(time, date);
    bool isShadeNew = isQuiet() != _isQuiet;
    if (time != _time || eyes.clockColor != _color || isShadeNew) redraw(CLOCK_TIME);
    if (date != _date || isShadeNew) redraw(CLOCK_DATE);
    _time = time;
    _date = date;
    _color = eyes.clockColor;
    _isQuiet = isQuiet();

    String newStatus = status();
    if (newStatus != _status) redraw(STATUS_BOX);
    _status = newStatus;

    Weather weather = getWeather();
    bool isWeatherNew = weather.isKnown != _weather.isKnown || weather.description != _weather.description || withDegree(weather.temperature) != withDegree(_weather.temperature);
    if (isWeatherNew || isShadeNew) redraw(CLOCK_WEATHER);
    _weather = weather;
}

Box ClockView::buttonAt(int x, int y) const {
    return y >= CLOCK_WEATHER.y0 - 6 ? CLOCK_WEATHER : Box();
}

void ClockView::onTap(int x, int y) {
    if (y >= CLOCK_WEATHER.y0 - 6) _ui.open(Page::WEATHER);
    else setClockMode(false); // The face is the home screen again
}

// On one line if there is room for it, otherwise smaller and on two
static void drawOnTwoLines(Painter& paint, const String& text, int x, int y, int width, uint32_t color) {
    if (Painter::width(text, Type::TEXT) <= width) {
        paint.text(text, x, y, Type::TEXT, color);
        return;
    }
    int split = 0; // The last space before the end of the first line
    for (int i = 1; i < (int)text.length(); i++) {
        if (text[i] == ' ' && Painter::width(text.substring(0, i), Type::SMALL) <= width) split = i;
    }
    if (split == 0 || Painter::width(text, Type::SMALL) <= width) {
        paint.text(Painter::fit(text, Type::SMALL, width), x, y, Type::SMALL, color);
        return;
    }
    paint.text(text.substring(0, split), x, y - 10, Type::SMALL, color);
    paint.text(Painter::fit(text.substring(split + 1), Type::SMALL, width), x, y + 11, Type::SMALL, color);
}

void ClockView::draw(Painter& paint) {
    auto shade = [&](uint32_t color) { return Painter::mix(color, Color::BACKGROUND, _isQuiet ? 0.55f : 0); };
    uint32_t color = _color == 0xFFFF ? Color::TEXT : Painter::fromRgb565(_color);

    drawStatus(paint);
    int digits = _time.indexOf(' '); // Then comes AM or PM
    if (digits > 0) paint.text(_time.substring(digits + 1), 228, 133, Type::SMALL, shade(Color::DIM), Align::RIGHT);
    paint.text(digits > 0 ? _time.substring(0, digits) : _time, 120, 170, Type::CLOCK, shade(color), Align::CENTER);
    paint.text(_date, 120, 226, Type::SMALL, shade(Color::DIM), Align::CENTER);

    if (!paint.sees(CLOCK_WEATHER)) return;
    int y = CLOCK_WEATHER.centerY();
    paint.card(CLOCK_WEATHER, CORNER, buttonColor(CLOCK_WEATHER));
    if (!_weather.isKnown) {
        paint.text("No weather yet", 120, y, Type::TEXT, shade(Color::DIM), Align::CENTER);
        return;
    }
    Icon icon = weatherIcon(_weather);
    bool isYellow = icon == Icon::SUN || icon == Icon::STORM;
    paint.icon(icon, 30, y, shade(isYellow ? Color::WARNING : Color::TEXT));
    String temperature = withDegree(_weather.temperature);
    paint.text(temperature, 52, y, Type::TEXT, shade(Color::TEXT));
    int x = 58 + Painter::width(temperature, Type::TEXT);
    drawOnTwoLines(paint, _weather.description, x, y, 226 - x, shade(Color::TEXT));
}

// ================= WEATHER =================

void WeatherView::onUpdate(float seconds) {
    if (millis() - _lastReadMs < 1000) return;
    _lastReadMs = millis();
    Weather now = getWeather();
    bool isSame = now.isKnown == _weather.isKnown && now.description == _weather.description && now.city == _weather.city
               && now.temperature == _weather.temperature && now.feelsLike == _weather.feelsLike && now.humidity == _weather.humidity && now.wind == _weather.wind;
    _weather = now;
    if (!isSame) redraw(WHOLE_SCREEN);
}

ExpressionId WeatherView::look() const {
    if (!_weather.isKnown) return ExpressionId::CALM;
    switch (weatherIcon(_weather)) {
        case Icon::STORM: return ExpressionId::SCARED;
        case Icon::SNOW:  return ExpressionId::EXCITED;
        case Icon::RAIN:  return ExpressionId::SAD;
        default: break;
    }
    if (_weather.feelsLike >= 38) return ExpressionId::DROWSY;
    if (_weather.feelsLike <= 2) return ExpressionId::SCARED; // Trembles
    return _weather.code >= 800 && _weather.code <= 802 ? ExpressionId::HAPPY : ExpressionId::CALM;
}

void WeatherView::draw(Painter& paint) {
    int comma = _weather.city.indexOf(','); // "Paris,FR"
    String city = comma > 0 ? _weather.city.substring(0, comma) : _weather.city;
    drawHeader(paint, city.length() > 0 ? Painter::fit(city, Type::TITLE, 168) : String("Weather"));
    if (!_weather.isKnown) {
        paint.text("No weather yet.", 18, 168, Type::TEXT, Color::TEXT);
        paint.text("I need Wi-Fi for that.", 18, 196, Type::TEXT, Color::DIM);
        return;
    }
    paint.text(withDegree(_weather.temperature), 18, 100, Type::BIG, Color::TEXT);
    paint.text(Painter::fit(_weather.description, Type::TEXT, 210), 18, 148, Type::TEXT, Color::DIM);

    const char* const NAMES[] = {"Feels like", "Humidity", "Wind"};
    const String VALUES[] = {withDegree(_weather.feelsLike), String(_weather.humidity) + "%", String((int)lroundf(_weather.wind)) + " km/h"};
    for (int i = 0; i < 3; i++) {
        Box box = Box::sized(6, 172 + i * 49, 228, 44);
        paint.card(box, 12, Color::CARD);
        paint.text(NAMES[i], 20, box.centerY(), Type::TEXT, Color::DIM);
        paint.text(VALUES[i], 220, box.centerY(), Type::TEXT, Color::TEXT, Align::RIGHT);
    }
}

// ================= TIMER =================

static const int RING_X = 120, RING_Y = 150, RING_RADIUS = 86, RING_WIDTH = 12;
static const Box RING_BOX(26, 56, 214, 244), TIMER_DIGITS(46, 166, 194, 206);
static const int CHIPS_Y = 204, BUTTONS_Y = 256; // Where they begin to feel a touch
static const Box LEFT_BUTTON(6, 262, 117, 312), RIGHT_BUTTON(123, 262, 234, 312), WIDE_BUTTON(6, 262, 234, 312);
static const int CHIP_MINUTES[] = {1, 5, 10, 30};

EyePlace TimerView::eyePlace() const {
    return _seconds > 0 ? EyePlace{120, 126, 0.46f} : EyePlace{200, 27, 0.24f};
}

void TimerView::onOpen() {
    _seconds = timerSecondsLeft();
    _part = timerPartLeft();
    _wheel.init(60, 56, 120, [](int minutes) { return String(minutes); });
    _wheel.set(1, 120, _minutes, false);
}

Box TimerView::chipBox(int chip) {
    return Box::sized(6 + chip * 58, 208, 54, 42);
}

Box TimerView::ringEnd(float part) {
    static const int REACH = RING_WIDTH / 2 + 3;
    float angle = part * 2 * (float)PI;
    int x = RING_X + (int)(RING_RADIUS * sinf(angle)), y = RING_Y - (int)(RING_RADIUS * cosf(angle));
    return Box(x - REACH, y - REACH, x + REACH + 1, y + REACH + 1);
}

void TimerView::onUpdate(float seconds) {
    int left = timerSecondsLeft();
    float part = timerPartLeft();
    if ((left > 0) != (_seconds > 0)) { // Started or stopped
        _seconds = left;
        _part = part;
        _stage.slideIn();
        redraw(WHOLE_SCREEN);
        return;
    }
    if (left == 0) {
        if (_wheel.update(seconds)) redraw(_wheel.box());
        return;
    }
    if (left == _seconds) return;
    _seconds = left;
    redraw(TIMER_DIGITS);
    if (fabsf(part - _part) > 0.03f) {
        redraw(RING_BOX);
    } else { // Only its end has moved
        Box end = ringEnd(_part);
        end.add(ringEnd(part));
        redraw(end);
    }
    _part = part;
}

bool TimerView::onPress(int x, int y) {
    _lastY = y;
    _isTurning = _seconds == 0 && _wheel.box().contains(x, y);
    return false;
}

void TimerView::onDrag(int x, int y) {
    if (_isTurning) _wheel.drag(y - _lastY);
    _lastY = y;
}

Box TimerView::buttonAt(int x, int y) const {
    if (y >= BUTTONS_Y) return _seconds == 0 ? WIDE_BUTTON : x < 120 ? LEFT_BUTTON : RIGHT_BUTTON;
    if (y >= CHIPS_Y && _seconds == 0) return chipBox(min(x / 60, 3));
    return Box();
}

void TimerView::onTap(int x, int y) {
    if (_seconds > 0) {
        if (y < BUTTONS_Y) return;
        if (x < 120) extendTimer(1);
        else stopTimer();
    } else if (y >= BUTTONS_Y) {
        _minutes = _wheel.value();
        startTimer(_minutes);
    } else if (y >= CHIPS_Y) {
        _wheel.turnTo(CHIP_MINUTES[min(x / 60, 3)]);
    } else if (_wheel.box().contains(x, y)) {
        _wheel.tap(y);
    }
}

void TimerView::draw(Painter& paint) {
    drawHeader(paint, "Timer");
    if (_seconds > 0) {
        paint.ring(RING_X, RING_Y, RING_RADIUS, RING_WIDTH, _part, Color::accent, Color::RAISED);
        paint.text(timeLeft(_seconds), RING_X, 186, Type::NUMBER, Color::TEXT, Align::CENTER);
        drawButton(paint, LEFT_BUTTON, "+1 min", Color::TEXT);
        drawButton(paint, RIGHT_BUTTON, "Stop", Color::BAD);
        return;
    }
    _wheel.draw(paint);
    paint.text("min", 192, _wheel.box().centerY(), Type::TEXT, Color::DIM);
    for (int i = 0; i < 4; i++) drawButton(paint, chipBox(i), String(CHIP_MINUTES[i]), Color::TEXT);
    drawButton(paint, WIDE_BUTTON, "Start", Color::INK, Color::accent);
}

// ================= ALARM =================

static const Box ALARM_HALF(196, 116, 240, 140);

static String twoDigits(int value) {
    return (value < 10 ? "0" : "") + String(value);
}

static String hourLabel(int hour) {
    return getViewSettings().is12Hours ? String(hourOn12(hour)) : twoDigits(hour);
}

void AlarmView::onOpen() {
    WheelsView::onOpen();
    int minute = getAlarm() >= 0 ? getAlarm() : 7 * 60;
    int x = getViewSettings().is12Hours ? 6 : 26; // Leaves room for AM and PM
    _left.init(x, 56, 80, hourLabel);
    _right.init(x + 108, 56, 80, twoDigits);
    _left.set(0, 23, minute / 60, true);
    _right.set(0, 59, minute % 60, true);
    _isAfternoon = _left.value() >= 12;
    _repeat = getAlarmRepeat();
    _isSnoozing = snoozeMinutesLeft() > 0;
}

Box AlarmView::chipBox(int chip) {
    return Box::sized(6 + chip * 78, 208, 72, 42);
}

void AlarmView::onUpdate(float seconds) {
    WheelsView::onUpdate(seconds);
    bool isAfternoon = _left.value() >= 12;
    if (isAfternoon != _isAfternoon) redraw(ALARM_HALF);
    _isAfternoon = isAfternoon;
    bool isSnoozing = snoozeMinutesLeft() > 0;
    if (isSnoozing != _isSnoozing) redraw(WIDE_BUTTON);
    _isSnoozing = isSnoozing;
}

Box AlarmView::buttonAt(int x, int y) const {
    if (y >= BUTTONS_Y) return !hasAlarm() ? WIDE_BUTTON : x < 120 ? LEFT_BUTTON : RIGHT_BUTTON;
    if (y >= CHIPS_Y) return chipBox(min(x / 80, 2));
    return Box();
}

void AlarmView::onTap(int x, int y) {
    if (y >= BUTTONS_Y) {
        if (!hasAlarm() || x >= 120) setAlarm(_left.value() * 60 + _right.value(), _repeat);
        else if (_isSnoozing) stopSnooze();
        else setAlarm(-1, _repeat);
        _ui.back(); // The panel shows what is set now
    } else if (y >= CHIPS_Y) {
        _repeat = (AlarmRepeat)min(x / 80, 2);
        redraw(Box(0, CHIPS_Y, 240, BUTTONS_Y));
    } else {
        tapWheel(x, y);
    }
}

void AlarmView::draw(Painter& paint) {
    static const char* const REPEATS[] = {"Once", "Daily", "Mon-Fri"}; // By AlarmRepeat
    drawHeader(paint, "Alarm");
    _left.draw(paint);
    _right.draw(paint);
    paint.text(":", _left.box().x1 + 14, _left.box().centerY(), Type::NUMBER, Color::TEXT, Align::CENTER);
    if (getViewSettings().is12Hours) paint.text(_isAfternoon ? "PM" : "AM", ALARM_HALF.centerX(), ALARM_HALF.centerY(), Type::TEXT, Color::TEXT, Align::CENTER);
    for (int i = 0; i < 3; i++) {
        bool isChosen = i == (int)_repeat;
        drawButton(paint, chipBox(i), REPEATS[i], isChosen ? Color::INK : Color::TEXT, isChosen ? Color::accent : Color::CARD);
    }
    if (!hasAlarm()) {
        drawButton(paint, WIDE_BUTTON, "Set alarm", Color::INK, Color::accent);
        return;
    }
    drawButton(paint, LEFT_BUTTON, _isSnoozing ? "End snooze" : "Turn off", Color::BAD);
    drawButton(paint, RIGHT_BUTTON, "Set", Color::INK, Color::accent);
}

// ================= RINGING =================

static const Box SNOOZE_BUTTON(6, 208, 234, 260), STOP_BUTTON(6, 266, 234, 314), ONLY_BUTTON(6, 222, 234, 302);

bool RingView::isSnoozeButton(int y) const {
    return _ui.state().ringText == nullptr && y >= SNOOZE_BUTTON.y0 - 8 && y < STOP_BUTTON.y0 - 3;
}

String RingView::title() const {
    return _ui.state().ringText != nullptr ? String(_ui.state().ringText) : timeNow(false);
}

void RingView::onOpen() {
    _shown = title();
}

void RingView::onUpdate(float seconds) {
    if (title() == _shown) return;
    _shown = title();
    redraw(WHOLE_SCREEN);
}

void RingView::draw(Painter& paint) {
    bool isAlarm = _ui.state().ringText == nullptr;
    paint.text(_shown, 120, 172, isAlarm ? Type::BIG : Type::TITLE, Color::TEXT, Align::CENTER);
    if (isAlarm) {
        paint.card(SNOOZE_BUTTON, 16, Color::accent);
        paint.text("Snooze 10 min", 120, SNOOZE_BUTTON.centerY(), Type::TITLE, Color::INK, Align::CENTER);
    }
    const Box& stop = isAlarm ? STOP_BUTTON : ONLY_BUTTON;
    paint.card(stop, 16, Color::RAISED);
    paint.text("Stop", 120, stop.centerY(), Type::TITLE, Color::TEXT, Align::CENTER);
}
