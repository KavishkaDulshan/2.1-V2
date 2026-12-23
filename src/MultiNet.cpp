#include "MultiNet.h"

#include <Arduino.h>
#include <math.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <freertos/stream_buffer.h>

extern "C" {
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "mn_pool.h"
#include "model_path.h"
}

extern volatile bool keyword_wake_word;
extern volatile bool keyword_cmd_sleep;
extern volatile bool keyword_cmd_guard;
extern volatile bool keyword_loud_noise;
bool keywordsPaused();

static const char* PARTITION = "voice"; // Written by: pio run -t upload_voice_model
static const float CUT_OFF = 0.08f;     // Lower finds more phrases, but also more wrong ones
static const int LOUD_NOISE = 30000;    // Peak of 32767
static const uint32_t RESUME_MS = 500;  // Quiet time after the robot has spoken or recorded
static const uint32_t REPORT_MS = 30000;
static const int TIMEOUT_MS = 10000;    // MultiNet gives up after this long without a phrase
static const int FRAME_SAMPLES = 512;   // 32 ms, the size MultiNet7 needs
static const uint32_t REPEAT_FRAMES = 62; // 2 s, longer than any phrase

enum { WAKE = 1, GUARD, SLEEP };
static const char* const NAMES[] = {"?", "WAKE", "GUARD", "SLEEP"};

// One id can have several pronunciations. The phonemes come from multinet_g2p.py in ESP-SR, for example
// "guard my desk" is GnRD Mi DfSK. The extra ones cover accents, such as "guard" without the R.
struct Phrase { int id; const char* text; const char* phonemes; };
static const Phrase PHRASES[] = {
    {WAKE,  "HEY TWO POINT ONE", "hd To PuNT WcN"},
    {WAKE,  "HE TWO POINT ONE",  "hm To PuNT WcN"},
    {WAKE,  "HEY TWO POIN ONE",  "hd To PuN WcN"},
    {GUARD, "GUARD MY DESK",     "GnRD Mi DfSK"},
    {GUARD, "GUAD MY DESK",      "GnD Mi DfSK"},
    {GUARD, "GUAD MY DISK",      "GnD Mi DgSK"},
    {SLEEP, "GO TO SLEEP",       "Gb To SLmP"},
    {SLEEP, "GO TA SLEEP",       "Gb Tc SLmP"},
};

static esp_mn_iface_t* mn = nullptr;
static model_iface_data_t* model = nullptr;
static StreamBufferHandle_t audio = nullptr;
static volatile uint32_t dropped = 0;
static int16_t* recent = nullptr; // The last REPEAT_FRAMES frames, used in a circle

// ESP-SR 1.9.2: mn7_en compares a log score (default cut-off -2, i.e. 0.135), but set_det_threshold stores a plain
// 0..1 value, after which nothing is ever detected. Write the log value to the same field instead.
static void setCutOff(float p) {
    float* field = (float*)model + 57;
    if (fabsf(*field + 2.0f) > 0.001f) {
        Serial.printf("[MN7] Unexpected cut-off field %.3f, left alone\n", *field);
        return;
    }
    *field = logf(p);
}

void multiNetFeed(const int16_t* samples, int count) {
    if (!audio) return;
    // All or nothing: half a sample would turn everything after it into noise
    if (xStreamBufferSpacesAvailable(audio) < (size_t)count * 2) dropped++;
    else xStreamBufferSend(audio, samples, count * 2, 0);
}

static void onPhrase(int id, float score) {
    Serial.printf("[MN7] HEARD %s score %.3f at %lu ms\n", NAMES[id & 3], score, millis());
    if      (id == WAKE)  keyword_wake_word = true;
    else if (id == GUARD) keyword_cmd_guard = true;
    else if (id == SLEEP) keyword_cmd_sleep = true;
}

static void checkLoudNoise(const int16_t* pcm, int count) {
    static uint32_t lastMs = 0;
    int peak = 0;
    for (int i = 0; i < count; i++) peak = max(peak, abs((int)pcm[i]));
    if (peak > LOUD_NOISE && millis() - lastMs > 1500) {
        lastMs = millis();
        Serial.printf("[MN7] Loud noise, peak %d\n", peak);
        keyword_loud_noise = true;
    }
}

static void report(uint32_t frames, uint32_t busyUs, uint32_t worstUs) {
    const mnpool_stats_t* pool = mnpool_stats(0);
    Serial.printf("[MN7] %u us per 32 ms (worst %u), dropped %u, internal RAM free %u, largest %u, pool peak %u outside %u\n",
                  frames ? busyUs / frames : 0, worstUs, dropped, heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), pool->peak, pool->outside);
}

