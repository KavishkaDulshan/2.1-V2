#include "NovaUI.h"
#include "Behaviour.h"

extern ChatUI chatUI; // The messages

static const int TAP_TOLERANCE = 15;
static const int SWIPE_LENGTH = 60;
static const int EDGE = 30;        // A swipe from here opens the panel
static const int BAR_Y = 262;      // And so does one up from here
static const int HEADER_H = 52, HEADER_W = 70; // The arrow that goes back
static const unsigned long RELEASE_MS = 40;    // The touch screen drops out for a moment while it is pressed

NovaUI::NovaUI() : _face(*this), _chat(*this), _panel(*this), _clock(*this), _weather(*this), _timer(*this), _alarm(*this), _ring(*this) {}

void NovaUI::init(lgfx::LGFX_Device* display, Behaviour* behaviour) {
    _behaviour = behaviour;
    stage.init(display);
}

void NovaUI::show(bool isTouched) {
    stage.show();
    endTouch();
    _isTouchIgnored = isTouched;
    _lastTouchMs = _lastUseMs = millis();
}

void NovaUI::update(const NovaState& state) {
    if (state.isClockHome != _state.isClockHome) _page = Page::HOME;
    if (state.isRinging && !_state.isRinging && _page == Page::TIMER) _page = Page::HOME; // It has just finished
    _state = state;

    trackChat();
    trackTouch();
    trackTimeout();

    View* view = currentView();
    if (view != _view) {
        endTouch(); // This touch was meant for the old view
        _view = view;
        _view->onOpen();
        stage.setScreen(_view, _view != &_face);
        stage.face.blink();
    }
    if (!stage.isPictureDue()) return;
    unsigned long now = millis();
    _view->onUpdate(min(now - _lastPictureMs, 100UL) / 1000.0f);
    _lastPictureMs = now;
    stage.draw();
}

// ================= WHAT IS SHOWN =================

View* NovaUI::currentView() {
    if (_state.isRinging) return &_ring;
    if (_isChatShown) return &_chat;
    switch (_page) {
        case Page::PANEL:   return &_panel;
        case Page::CHAT:    return &_chat;
        case Page::WEATHER: return &_weather;
        case Page::TIMER:   return &_timer;
        case Page::ALARM:   return &_alarm;
        default:            return _state.isClockHome ? (View*)&_clock : &_face;
    }
}

void NovaUI::back() {
    if (_isChatShown) {
        if (!_state.isChatting) _isChatShown = false;
        return;
    }
    bool isFromPanel = _page == Page::CHAT || _page == Page::TIMER || _page == Page::ALARM;
    _page = isFromPanel ? Page::PANEL : Page::HOME;
}

// A chat opens by itself, and stays for a while after the answer
void NovaUI::trackChat() {
    unsigned long now = millis();
    if (_view == nullptr && !chatUI.getMessages().empty()) { // From setup()
        _isChatShown = true;
        _chatEndMs = now;
    }
    if (_state.isChatting) {
        _isChatShown = true;
        _lastUseMs = now;
    } else if (_wasChatting) {
        _chatEndMs = now;
        if (!_chat.hasNews()) _isChatShown = false; // Only a noise, or a command
    }
    _wasChatting = _state.isChatting;
    if (_isTouching) _chatEndMs = now;
    if (_isChatShown && !_state.isChatting && !_state.isRinging && now - _chatEndMs > _chat.readingMs()) _isChatShown = false;
}

// Back to the face when nobody uses the page any more
void NovaUI::trackTimeout() {
    if (_isTouching || _state.isRinging) _lastUseMs = millis();
    if (_page == Page::HOME || (_page == Page::TIMER && timerSecondsLeft() > 0)) return;
    if (millis() - _lastUseMs > (_page == Page::PANEL ? 15000 : 30000)) _page = Page::HOME;
}

ExpressionId NovaUI::calmLook() const {
    return _view == &_weather ? _weather.look() : ExpressionId::CALM;
}

PageRequest NovaUI::takeRequest() {
    PageRequest request = _request;
    _request = PageRequest::NONE;
    return request;
}

// ================= TOUCH =================

void NovaUI::endTouch() {
    if (_isTouching && _view != nullptr) {
        _view->release();
        _view->onRelease();
        _isTouchIgnored = true; // Until the finger lets go
    }
    _isTouching = false;
}

void NovaUI::trackTouch() {
    if (_view == nullptr) return;
    int x = _state.x, y = _state.y;
    if (_state.isTouched) {
        _lastTouchMs = millis();
        if (_isTouchIgnored) return;
        if (!_isTouching) {
            _isTouching = true;
            _firstX = _lastX = x;
            _firstY = _lastY = y;
            _view->press(x, y);
            _isTouchTaken = _view->onPress(x, y);
            if (stage.eyeAt(x, y) == 0) stage.lookAt(x, y, 1.5f);
            return;
        }
        _lastX = x;
        _lastY = y;
        if (abs(x - _firstX) >= TAP_TOLERANCE || abs(y - _firstY) >= TAP_TOLERANCE) _view->release(); // No tap any more
        _view->onDrag(x, y);

        // The panel comes while the finger is still moving
        if (_isTouchTaken || !(isHome() || _view == &_chat) || _state.isChatting) return;
        bool isFromSide = (_firstX < EDGE && x - _firstX > SWIPE_LENGTH) || (_firstX > 240 - EDGE && _firstX - x > SWIPE_LENGTH);
        bool isFromBelow = isHome() && _firstY >= BAR_Y && _firstY - y > SWIPE_LENGTH * 2 / 3;
        if (!isFromSide && !isFromBelow) return;
        _isChatShown = false;
        open(Page::PANEL);
        return;
    }

    if (millis() - _lastTouchMs <= RELEASE_MS) return;
    _isTouchIgnored = false;
    if (!_isTouching) return;
    endTouch();
    _isTouchIgnored = false;
    if (_isTouchTaken) return;

    int dx = _lastX - _firstX, dy = _lastY - _firstY;
    if (abs(dx) < TAP_TOLERANCE && abs(dy) < TAP_TOLERANCE) tap(_firstX, _firstY);
    else if (dx > SWIPE_LENGTH && abs(dy) < dx / 2 && !isHome()) back();
    else if (_view == &_panel && dy > SWIPE_LENGTH && abs(dx) < dy / 2) back();
}

void NovaUI::tap(int x, int y) {
    bool hasHeader = _view == &_weather || _view == &_timer || _view == &_alarm;
    if (hasHeader && x < HEADER_W && y < HEADER_H) back();
    else if (_view == &_chat && !_state.isChatting) { // Closes it
        _isChatShown = false;
        if (_page == Page::CHAT) _page = Page::HOME;
    } else {
        _view->onTap(x, y);
    }
}