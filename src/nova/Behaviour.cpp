#include "Behaviour.h"
#include "Scenes.h"
#include <Arduino.h>
#include <math.h>

static const unsigned long TAP_MS = 500;       // Held for a shorter time than this = a tap
static const unsigned long RELEASE_MS = 120;
static const unsigned long DROPOUT_MS = 800;   // During a long touch the sensor calibrates itself, and seems to be released
static const unsigned long TAP_GAP_MS = 500;   // Between taps that belong together
static const unsigned long ENJOY_MS = 2000;    // Until then loop() listens whether the person speaks
static const unsigned long QUIET_MS = 1500;

static const float SHAKE_ACCELERATION = 22, SHAKE_ROTATION = 5; // As in Classic
static const float MOVE_ACCELERATION = 1.5f, MOVE_ROTATION = 0.6f;
static const unsigned long LIFT_MS = 250;      // A knock on the table is shorter
static const unsigned long STILL_MS = 3000;    // Before the robot can be picked up again
static const unsigned long DIZZY_MS = 1200;    // Still dizzy after the shaking

static bool hasPassed(unsigned long deadline) {
    return (long)(millis() - deadline) >= 0;
}

// ================= WHAT HAPPENS =================

void Behaviour::update(const Senses& senses, Face& face) {
    unsigned long now = millis();
    float seconds = min((now - _lastUpdateMs) / 1000.0f, 1.0f);
    _lastUpdateMs = now;

    Senses before = _senses;
    _senses = senses;
    if (_senses.emotion != before.emotion) _emotionStartMs = now;

    bool isGuardDisturbed = _senses.isGuarding && _senses.emotion != GUARDING;
    if (_senses.isRinging || _senses.isChatting || isGuardDisturbed) stopScene();
    if (!isFree()) {
        _isHoldUsed = true;
        _lastContactMs = now;
    }

    updateMood(seconds);
    trackTouch();
    trackMotion(seconds);
    trackSleep(before.emotion);
    if (_senses.isGuarding && !before.isGuarding && _senses.emotion == GUARDING && !_senses.isChatting && !_senses.isRinging) react(Reaction::GUARD_STARTS);

    bool isCalm = isFree() && !isSleeping() && !_isHeld && !_isDizzy && _scene == nullptr;
    if (isCalm && _senses.liveliness != Liveliness::CALM) {
        bool isPlayful = _senses.liveliness == Liveliness::PLAYFUL;
        if (_senses.hearsVoice && isQuiet() && hasPassed(_nextVoiceMs)) {
            _nextVoiceMs = now + (isPlayful ? 40000 : 120000);
            react(Reaction::VOICE_NEARBY);
        } else if (_nextIdleMs == 0) {
            _nextIdleMs = now + (isPlayful ? random(6000, 15000) : random(14000, 32000));
        } else if (hasPassed(_nextIdleMs)) {
            _nextIdleMs = 0;
            react(Reaction::IDLE);
        }
    } else {
        _nextIdleMs = 0;
    }

    play(face);
    face.setVoice(_senses.isChatting ? _senses.voiceLevel : 0);
    face.setEnergy(_energy);
    if (buzz() != Buzz::NONE) _lastBuzzMs = now;
}

// Affection comes from the person, and energy from the time of day. Both go back to normal by themselves
void Behaviour::updateMood(float seconds) {
    _isNight = _senses.hour >= 22 || _senses.hour < 6;
    float usualEnergy = _isNight ? 0.2f : 0.8f;
    if (_energy < 0) _energy = usualEnergy;
    _energy += (usualEnergy - _energy) * seconds / 600;
    addAffection((0.5f - _affection) * seconds / 1200);
    if (petLevel() >= 2) addAffection(0.03f * seconds);
}

void Behaviour::addAffection(float change) {
    _affection = constrain(_affection + change, 0.0f, 1.0f);
}

void Behaviour::trackTouch() {
    unsigned long now = millis();
    if (_senses.isTouched) {
        if (!_isHeld) {
            _isHeld = true;
            _isHoldUsed = !isFree();
            _taps = now - _lastTouchMs < TAP_GAP_MS ? _taps + 1 : 1;
            _holdStartMs = now;
            if (_taps == 3 && !_isHoldUsed) {
                react(Reaction::TAPPED_OFTEN);
                _isHoldUsed = true;
                _taps = 0;
            }
        }
        _lastTouchMs = now;
        return;
    }

    unsigned long heldMs = _lastTouchMs - _holdStartMs;
    if (!_isHeld || now - _lastTouchMs < (heldMs > ENJOY_MS ? DROPOUT_MS : RELEASE_MS)) return;
    if (!_isHoldUsed) {
        if (heldMs < TAP_MS) {
            addAffection(0.02f);
            react(Reaction::TAPPED);
        } else {
            react(heldMs > heartsAfterMs() ? Reaction::LOVED : Reaction::PETTED);
        }
    }
    _isHeld = false;
}