// MultiNet has to start from nothing after a phrase and after the timeout
static esp_mn_state_t detect(int16_t* pcm) {
    esp_mn_state_t state = mn->detect(model, pcm);
    mnpool_collect(model, heap_caps_get_allocated_size(model));
    if (state == ESP_MN_STATE_DETECTED) {
        esp_mn_results_t* r = mn->get_results(model);
        onPhrase(r->command_id[0], r->prob[0]);
    }
    if (state != ESP_MN_STATE_DETECTING) mn->clean(model);
    return state;
}

static void multiNetTask(void*) {
    static int16_t pcm[FRAME_SAMPLES] __attribute__((aligned(16)));
    uint32_t frames = 0, busy = 0, worst = 0, lastReport = millis(), lastPaused = 0;
    uint32_t heard = 0; // Frames since the last phrase or pause
    bool paused = false;
    mnpool_use(0);
    while (true) {
        size_t got = 0;
        while (got < sizeof(pcm)) got += xStreamBufferReceive(audio, (uint8_t*)pcm + got, sizeof(pcm) - got, portMAX_DELAY);

        if (keywordsPaused()) {
            paused = true;
            lastPaused = millis();
        }
        if (paused) {
            if (millis() - lastPaused < RESUME_MS) continue;
            paused = false;
            mn->clean(model); // Forget the sound from before the pause
            heard = 0;
        }

        checkLoudNoise(pcm, FRAME_SAMPLES);
        memcpy(recent + heard++ % REPEAT_FRAMES * FRAME_SAMPLES, pcm, sizeof(pcm));
        uint32_t t = micros();
        esp_mn_state_t state = detect(pcm);
        t = micros() - t;
        busy += t;
        worst = max(worst, t);
        frames++;

        // The timeout may come in the middle of a phrase, and then MultiNet has forgotten the first half.
        // So it hears the last 2 s again. That takes about 0.8 s, while the new sound waits in the stream buffer
        if (state == ESP_MN_STATE_TIMEOUT) {
            for (uint32_t i = heard - min(heard, REPEAT_FRAMES); i < heard && !keywordsPaused(); i++) {
                memcpy(pcm, recent + i % REPEAT_FRAMES * FRAME_SAMPLES, sizeof(pcm));
                state = detect(pcm);
                if (state == ESP_MN_STATE_DETECTED) break;
            }
        }
        if (state == ESP_MN_STATE_DETECTED) heard = 0; // Never hear the same phrase twice

        if (millis() - lastReport >= REPORT_MS) {
            report(frames, busy, worst);
            frames = busy = worst = 0;
            lastReport = millis();
        }
    }
}

// esp_srmodel_init() crashes on an empty partition, so look at the number of models first
static bool hasModel() {
    const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION);
    uint32_t count = 0;
    return part && esp_partition_read(part, 0, &count, sizeof(count)) == ESP_OK && count > 0 && count < 16;
}

bool multiNetStart() {
    if (!hasModel()) {
        Serial.println("[MN7] No voice model in flash. Run: pio run -t upload_voice_model");
        return false;
    }
    srmodel_list_t* models = esp_srmodel_init(PARTITION);
    char* name = models ? esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH) : NULL;
    if (!name || strncmp(name, "mn7_en", 6) != 0) {
        Serial.printf("[MN7] Wrong voice model in flash: %s\n", name ? name : "none");
        return false;
    }

    mn = esp_mn_handle_from_name(name);
    if (!mnpool_init(0) || !(model = mn->create(name, TIMEOUT_MS))) {
        Serial.println("[MN7] Not enough memory");
        return false;
    }
    esp_mn_commands_alloc(mn, model);
    for (const Phrase& p : PHRASES) esp_mn_commands_phoneme_add(p.id, (char*)p.text, (char*)p.phonemes);
    esp_mn_error_t* errors = esp_mn_commands_update();
    setCutOff(CUT_OFF);

    recent = (int16_t*)heap_caps_malloc(REPEAT_FRAMES * FRAME_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (!recent) return false;

    static StaticStreamBuffer_t control;
    const size_t bytes = 2 * 16000 * 2; // 2 s of audio, because the task falls behind after a timeout
    uint8_t* storage = (uint8_t*)heap_caps_malloc(bytes + 1, MALLOC_CAP_SPIRAM);
    if (!storage) return false;
    audio = xStreamBufferCreateStatic(bytes, 1024, storage, &control);
    Serial.printf("[MN7] %s ready, %d phrases rejected\n", name, errors ? errors->num : 0);
    return xTaskCreatePinnedToCore(multiNetTask, "MultiNet", 8192, NULL, 4, NULL, 0) == pdPASS;
}
