#ifndef SPEECH_DETECTOR_H
#define SPEECH_DETECTOR_H

#include <atomic>
#include <stdint.h>

// Tells the voice of someone close to the robot from other sound, with the voice detector of ESP-SR
// and a check that the voice is louder than the room.
// i2sReadTask feeds it all the time, because it has to know the room. loop() asks for the results.
class SpeechDetector {
public:
    bool init();
    void feed(const int16_t* samples, int count, bool isRoom); // isRoom: nobody is talking to the robot now

    void start(uint32_t ignoreMs); // Count from zero, after ignoring this much sound
    bool hasSpeech() const { return _speechFrames >= MIN_SPEECH_FRAMES; }
    bool isSpeechStarting() const { return _speechFrames > 0 && silenceMs() < 200; } // Too early to be sure
    uint32_t silenceMs() const { return _silentFrames * FRAME_MS; } // Since the last speech, or since start()

private:
    static const int FRAME_MS = 30;
    static const int FRAME_SAMPLES = 16 * FRAME_MS;
    static const uint32_t MIN_SPEECH_FRAMES = 7;

    void onFrame(bool isRoom);
    float frameLevel();

    void* _strict = nullptr;    // Finds the start of speech
    void* _sensitive = nullptr; // Also hears the soft parts, so it finds the end
    int16_t _frame[FRAME_SAMPLES];
    int _frameCount = 0;
    float _roomLevel = 0;
    float _filter[2] = {0, 0};

    std::atomic<uint32_t> _speechFrames{0};
    std::atomic<uint32_t> _silentFrames{0};
    std::atomic<int32_t> _ignoreFrames{0};
};

#endif // SPEECH_DETECTOR_H