void Behaviour::trackMotion(float seconds) {
    unsigned long now = millis();
    if (_senses.acceleration > SHAKE_ACCELERATION || _senses.rotation > SHAKE_ROTATION) {
        if (!_isDizzy && isFree()) stopScene();
        _isDizzy = true;
        _isHoldUsed = true;
        _lastShakeMs = _lastMotionMs = now;
    }
    if (_isDizzy) {
        if (now - _lastShakeMs < DIZZY_MS) return;
        _isDizzy = false;
        if (!isFree()) return;
        addAffection(-0.15f);
        react(Reaction::SHAKEN);
        return;
    }

    bool isMoving = fabsf(_senses.acceleration - _restAcceleration) > MOVE_ACCELERATION || _senses.rotation > MOVE_ROTATION;
    if (!isMoving) {
        _restAcceleration += (_senses.acceleration - _restAcceleration) * min(1.0f, seconds);
        return;
    }
    if (now - _lastBuzzMs < 400) return; // Its own motor
    if (now - _lastMotionMs > STILL_MS) _movedMs = 0;
    _lastMotionMs = now;
    if (_movedMs > LIFT_MS) return;      // It knows already
    _movedMs += seconds * 1000;
    if (_movedMs > LIFT_MS && isFree() && !isSleeping() && !_isHeld) react(Reaction::PICKED_UP);
}

void Behaviour::trackSleep(Emotion before) {
    if (!isFree() || _senses.emotion == before) return;
    if (_senses.emotion == SLEEPY) {
        react(Reaction::FALLING_ASLEEP);
    } else if (_senses.emotion == ASLEEP) {
        stopScene();
    } else if (before == ASLEEP) {
        react(millis() - _lastMotionMs < 500 ? Reaction::STARTLED : Reaction::WOKEN);
    } else if (before == SLEEPY) {
        stopScene();
    }
}

void Behaviour::hearNoise() {
    if (!isFree() || !isQuiet()) return;
    if (_senses.emotion == ASLEEP) react(Reaction::NOISE_ASLEEP);
    else if (!isSleeping()) react(Reaction::NOISE);
}

void Behaviour::hearName() {
    if (isFree() && !isSleeping()) react(Reaction::CALLED); // It wakes up on its own
}

void Behaviour::feelContact() {
    _lastContactMs = millis();
}

void Behaviour::feelStroke() {
    if (!isFree() || isSleeping()) return;
    addAffection(0.04f);
    react(Reaction::STROKED);
}

void Behaviour::feelPoke(int side) {
    if (!isFree() || isSleeping()) return;
    _pokes = millis() - _lastPokeMs < 800 ? _pokes + 1 : 1;
    _lastPokeMs = millis();
    if (_pokes < 3) return;
    _pokes = 0;
    addAffection(-0.08f);
    react(Reaction::POKED, -side); // The scenes are written for the left eye
}

void Behaviour::loseWifi() {
    if (isFree() && !isSleeping() && _scene == nullptr) react(Reaction::WIFI_LOST);
}

// ================= STATES =================

bool Behaviour::isQuiet() const {
    unsigned long now = millis();
    return !_isHeld && now - _lastContactMs > QUIET_MS && now - _lastTouchMs > QUIET_MS
        && now - _lastMotionMs > QUIET_MS && now - _lastBuzzMs > QUIET_MS;
}

unsigned long Behaviour::heartsAfterMs() const {
    return 6500 - 3000 * _affection;
}

int Behaviour::petLevel() const {
    if (!_isHeld || _isHoldUsed) return 0;
    unsigned long heldMs = millis() - _holdStartMs;
    if (_senses.isProbing || heldMs < ENJOY_MS) return 1;
    if (heldMs < heartsAfterMs()) return 2;
    return (heldMs - heartsAfterMs()) % 8000 < 4500 ? 3 : 2; // Hearts, and then it just enjoys it for a while
}

