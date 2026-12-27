#include "NovaUI.h"
#include "Behaviour.h"

static const int TAP_TOLERANCE = 15;
static const int SWIPE_LENGTH = 60;
static const int EDGE = 30;        // A swipe from here opens the panel
static const int BAR_Y = 262;      // And so does one up from here
static const int HEADER_H = 52, HEADER_W = 70; // The arrow that goes back
static const unsigned long RELEASE_MS = 40;    // The touch screen drops out for a moment while it is pressed
static const unsigned long DOUBLE_TAP_MS = 350;

NovaUI::NovaUI() : _face(*this), _chat(*this), _panel(*this), _clock(*this), _weather(*this), _timer(*this), _alarm(*this), _ring(*this),
    _settings(*this), _connection(*this), _look(*this), _sound(*this), _time(*this), _system(*this), _night(*this),
    _restart(*this, false), _erase(*this, true), _setup(*this) {}

void NovaUI::init(lgfx::LGFX_Device* display, Behaviour* behaviour) {
    _behaviour = behaviour;
    stage.init(display);
}

void NovaUI::show(bool isTouched) {
    stage.show();
    endTouch();
    _isTouchIgnored = isTouched;
    _isStateOld = true;
    _lastTouchMs = _lastUseMs = _shownMs = millis();
}

void NovaUI::showMessages() {
    _isChatShown = true;
    _chatEndMs = millis();
}

void NovaUI::update(const NovaState& state) {
    if (state.isClockHome != _state.isClockHome && !_isStateOld) _page = Page::HOME;
    if (state.isRinging && !_state.isRinging && _page == Page::TIMER) _page = Page::HOME; // It has just finished
    _isStateOld = false;
    _state = state;

    trackChat();
    trackTouch();
    trackTimeout();
    applyEyeColor();

    View* view = currentView();
    if (view != _view) {
        if (_view == &_setup) _shownMs = millis();
        setView(view, view != &_face);
    }
    draw();
}

// The page has its own touch handling. Only the eyes are added here
void NovaUI::updateSetup(TouchPage& page, bool isTouched, int x, int y) {
    unsigned long now = millis();
    _lastUseMs = _chatEndMs = now;
    applyEyeColor();
    if (_view != &_setup || _setup.page() != &page) {
        _setup.setPage(&page);
        page.forceRedraw();
        _shownMs = now;
        if (_view == &_setup) stage.slideIn();
        else setView(&_setup, true);
    }

    bool isNewTouch = isTouched && now - _lastTouchMs > RELEASE_MS;
    if (isTouched) _lastTouchMs = now;
    if (isNewTouch) _isTouchIgnored = now - _shownMs < DOUBLE_TAP_MS;
    if (isNewTouch && !_isTouchIgnored) stage.lookAt(x, y, 1.5f);
    page.update(isTouched && !_isTouchIgnored, x, y);

    if (page.takeRedraw()) stage.redraw(WHOLE_SCREEN);
    draw();
}

void NovaUI::setView(View* view, bool slides) {
    endTouch(); // This touch was meant for the old view
    _view = view;
    _view->onOpen();
    stage.setScreen(_view, slides);
    stage.face.blink();
}

void NovaUI::applyEyeColor() {
    int color = getViewSettings().eyeColor;
    if (color == _eyeColor) return;
    _eyeColor = color;
    const uint8_t* rgb = EYE_PALETTES[color].awake.outer;
    stage.face.setPalette(color);
    Color::setAccent(rgb[0], rgb[1], rgb[2]);
    stage.redraw(WHOLE_SCREEN);
}

void NovaUI::draw() {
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
        case Page::SETTINGS:   return &_settings;
        case Page::CONNECTION: return &_connection;
        case Page::LOOK:       return &_look;
        case Page::SOUND:      return &_sound;
        case Page::TIME:       return &_time;
        case Page::SYSTEM:     return &_system;
        case Page::NIGHT:      return &_night;
        case Page::RESTART:    return &_restart;
        case Page::ERASE:      return &_erase;
        default:            return _state.isClockHome ? (View*)&_clock : &_face;
    }
}

void NovaUI::back() {
    if (_isChatShown) {
        if (!_state.isChatting) _isChatShown = false;
        return;
    }
    switch (_page) {
        case Page::CHAT:
        case Page::TIMER:
        case Page::ALARM:
        case Page::SETTINGS:   _page = Page::PANEL; break;
        case Page::CONNECTION:
        case Page::LOOK:
        case Page::SOUND:
        case Page::TIME:
        case Page::SYSTEM:     _page = Page::SETTINGS; break;
        case Page::NIGHT:      _page = Page::SOUND; break;
        case Page::RESTART:
        case Page::ERASE:      _page = Page::SYSTEM; break;
        default:               _page = Page::HOME; break;
    }
}

// A chat opens by itself, and stays for a while after the answer
void NovaUI::trackChat() {
    unsigned long now = millis();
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
    unsigned long stayMs = _page == Page::PANEL ? 15000 : _page >= Page::SETTINGS ? 60000 : 30000;
    if (millis() - _lastUseMs > stayMs) _page = Page::HOME;
}

ExpressionId NovaUI::calmLook() const {
    return _view != nullptr ? _view->look() : ExpressionId::CALM;
}

PageLink NovaUI::takeLink() {
    PageLink link = _link;
    _link = PageLink::NONE;
    return link;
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
        if (!_isTouching && millis() - _shownMs < DOUBLE_TAP_MS) {
            _isTouchIgnored = true;
            return;
        }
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
    if (_view->hasHeader() && x < HEADER_W && y < HEADER_H) back();
    else if (_view == &_chat && !_state.isChatting) { // Closes it
        _isChatShown = false;
        if (_page == Page::CHAT) _page = Page::HOME;
    } else {
        _view->onTap(x, y);
    }
}