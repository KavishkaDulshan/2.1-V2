#include "RobotVoice.h"

#include <esp_heap_caps.h>
#include <esp_partition.h>
#include "Pronouncer.h"

extern "C" {
#include "snt_nano.h"
}

static const char* PARTITION = "speech";
static const uint32_t VERSION = 1;
static const size_t ARENA_BYTES = 48 * 1024;    // The voice uses up to 38 KB, for a text of any length
static const size_t MAX_PIECE = 200;            // Phonemes. The voice accepts 207 with the marks for start and end
static const float SILENCE = 0.004f;
static const float GAIN = 1.8f;                // As loud as Groq's voice

// The start of speech_data/speech.dat, see scripts/make_speech_data.py
struct SpeechData {
    char magic[8];
    uint32_t version, bytes;
    struct { uint32_t offset, bytes; } index, words, rules, front, decoder;
};

static Pronouncer pronouncer;
static uint8_t* front = nullptr;   // The two halves of the voice. In PSRAM, because reading them from flash takes 1.4 times as long
static uint8_t* decoder = nullptr;
static uint8_t* arena = nullptr;
static bool isReady = false;
static volatile uint32_t expectedSamples = 0;
static float samplesPerSound = 1700; // Learned from what has been spoken

static uint8_t* copyToPsram(const uint8_t* from, size_t bytes) {
    uint8_t* copy = (uint8_t*)heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM);
    if (copy) memcpy(copy, from, bytes);
    return copy;
}

bool robotVoiceStart() {
    const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
    SpeechData data;
    if (!part || esp_partition_read(part, 0, &data, sizeof(data)) != ESP_OK || memcmp(data.magic, "R21VOICE", 8) != 0 ||
        data.version != VERSION || data.bytes > part->size) {
        Serial.println("[VOICE] No voice in flash. Run: pio run -t upload_voice_model");
        return false;
    }

    const void* mapped = nullptr;
    static spi_flash_mmap_handle_t handle;
    if (esp_partition_mmap(part, 0, data.bytes, SPI_FLASH_MMAP_DATA, &mapped, &handle) != ESP_OK) {
        Serial.println("[VOICE] Cannot map the voice");
        return false;
    }
    const uint8_t* base = (const uint8_t*)mapped;
    pronouncer.begin((const uint32_t*)(base + data.index.offset), data.index.bytes, base + data.words.offset, data.words.bytes,
                     base + data.rules.offset, data.rules.bytes);

    front = copyToPsram(base + data.front.offset, data.front.bytes);
    decoder = copyToPsram(base + data.decoder.offset, data.decoder.bytes);
    arena = (uint8_t*)heap_caps_aligned_alloc(16, ARENA_BYTES, MALLOC_CAP_SPIRAM);
    isReady = front && decoder && arena && snt_nano_begin();
    Serial.println(isReady ? "[VOICE] Ready" : "[VOICE] Not enough memory");
    return isReady;
}

bool isRobotVoiceReady() {
    return isReady;
}

uint32_t robotVoiceLength() {
    return expectedSamples;
}

struct Output {
    void (*play)(const int16_t* samples, size_t count);
    bool hasStarted;
    unsigned long startMs;
    uint32_t blocks, samples;
};

// Called with 256 samples at a time
static int onSound(const float* pcm, int count, void* user) {
    Output* out = (Output*)user;
    if (!out->hasStarted) { // Some silence is left at the start. Skip it, so that the robot answers sooner
        bool isSilent = true;
        for (int i = 0; i < count; i++) if (fabsf(pcm[i]) > SILENCE) isSilent = false;
        if (isSilent) return 0;
        out->hasStarted = true;
        if (out->startMs) Serial.printf("[VOICE] First sound after %lu ms\n", millis() - out->startMs);
    }
    int16_t samples[256];
    for (int done = 0; done < count;) {
        int n = min(count - done, 256);
        for (int i = 0; i < n; i++) samples[i] = (int16_t)constrain(pcm[done + i] * (GAIN * 32767.0f), -32768.0f, 32767.0f);
        out->play(samples, n);
        out->samples += n;
        done += n;
    }
    // Making speech never waits until the sound buffer is full, which takes over 5 s. The idle task must run
    // sooner than that, or its watchdog reports a hang
    if (++out->blocks % 32 == 0) vTaskDelay(1);
    return 0;
}

bool robotVoiceSpeak(const String& text, void (*play)(const int16_t* samples, size_t count)) {
    if (!isReady) return false;
    unsigned long startMs = millis();
    expectedSamples = 0;
    std::string sounds = pronouncer.pronounce(text.c_str());
    if (sounds.empty()) return true;

    static int32_t ids[MAX_PIECE + 2];
    size_t made = 0, soundsMade = 0;
    expectedSamples = sounds.size() * samplesPerSound;
    bool isFirst = true;
    while (!sounds.empty()) {
        size_t length = Pronouncer::pieceLength(sounds, MAX_PIECE);
        int count = 0;
        ids[count++] = 1; // Start
        for (size_t i = 0; i < length; i++) ids[count++] = (uint8_t)sounds[i];
        ids[count++] = 2; // End
        soundsMade += length;
        while (length < sounds.size() && sounds[length] == Pronouncer::SPACE) length++;
        sounds.erase(0, length);

        Output out = {play, false, isFirst ? startMs : 0, 0, 0};
        snt_nano_config config = {front, decoder, arena, ARENA_BYTES, nullptr, 7, 1};
        snt_nano_stats stats = {};
        int error = snt_nano_synthesize(&config, ids, count, onSound, &out, &stats);
        if (error != 0) {
            Serial.printf("[VOICE] Failed: %d\n", error);
            return false;
        }
        made += out.samples;
        samplesPerSound = made / (float)soundsMade;
        expectedSamples = made + sounds.size() * samplesPerSound;
        isFirst = false;
    }
    Serial.printf("[VOICE] Made %.1f s of speech in %.1f s\n", made / (float)ROBOT_VOICE_RATE, (millis() - startMs) / 1000.0f);
    return true;
}
