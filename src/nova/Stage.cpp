#include "Stage.h"

static const unsigned long PICTURE_US = 16000; // 60 pictures a second are enough
static const float SPEED = 11;                 // Of the eyes and of a sliding screen. Fast at first, then slower
static const float SLIDE_FROM = 200;

static LGFX_Sprite* createLayer(lgfx::LGFX_Device* display) {
    LGFX_Sprite* sprite = new LGFX_Sprite(display);
    sprite->setColorDepth(16);
    sprite->setPsram(true);
    if (sprite->createSprite(WHOLE_SCREEN.width(), WHOLE_SCREEN.height()) == nullptr) Serial.println("No memory for the New theme");
    return sprite;
}

void Stage::init(lgfx::LGFX_Device* display) {
    _display = display;
    _content = createLayer(display);
    _shown = createLayer(display);
    _renderer.init(display, _content, _shown, Color::BACKGROUND);
    if (!Painter::loadFonts()) Serial.println("No memory for the fonts of the New theme");
}

void Stage::setScreen(Screen* screen, bool slides) {
    if (screen == _screen) return;
    _screen = screen;
    _slide = 0;
    if (slides) slideIn();
    redraw(WHOLE_SCREEN);
}

void Stage::slideIn() {
    _slide = SLIDE_FROM;
}

void Stage::redraw(const Box& box) {
    for (int i = 0; i < _changedCount; i++) {
        if (!_changed[i].touches(box) && _changedCount < MAX_BOXES) continue;
        _changed[i].add(box);
        return;
    }
    _changed[_changedCount++] = box;
}

int Stage::eyeAt(int x, int y) const {
    for (int i = 0; i < 2; i++) {
        Box box = _renderer.eyeBox(i);
        if (x >= box.x0 && x < box.x1 && fabsf(y - (box.y0 + box.y1) / 2.0f) < 55 * _place.scale) return i == 0 ? -1 : 1; // Also while it is closed
    }
    return 0;
}

void Stage::lookAt(int x, int y, float seconds) {
    face.lookAt((x - _place.x) / 110, (y - _place.y) / 140, seconds);
}

void Stage::draw() {
    unsigned long now = micros();
    _nextPictureUs += PICTURE_US; // From the planned time, so a late picture does not delay all the others
    if ((long)(now - _nextPictureUs) > 0) _nextPictureUs = now;
    float seconds = (now - _lastPictureUs) / 1e6f;
    _lastPictureUs = now;

    for (int i = 0; i < _changedCount; i++) {
        _changed[i].clip(WHOLE_SCREEN);
        if (_changed[i].isEmpty()) continue;
        _painter.begin(_content, _changed[i]);
        _screen->draw(_painter);
        _painter.end();
    }

    face.update(seconds);
    float step = min(1.0f, min(seconds, 0.05f) * SPEED); // A slow picture must not become a jump
    EyePlace goal = _screen->eyePlace();
    _place.x += (goal.x - _place.x) * step;
    _place.y += (goal.y - _place.y) * step;
    _place.scale += (goal.scale - _place.scale) * step;

    int slideBefore = (int)_slide;
    _slide -= _slide * step;
    if (_slide < 1) _slide = 0;
    int slide = (int)_slide;

    Box eyes[2];
    _renderer.setEyes(face.pose(), _place.x, _place.y, _place.scale, eyes);
    bool isAllNew = _isCovered || slide != slideBefore;
    for (int i = 0; i < _changedCount && !isAllNew; i++) {
        Box box = _changed[i];
        if (slide > 0 || box.isEmpty()) isAllNew = !box.isEmpty();
        else _renderer.render(box, slide, false);
    }
    _changedCount = 0;

    if (isAllNew) {
        _renderer.render(WHOLE_SCREEN, slide, _isCovered);
        _isCovered = false;
        return;
    }
    for (const Box& box : eyes) if (!box.isEmpty()) _renderer.render(box, slide, false);
}