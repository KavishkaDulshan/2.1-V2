#ifndef NOVA_BEHAVIOUR_H
#define NOVA_BEHAVIOUR_H

#include "../RobotControl.h" // Liveliness
#include "../RobotEyes.h"    // Emotion
#include "Face.h"

struct Scene;

enum class Buzz : uint8_t { NONE, TICK, GREET, GIGGLE, GROWL, SWAY, PURR }; // Patterns of the motor

enum class Reaction : uint8_t { // Their scenes are in Scenes.h, in the same order
    TAPPED, TAPPED_OFTEN, PETTED, LOVED, STROKED, POKED,
    PICKED_UP, SHAKEN, NOISE, NOISE_ASLEEP, VOICE_NEARBY, CALLED,
    WOKEN, STARTLED, FALLING_ASLEEP, GUARD_STARTS, WIFI_LOST, IDLE,
    COUNT
};

// In the order of importance: a reaction can only interrupt a less important one
enum class Priority : uint8_t { IDLE, SOUND, MOTION, TOUCH, WAKING };

// What the robot is doing and feeling now
struct Senses {
    Emotion emotion = NEUTRAL;
    bool isRinging = false;
    bool isChatting = false, isListening = false, isThinking = false;
    bool isGuarding = false;
    bool isTouched = false;       // The sensor
    bool isProbing = false;       // It is held, but this may still become a question
    float acceleration = 9.8f;    // m/s2
    float rotation = 0;           // rad/s
    bool hearsVoice = false;      // Of somebody nearby
    float voiceLevel = 0;         // 0 to 1, of whoever speaks in the chat
    int hour = 12;
    Liveliness liveliness = Liveliness::NORMAL;
    ExpressionId calmLook = ExpressionId::CALM; // While it has nothing else to show
};

// Decides how the New theme's face reacts. loop() still owns what the robot does (chat, guard mode, sleep, ringing), as in
// Classic. This only watches it, and shows it in its own way: a state has an expression, an event plays a scene.
// Only loop() may use it
class Behaviour {
public:
    static const unsigned long DROWSY_MS = 8000; // From sleepy to asleep

    Behaviour() { memset(_lastScene, -1, sizeof(_lastScene)); }

    void update(const Senses& senses, Face& face);
    int motorPower() const; // 0 to 255
    unsigned long sleepAfterMs() const { return _isNight ? 60000 : 120000; }

    // Things that happen at one moment
    void hearNoise();
    void hearName();
    void feelStroke();                // Across the face on the screen
    void feelPoke(int side);          // Into an eye, -1 = left, 1 = right
    void loseWifi();
    void feelContact();               // Any touch of the screen. The microphone hears it

private:
    Senses _senses;
    unsigned long _emotionStartMs = 0;
    bool _isNight = false;
    float _energy = -1, _affection = 0.5f; // Mood, 0 to 1. It changes slowly
    unsigned long _lastUpdateMs = 0;

    // The scene that is being played, nullptr = none
    const Scene* _scene = nullptr;
    Priority _priority = Priority::IDLE;
    int _step = 0;
    unsigned long _stepStartMs = 0;
    bool _isStepNew = false;
    float _pace = 1;                  // Longer steps when tired
    int _side = 1;                    // -1 = mirrored
    int8_t _lastScene[(int)Reaction::COUNT];

    // The sensor
    bool _isHeld = false, _isHoldUsed = false; // Used: it was for a chat, or stopped the ringing
    unsigned long _holdStartMs = 0, _lastTouchMs = 0;
    int _taps = 0;

    unsigned long _lastContactMs = 0; // Sounds and movements right after a touch come from the hand
    unsigned long _lastBuzzMs = 0;
    unsigned long _lastMotionMs = 0, _lastShakeMs = 0;
    float _restAcceleration = 9.8f;   // What the sensor shows while the robot stands still
    float _movedMs = 0;
    bool _isDizzy = false;
    int _pokes = 0;
    unsigned long _lastPokeMs = 0;
    unsigned long _nextIdleMs = 0, _nextVoiceMs = 0;

    void react(Reaction reaction, int side = 0); // Side: 0 = any
    void stopScene() { _scene = nullptr; }
    void play(Face& face);
    bool fits(const Scene& scene) const;
    void updateMood(float seconds);
    void addAffection(float change);
    void trackTouch();
    void trackMotion(float seconds);
    void trackSleep(Emotion before);
    bool isFree() const { return !_senses.isRinging && !_senses.isChatting && !_senses.isGuarding; } // To react as it likes
    bool isSleeping() const { return isFree() && (_senses.emotion == SLEEPY || _senses.emotion == ASLEEP); }
    bool isQuiet() const;                         // Nobody has touched or moved the robot just now
    int petLevel() const;                         // 0 = none, 1 = smiles, 2 = enjoys it, 3 = in love
    unsigned long heartsAfterMs() const;
    ExpressionId stateExpression() const;
    Buzz buzz() const;
};

#endif // NOVA_BEHAVIOUR_H