ExpressionId Behaviour::stateExpression() const {
    if (_senses.isRinging) return ExpressionId::EXCITED;
    if (_senses.isChatting) {
        if (_senses.isListening) return ExpressionId::LISTENING;
        if (_senses.isThinking) return ExpressionId::THINKING;
        switch (_senses.emotion) { // The answer begins with one of these
            case HAPPY:    return ExpressionId::HAPPY;
            case LOVE:     return ExpressionId::LOVE;
            case EXCITED:  return ExpressionId::EXCITED;
            case CONFUSED: return ExpressionId::CONFUSED;
            case SAD:      return ExpressionId::SAD;
            case ANGRY:    return ExpressionId::ANGRY;
            case PANIC:    return ExpressionId::SCARED;
            case DIZZY:    return ExpressionId::DIZZY;
            case SLEEPY:   return ExpressionId::SLEEPY;
            case INNOCENT: return ExpressionId::THINKING; // Fills the gaps between the flags
            default:       return ExpressionId::CALM;
        }
    }
    if (_senses.isGuarding) {
        if (_senses.emotion == GUARDING) return ExpressionId::ON_GUARD;
        bool isStartled = _senses.emotion == PANIC && millis() - _emotionStartMs < 500;
        return isStartled ? ExpressionId::SCARED : ExpressionId::FURIOUS;
    }
    if (_isDizzy) return ExpressionId::DIZZY;
    switch (petLevel()) {
        case 1: return ExpressionId::HAPPY;
        case 2: return ExpressionId::ENJOYING;
        case 3: return ExpressionId::LOVE;
    }
    if (_senses.emotion == SLEEPY) return ExpressionId::SLEEPY;
    if (_senses.emotion == ASLEEP) return ExpressionId::ASLEEP;
    return ExpressionId::CALM;
}

// ================= SCENES =================

bool Behaviour::fits(const Scene& scene) const {
    switch (scene.fits) {
        case Fits::LIVELY: return _energy > 0.5f;
        case Fits::TIRED:  return _energy < 0.4f;
        case Fits::FOND:   return _affection > 0.6f;
        case Fits::HURT:   return _affection < 0.35f;
        default:           return true;
    }
}

void Behaviour::react(Reaction reaction, int side) {
    const ReactionInfo& info = REACTIONS[(int)reaction];
    if (_scene != nullptr && info.priority < _priority) return;

    int8_t& last = _lastScene[(int)reaction];
    int chosen = last, chances = 0;
    for (int i = 0; i < info.count; i++) {
        if (i == last || !fits(info.scenes[i])) continue;
        int chance = info.scenes[i].fits == Fits::ALWAYS ? 1 : 2; // The mood should show
        chances += chance;
        if (random(chances) < chance) chosen = i;
    }
    last = chosen;

    _scene = &info.scenes[chosen];
    _priority = info.priority;
    _step = 0;
    _stepStartMs = millis();
    _isStepNew = true;
    _side = _scene->isOneSided ? 1 : side != 0 ? side : random(2) ? 1 : -1;
    bool isSlow = _energy < 0.35f && (reaction == Reaction::WOKEN || reaction == Reaction::IDLE);
    _pace = isSlow ? 1.4f : 1;
}

void Behaviour::play(Face& face) {
    while (_scene != nullptr) {
        unsigned long stepMs = _scene->steps[_step].ms * _pace;
        if (millis() - _stepStartMs < stepMs) break;
        _stepStartMs += stepMs;
        _isStepNew = true;
        if (++_step == _scene->count) stopScene();
    }
    if (_scene == nullptr) {
        face.setExpression(stateExpression());
        return;
    }
    if (!_isStepNew) return;
    _isStepNew = false;

    const Step& step = _scene->steps[_step];
    face.setExpression(step.look);
    if (step.gazeX != 0 || step.gazeY != 0) face.lookAt(step.gazeX * _side / 100.0f, step.gazeY / 100.0f, step.ms * _pace / 1000);
    if (step.kick != 0) face.kick(step.kick);
    if (step.blinks) face.blink();
}

// ================= MOTOR =================

Buzz Behaviour::buzz() const {
    if (_scene != nullptr) return _scene->steps[_step].buzz;
    if (_senses.isRinging || _senses.isChatting) return Buzz::NONE;
    if (_senses.isGuarding) return _senses.emotion == GUARDING ? Buzz::NONE : Buzz::GROWL;
    if (_isDizzy) return Buzz::SWAY;
    return petLevel() >= 2 ? Buzz::PURR : Buzz::NONE;
}

int Behaviour::motorPower() const {
    unsigned long now = millis();
    unsigned long t = now - (_scene != nullptr ? _stepStartMs : _emotionStartMs);
    switch (buzz()) {
        case Buzz::TICK:   return t < 90 ? 130 : 0;
        case Buzz::GREET:  return t < 80 ? 255 : t < 160 ? 0 : t < 250 ? 210 : 0;
        case Buzz::GIGGLE: return now % 600 < 100 ? 120 : now % 600 < 200 ? 0 : now % 600 < 300 ? 90 : 0;
        case Buzz::GROWL:  return t < 130 ? 240 : t < 230 ? 0 : t < 360 ? 210 : 0;
        case Buzz::SWAY:   return now / 110 % 3 == 0 ? 120 + (int)(fabsf(sinf(now % 100000 / 70.0f)) * 110) : 0;
        case Buzz::PURR:   return 195 + (int)(sinf(now % 100000 / 30.0f) * 60);
        default:           return 0;
    }
}