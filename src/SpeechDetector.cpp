#include "SpeechDetector.h"

#include <math.h>
#include <string.h>

extern "C" {
#include "esp_vad.h"
}

// Tuned with recordings from the robot's own microphone. There, most sentences spoken close by reach a level of
// 500 to 1500, and a quiet room has about 120.
// The strict mode alone rejects noise and a TV in the background, but not a loud TV
static const vad_mode_t STRICT = VAD_MODE_4;
static const vad_mode_t SENSITIVE = VAD_MODE_3;
static const float LOUDER_THAN_ROOM = 2.0f;
static const float MIN_LEVEL = 250.0f;     // Needed even in a silent room
static const float MAX_LEVEL = 450.0f;     // A voice close to the robot always counts, whatever the room was like
static const float LOUD_VOICE = 1500.0f;
static const float SOFT_PART = 0.7f;       // Once someone speaks, the softer parts of the sentence count as well
static const float ROOM_AVERAGING = 0.01f; // Average over about 3 s

bool SpeechDetector::init() {
    _strict = vad_create(STRICT);
    _sensitive = vad_create(SENSITIVE);
    return _strict != nullptr && _sensitive != nullptr;
}

void SpeechDetector::start(uint32_t ignoreMs) {
    _ignoreFrames = ignoreMs / FRAME_MS;
    _speechFrames = 0;
    _silentFrames = 0;
}

void SpeechDetector::feed(const int16_t* samples, int count, bool isRoom) {
    if (_strict == nullptr || _sensitive == nullptr) return;
    while (count > 0) {
        int n = FRAME_SAMPLES - _frameCount;
        if (n > count) n = count;
        memcpy(_frame + _frameCount, samples, n * sizeof(int16_t));
        _frameCount += n;
        samples += n;
        count -= n;
        if (_frameCount == FRAME_SAMPLES) {
            _frameCount = 0;
            onFrame(isRoom);
        }
    }
}

// RMS of the sound above 200 Hz. Below that, the microphone mostly hears bumps against the table
float SpeechDetector::frameLevel() {
    static const float B = 0.94597686f, A1 = -1.88903308f, A2 = 0.89487434f; // Butterworth, B1 = -2 B, B2 = B
    float squares = 0;
    for (int i = 0; i < FRAME_SAMPLES; i++) {
        float in = _frame[i] * B;
        float out = in + _filter[0];
        _filter[0] = -2 * in - A1 * out + _filter[1];
        _filter[1] = in - A2 * out;
        squares += out * out;
    }
    return sqrtf(squares / FRAME_SAMPLES);
}

void SpeechDetector::onFrame(bool isRoom) {
    float level = frameLevel();
    float needed = fminf(fmaxf(_roomLevel * LOUDER_THAN_ROOM, MIN_LEVEL), MAX_LEVEL);
    if (isRoom) _roomLevel += (level - _roomLevel) * ROOM_AVERAGING;

    // Both always get every frame, because they adapt to the sound over time
    bool isSpeech = vad_process(_strict, _frame, 16000, FRAME_MS) == VAD_SPEECH && level > needed;
    bool isVoice = vad_process(_sensitive, _frame, 16000, FRAME_MS) == VAD_SPEECH && level > needed * SOFT_PART;

    if (isSpeech) _nearbyFrames = _nearbyFrames < 38 ? _nearbyFrames + 2 : 40;
    else if (_nearbyFrames > 0) _nearbyFrames--;
    _voicePercent = isVoice ? (int32_t)fminf(level / LOUD_VOICE * 100, 100) : 0;

    if (_ignoreFrames > 0) {
        _ignoreFrames--;
        return;
    }
    if (isSpeech) _speechFrames++;
    if (isSpeech || (isVoice && _speechFrames > 0)) _silentFrames = 0;
    else _silentFrames++;
}
