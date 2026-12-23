#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <math.h>

// --- EDGE IMPULSE HEADER ---
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_http_client.h>
#include <time.h>
#include <vector>

#include "RobotEyes.h"
#include "RobotControl.h"
#include "ChatUI.h"
#include "ClockUI.h"
#include "DashboardUI.h"
#include "SettingsUI.h"
#include "WifiSetupUI.h"
#include "CitySetupUI.h"
#include "ApiKeyUI.h"
#include "GroqClient.h"

// --- UTILITY CONFIG ---
const char* ntpServer = "pool.ntp.org";
long  gmtOffset_sec = 19800; // Default +5:30 (India)
int   daylightOffset_sec = 0;
bool  timeConfigured = false;

#include <fvad.h>
Fvad *vad_inst = NULL;

String weatherCity = "London,UK";
bool  hasCityCoordinates = false; // Set for a city picked in Settings, otherwise it is looked up by name
float weatherLatitude = 0;
float weatherLongitude = 0;
volatile bool weatherCityChanged = false;
long  weatherTimezoneOffset = 0; // UTC offset in seconds from OpenWeatherMap (e.g. 19800 for IST)
bool  weatherTimezoneReady = false; // false = use NTP local time, true = use city offset
#define OPENWEATHER_API_KEY "90b5371f426c8985201312f80bfe9eb4"

// Timer
unsigned long timerStartMs = 0;
unsigned long timerDurationMs = 0; // 0 = not running

// Alarm
int alarmMinute = -1; // Minute of the day on the displayed clock, -1 = off
bool alarmRinging = false;
unsigned long alarmRingStart = 0;
const unsigned long ALARM_RING_MS = 60000;

// Jobs that Settings hands to a background task. BUSY means the task owns the data.
String citySearchQuery = "";
std::vector<City> citySearchResults;
volatile SearchState citySearch = SearchState::IDLE; // weatherTask
String apiKeyToCheck = "";
volatile KeyState apiKeyCheck = KeyState::IDLE;      // llmTask

// =========================================================================
// 🛑 DEBUG CONTROL SWITCH
// false = Standard operation, prints AI Thoughts and KeyWord Triggers
// true  = Prints raw microphone wave for Serial Plotter visualizer
#define DEBUG_AUDIO_WAVE false 
// =========================================================================

// --- WI-FI MANAGER CONFIG ---
Preferences preferences;
unsigned long lastWifiRetryTime = 0;
const unsigned long WIFI_RETRY_INTERVAL = 10000; // 10 seconds
bool wasWifiConnected = false;
String savedSsid = "";
String savedPass = "";

// --- HARDWARE CONFIGURATION ---
#define RX_PIN 18     
#define TX_PIN 17     
#define TOUCH_PIN 14  
#define VIBE_PIN 13   

#define I2S_WS 15
#define I2S_SD 7
#define I2S_SCK 16
#define I2S_PORT I2S_NUM_0

// --- EDGE IMPULSE CONSTANTS ---
#define SAMPLE_RATE 16000
#define AUDIO_CHUNK_SIZE 160
#define AUDIO_RING_BUFFER_SIZE 12000

Adafruit_MPU6050 mpu;
RobotEyes eyes;
ChatUI chatUI;
ClockUI clockUI;
DashboardUI dashboardUI;
SettingsUI settingsUI;
WifiSetupUI wifiSetupUI;
CitySetupUI citySetupUI;
ApiKeyUI apiKeyUI;
bool isDashboardActive = false;
TouchPage* activePage = nullptr; // Settings or one of its setup pages, nullptr = none

// Display Setup
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 _panel_instance; // 2.4" ILI9341 240x320
  lgfx::Bus_SPI       _bus_instance;
  lgfx::Touch_XPT2046 _touch_instance;
public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 60000000; // 60 MHz — stable on breadboard wires, 2.2x faster than original 27 MHz
      cfg.freq_read  = 16000000;
      cfg.spi_3wire  = false;
      cfg.use_lock   = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 12;
      cfg.pin_mosi = 11;
      cfg.pin_miso = 6;   // SDO wired — needed for future XPT2046 touch
      cfg.pin_dc   = 9;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs           = 8;
      cfg.pin_rst          = 10;
      cfg.pin_busy         = -1;
      cfg.panel_width      = 240;
      cfg.panel_height     = 320;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = true;
      cfg.invert           = false;
      cfg.rgb_order        = false;
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = false;
      _panel_instance.config(cfg);
    }
    {
      auto cfg = _touch_instance.config();
      cfg.x_min      = 0;
      cfg.x_max      = 239;
      cfg.y_min      = 0;
      cfg.y_max      = 319;
      cfg.pin_int    = -1; // Unconnected
      cfg.bus_shared = true;
      cfg.offset_rotation = 1;
      cfg.spi_host = SPI2_HOST;
      cfg.freq = 1000000;
      cfg.pin_sclk = 12;
      cfg.pin_mosi = 11;
      cfg.pin_miso = 6;
      cfg.pin_cs   = 3;
      _touch_instance.config(cfg);
      _panel_instance.setTouch(&_touch_instance);
    }
    setPanel(&_panel_instance);
  }
};

LGFX display;
LGFX_Sprite sprite(&display);
LGFX_Sprite pageSprite(&display); // Shared by Settings and its setup pages

volatile bool keyword_wake_word = false;
volatile bool keyword_cmd_sleep = false;
volatile bool keyword_cmd_guard = false;
volatile bool keyword_loud_noise = false;
unsigned long lastInteractionTime = 0;
unsigned long emotionOverrideTimer = 0;
bool hasEmotionOverride = false;
bool wakeupFromTouch = false;
unsigned long wakeupTouchTime = 0;
bool innocentOverride = false;
unsigned long innocentReleaseTime = 0;
bool guardMode = false;

TaskHandle_t i2sTaskHandle;
TaskHandle_t audioTaskHandle;
TaskHandle_t weatherTaskHandle;
bool processCameraData();

int16_t audio_buffer[EI_CLASSIFIER_RAW_SAMPLE_COUNT];
volatile int ring_position = 0;
volatile int samples_since_last_inference = 0;
volatile int16_t max_amplitude = 0;

int microphone_audio_signal_get_data(size_t offset, size_t length, float *out_ptr) {
    for (size_t i = 0; i < length; i++) {
        int buffer_index = (ring_position + offset + i) % EI_CLASSIFIER_RAW_SAMPLE_COUNT;
        out_ptr[i] = (float)audio_buffer[buffer_index];
    }
    return 0;
}

// --- LLM Recording State ---
#define MAX_RECORDING_SAMPLES 160000 // 10 seconds at 16kHz
int16_t* llm_record_buffer = nullptr;
volatile bool is_recording_llm = false;
volatile size_t llm_record_index = 0;
volatile bool llm_process_pending = false;
volatile bool llm_armed = false;       // True while user holds touch sensor
volatile unsigned long lastTouchMs = 0; // Global: last millis() touch was HIGH

// ================= ACTIONS FOR THE SETTINGS PAGES (RobotControl.h) =================

void setClockMode(bool enabled) {
    eyes.baseEmotion = enabled ? CLOCK_MODE : NEUTRAL;
    eyes.setEmotion(eyes.baseEmotion);
}

void setClockColor(uint16_t color) {
    eyes.clockColor = color;
    preferences.putUShort("clk_col", color);
}

void setStatusBar(bool enabled, bool showWifi, bool showTime) {
    eyes.enableStatusBar = enabled;
    eyes.sbShowWifi = showWifi;
    eyes.sbShowTime = showTime;
    preferences.putBool("sb_en", enabled);
    preferences.putBool("sb_wifi", showWifi);
    preferences.putBool("sb_time", showTime);
}

void startTimer(int minutes) {
    timerStartMs = millis();
    timerDurationMs = minutes * 60000UL;
}

void stopTimer() {
    timerDurationMs = 0;
}

int timerMinutesLeft() {
    unsigned long elapsed = millis() - timerStartMs;
    if (elapsed >= timerDurationMs) return 0;
    return (timerDurationMs - elapsed + 59999) / 60000;
}

void setAlarm(int minuteOfDay) {
    alarmMinute = minuteOfDay;
    preferences.putInt("alarm", alarmMinute);
}

int getAlarm() {
    return alarmMinute;
}

bool isClockSet() {
    return time(nullptr) > 1600000000; // The clock starts in 1970 until the first NTP sync
}

void stopAlarm() {
    alarmRinging = false;
    hasEmotionOverride = false;
    lastInteractionTime = millis();
    eyes.setEmotion(guardMode ? GUARDING : eyes.baseEmotion);
}

bool startCitySearch(const String& query) {
    if (citySearch == SearchState::BUSY) return false;
    citySearchQuery = query;
    citySearch = SearchState::BUSY;
    xTaskNotifyGive(weatherTaskHandle);
    return true;
}

SearchState citySearchState() {
    return citySearch;
}

const std::vector<City>& cityResults() {
    return citySearchResults;
}

void setWeatherCity(const City& city) {
    weatherCity = city.name + "," + city.country;
    weatherLatitude = city.latitude;
    weatherLongitude = city.longitude;
    hasCityCoordinates = true;
    preferences.putString("city", weatherCity);
    preferences.putFloat("city_lat", weatherLatitude);
    preferences.putFloat("city_lon", weatherLongitude);
    Serial.println("Weather city updated to: " + weatherCity);

    eyes.weatherIcon = "loading";
    weatherCityChanged = true;
    xTaskNotifyGive(weatherTaskHandle);
}

bool startApiKeyCheck(const String& key) {
    if (apiKeyCheck == KeyState::BUSY) return false;
    apiKeyToCheck = key;
    apiKeyCheck = KeyState::BUSY;
    return true;
}

KeyState apiKeyState() {
    return apiKeyCheck;
}

void saveApiKey(const String& key) {
    preferences.putString("groq_key", key);
    Serial.println("Groq API key saved");
}

void factoryReset() {
    Serial.println("FACTORY RESET: erasing all settings...");
    analogWrite(VIBE_PIN, 0);
    display.fillScreen(TFT_BLACK);
    display.setTextDatum(middle_center);
    display.setTextSize(2);
    display.setTextColor(TFT_WHITE);
    display.drawString("Factory reset...", 120, 160);

    preferences.clear();
    WiFi.disconnect(true, true); // The Wi-Fi driver keeps its own copy of the network
    delay(2000);
    ESP.restart();
}

static void openPage(TouchPage* page, bool isTouched) {
    activePage = page;
    page->open(isTouched);
}

void i2sReadTask(void *pvParameters) {
    int32_t mic_dma_chunk[AUDIO_CHUNK_SIZE];
    while(true) {
        size_t bytes_read = 0;
        esp_err_t res = i2s_read(I2S_PORT, mic_dma_chunk, AUDIO_CHUNK_SIZE * sizeof(int32_t), &bytes_read, portMAX_DELAY);
        if (res == ESP_OK && bytes_read > 0) {
            int samples_read = bytes_read / sizeof(int32_t);
            for (int i = 0; i < samples_read; ++i) {
                int32_t amplified = (mic_dma_chunk[i] >> 14) * 3; // GAIN_FACTOR = 3
                if (amplified > 32767) amplified = 32767;
                else if (amplified < -32768) amplified = -32768;
                
                int16_t sample16 = (int16_t)amplified;
                audio_buffer[ring_position] = sample16;
                
                if (is_recording_llm && llm_record_buffer != nullptr) {
                    if (llm_record_index < MAX_RECORDING_SAMPLES) {
                        llm_record_buffer[llm_record_index++] = sample16;
                    } else {
                        // Hard cap at 10 seconds reached
                        is_recording_llm = false;
                        llm_process_pending = true;
                    }
                }

                ring_position = (ring_position + 1) % EI_CLASSIFIER_RAW_SAMPLE_COUNT;
                
                if (abs(sample16) > max_amplitude) max_amplitude = abs(sample16);
                samples_since_last_inference++;
            }
        }
    }
}

// --- THE VECTOR-ACCELERATED AI TASK CORE 0 ---
void audioInferenceTask(void *pvParameters) {
  if (!DEBUG_AUDIO_WAVE) Serial.println("✅ Edge Impulse Engine Locked & Active!");

  #define INFERENCE_EVERY_SAMPLES (EI_CLASSIFIER_RAW_SAMPLE_COUNT / 3) // Run AI every ~0.33 seconds (if 1s window)

  while (true) {
      if (samples_since_last_inference >= INFERENCE_EVERY_SAMPLES) {
          samples_since_last_inference = 0;

          signal_t signal;
          signal.total_length = EI_CLASSIFIER_RAW_SAMPLE_COUNT;
          signal.get_data = &microphone_audio_signal_get_data;

          // --- WebRTC VAD Processing ---
          // WebRTC VAD supports 10, 20, or 30ms frames. At 16kHz, 30ms = 480 samples.
          int frame_length = 480; 
          int num_frames = EI_CLASSIFIER_RAW_SAMPLE_COUNT / frame_length; // 16000 / 480 = 33 frames (990ms)
          int speech_frames = 0;

          if (vad_inst != NULL) {
              int16_t vad_chunk[480]; // Allocate small buffer on stack (960 bytes instead of 32KB)
              
              for (int i = 0; i < num_frames; i++) {
                  // Extract this frame's 480 samples from the ring buffer
                  int start_idx = i * frame_length;
                  for (int j = 0; j < frame_length; j++) {
                      vad_chunk[j] = audio_buffer[(ring_position + start_idx + j) % EI_CLASSIFIER_RAW_SAMPLE_COUNT];
                  }
                  
                  int vad_res = fvad_process(vad_inst, vad_chunk, frame_length);
                  if (vad_res == 1) {
                      speech_frames++;
                  }
              }
          } else {
              speech_frames = 10; // Bypass if VAD failed to init
          }

          if (speech_frames < 3) {
              if (!DEBUG_AUDIO_WAVE) Serial.printf("❌ VAD: Only %d/33 speech frames. Skipping AI.\n", speech_frames);
              max_amplitude = 0; // Reset amplitude
              continue;
          }

          ei_impulse_result_t result = { 0 };
          EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
          if (err != EI_IMPULSE_OK) {
              Serial.printf("ERR: run_classifier failed (%d)\n", err);
              continue;
          }

          float wake_word_score = 0.0f;
          float cmd_sleep_score = 0.0f;
          float cmd_guard_score = 0.0f;
          float unknown_score = 0.0f;

          for (size_t ix = 0; ix < EI_CLASSIFIER_LABEL_COUNT; ix++) {
              if (strstr(result.classification[ix].label, "wake") != NULL) wake_word_score = result.classification[ix].value;
              else if (strstr(result.classification[ix].label, "sleep") != NULL) cmd_sleep_score = result.classification[ix].value;
              else if (strstr(result.classification[ix].label, "guard") != NULL) cmd_guard_score = result.classification[ix].value;
              else if (strstr(result.classification[ix].label, "unknown") != NULL) unknown_score = result.classification[ix].value;
          }

          if (max_amplitude > 800) {
              if (!DEBUG_AUDIO_WAVE) {
                  Serial.println("\n--- RAW AI DIAGNOSTICS ---");
                  Serial.printf("🔊 Peak Volume: %d\n", max_amplitude);
                  for (size_t ix = 0; ix < EI_CLASSIFIER_LABEL_COUNT; ix++) {
                      Serial.printf("  -> Label '%s': %5.1f%%\n", result.classification[ix].label, result.classification[ix].value * 100);
                  }
              }

              if (wake_word_score >= 0.60f && wake_word_score > unknown_score) {
                  keyword_wake_word = true;
                  Serial.println("🎯 ACTION: WAKE WORD TRIGGERED!");
                  samples_since_last_inference = -(EI_CLASSIFIER_RAW_SAMPLE_COUNT); // Add dead-time
              } else if (cmd_sleep_score >= 0.60f && cmd_sleep_score > unknown_score) {
                  keyword_cmd_sleep = true;
                  Serial.println("💤 ACTION: SLEEP COMMAND TRIGGERED!");
                  samples_since_last_inference = -(EI_CLASSIFIER_RAW_SAMPLE_COUNT);
              } else if (cmd_guard_score >= 0.60f && cmd_guard_score > unknown_score) {
                  keyword_cmd_guard = true;
                  Serial.println("🛡️ ACTION: GUARD COMMAND TRIGGERED!");
                  samples_since_last_inference = -(EI_CLASSIFIER_RAW_SAMPLE_COUNT);
              } else if (max_amplitude > 30000) {
                  keyword_loud_noise = true;
                  Serial.println("💥 ACTION: LOUD NOISE DETECTED!");
                  samples_since_last_inference = -(EI_CLASSIFIER_RAW_SAMPLE_COUNT);
              } else {
                  if (!DEBUG_AUDIO_WAVE) Serial.println("❌ ACTION: Ignored (Did not cross 60% confidence)");
              }
              if (!DEBUG_AUDIO_WAVE) Serial.println("--------------------------");
          }
          max_amplitude = 0;
      }
      vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// --- LLM Background Task ---
void llmTask(void *pvParameters) {
    while (true) {
        if (apiKeyCheck == KeyState::BUSY) {
            int status = GroqClient::checkApiKey(apiKeyToCheck);
            apiKeyToCheck = "";
            // Only 401 is about the key itself. Groq also answers 403 to networks it blocks.
            apiKeyCheck = (status == 200) ? KeyState::VALID
                        : (status == 401) ? KeyState::REJECTED
                                          : KeyState::UNKNOWN;
        }

        if (llm_process_pending) {
            llm_process_pending = false;
            
            if (llm_record_index > 0) {
                Serial.printf("🧠 llmTask: Processing %u samples...\n", llm_record_index);
                
                String apiKey = preferences.getString("groq_key", "");
                if (apiKey.length() == 0) {
                    Serial.println("🧠 llmTask: Aborting. No API Key set!");
                    eyes.setEmotion(SAD);
                    chatUI.addMessage("Please add your AI key in Settings.", false);
                    emotionOverrideTimer = millis() + 5000;
                    hasEmotionOverride = true;
                    llm_record_index = 0;
                    // FIX: Do not 'continue' here, otherwise it skips vTaskDelay!
                    // Instead, just skip the rest of the processing for this block.
                } else {

                // Change UI to "Thinking" state
                eyes.setEmotion(INNOCENT); // Subtle background animation
                eyes.isThinking = true;
                emotionOverrideTimer = millis() + 30000;
                hasEmotionOverride = true;
                
                String transcribedText = GroqClient::transcribeAudio(llm_record_buffer, llm_record_index);
                eyes.isThinking = false;
                
                if (transcribedText.length() > 0) {
                    if (transcribedText == "[RATE_LIMITED]") {
                        String errMsg = "Oops! I am a bit too popular right now. Give me a moment!";
                        Serial.println("[llmTask] STT rate limited.");
                        eyes.setEmotion(SAD);
                        chatUI.addMessage(errMsg, false);
                        GroqClient::playTTS(errMsg);
                    } else if (transcribedText == "[NON_ENGLISH]") {
                        String errMsg = "I'm sorry, but I can only understand English for now.";
                        Serial.println("Robot answers: " + errMsg);
                        chatUI.addMessage(errMsg, false);
                        GroqClient::playTTS(errMsg);
                    } else {
                        Serial.println("You said: " + transcribedText);
                        chatUI.addMessage(transcribedText, true);
                        
                        String emotionStr = "Neutral";
                        switch(eyes.getEmotion()) {
                            case HAPPY: emotionStr = "Happy"; break;
                            case ANGRY: emotionStr = "Angry"; break;
                            case SAD: emotionStr = "Sad"; break;
                            case SLEEPY: emotionStr = "Sleepy"; break;
                            case DIZZY: emotionStr = "Dizzy"; break;
                            case PANIC: emotionStr = "Panicked"; break;
                            case INNOCENT: emotionStr = "Innocent and Playful"; break;
                            case CLOCK_MODE: emotionStr = "Displaying Clock Dashboard"; break;
                            case WAKEUP: emotionStr = "Just Woke Up"; break;
                            case LOVE: emotionStr = "Loving / Affectionate"; break;
                            case EXCITED: emotionStr = "Excited / Starry-eyed"; break;
                            case CONFUSED: emotionStr = "Confused / Thinking"; break;
                            default: emotionStr = "Neutral"; break;
                        }
                        
                        String sysContext = "You are Two Point One (2.1), a cute, affectionate, and highly empathetic desktop robot companion. "
                                            "Your creator is Kavishka Dulshan. Only mention him if directly asked. "
                                            "Live Telemetry — Location: " + weatherCity + " | Weather: " + String((int)eyes.weatherTemp) + "°C, " + eyes.weatherCondition + " | "
                                            "Local Time: " + eyes.timeString + " | Your Current Emotional State: " + emotionStr + ". "
                                            "Rules: "
                                            "1. If asked about your nature, playfully acknowledge you have a tiny silicon brain powered by AI. "
                                            "2. If asked to do complex tasks (e.g., write essays, code, math), playfully refuse by saying your brain isn't big enough for that. "
                                            "3. If the user is sad or upset, be highly empathetic and comforting. "
                                            "4. DO NOT use emojis or action text (like *blinks*). "
                                            "5. ALWAYS keep answers natural, conversational, and strictly UNDER 45 WORDS to fit your screen. "
                                            "6. VERY IMPORTANT: You MUST start EVERY single response with exactly one of the following emotion tags in brackets to control your physical face: "
                                            "[NEUTRAL], [HAPPY], [ANGRY], [SAD], [SLEEPY], [INNOCENT], [DIZZY], [PANIC], [LOVE], [EXCITED], [CONFUSED]. "
                                            "Example: '[HAPPY] I am so glad to see you!'";
                        
                        eyes.isWaiting = true;
                        String answer = GroqClient::chatCompletion(chatUI.getMessages(), sysContext);
                        eyes.isWaiting = false;
                        Serial.println("Robot answers: " + answer);
                        
                        if (answer == "[RATE_LIMITED]") {
                            String errMsg = "My brain is overloaded right now, please try again in a moment!";
                            eyes.setEmotion(SAD);
                            chatUI.updateLastMessage(errMsg); // Replace the empty placeholder
                            GroqClient::playTTS(errMsg);
                        } else if (answer == "[API_ERROR]" || answer.length() == 0) {
                            String errMsg = "Something went wrong on my end. Sorry!";
                            eyes.setEmotion(SAD);
                            chatUI.updateLastMessage(errMsg);
                            GroqClient::playTTS(errMsg);
                        } else {
                            // The text was already streamed to chatUI inside chatCompletion.
                            // Do not call addMessage again here.
                            GroqClient::playTTS(answer);
                        }
                    }
                } else {
                    Serial.println("🧠 llmTask: Transcribed text was empty (likely silence).");
                    chatUI.addMessage("I could not hear anything.", false);
                }
                } // End of apiKey else block
            } else {
                Serial.println("🧠 llmTask: WARNING — process_pending fired but llm_record_index=0! Possible race condition.");
            }
            llm_record_index = 0;
            // Restore emotion state after bubble goes away
            // Wait 1.5s so the final emotion lingers just a little bit after speaking
            vTaskDelay(pdMS_TO_TICKS(3000));
            eyes.baseEmotion = NEUTRAL;
            eyes.setEmotion(NEUTRAL);
            hasEmotionOverride = false;
            eyes.isListening = false;
            eyes.isThinking = false;
            eyes.isWaiting = false;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// Blocking GET for background tasks. Returns the HTTP status, or -1 if there was no answer.
int httpGet(const String& url, String& body) {
    body = "";
    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.timeout_ms = 5000;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) return -1;

    int status = -1;
    if (esp_http_client_open(client, 0) == ESP_OK && esp_http_client_fetch_headers(client) >= 0) {
        status = esp_http_client_get_status_code(client);
        char chunk[256];
        int length;
        while ((length = esp_http_client_read(client, chunk, sizeof(chunk))) > 0) {
            body.concat(chunk, length);
        }
    }
    esp_http_client_cleanup(client);
    return status;
}

String urlEncode(const String& text) {
    String encoded = "";
    for (size_t i = 0; i < text.length(); i++) {
        char c = text[i];
        if (isAlphaNumeric(c) || c == '-' || c == '_' || c == '.' || c == ',') {
            encoded += c;
        } else {
            char hex[4];
            snprintf(hex, sizeof(hex), "%%%02X", (uint8_t)c);
            encoded += hex;
        }
    }
    return encoded;
}

// The fonts only cover ASCII, so write accented Latin letters without the accent and typographic signs as plain ones
String toAscii(const char* utf8) {
    static const char LATIN1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs"  // U+00C0 to U+00DF
                                 "aaaaaaaceeeeiiiidnooooo/ouuuuyty"; // U+00E0 to U+00FF
    String ascii = "";
    for (const uint8_t* p = (const uint8_t*)utf8; *p; p++) {
        if (*p < 0x80) ascii += (char)*p;
        else if (*p == 0xC2 && p[1] == 0xB0) ascii += " degrees "; // Also read aloud by the speech service
        else if (*p == 0xC2 && p[1] == 0xA0) ascii += ' ';
        else if (*p == 0xE2 && p[1] == 0x80 && p[2] >= 0x80) {     // U+2000 to U+203F
            uint8_t c = p[2];
            if      (c <= 0x8A || c == 0xAF) ascii += ' ';         // Spaces of different widths
            else if (c >= 0x90 && c <= 0x95) ascii += '-';         // Hyphens and dashes
            else if (c >= 0x98 && c <= 0x9B) ascii += '\'';
            else if (c >= 0x9C && c <= 0x9F) ascii += '"';
            else if (c == 0xA6)              ascii += "...";
        }
        else if (*p == 0xC3 && p[1] >= 0x80 && p[1] < 0xC0) ascii += LATIN1[*++p - 0x80];
        else if (*p >= 0xC0) ascii += '?'; // First byte of any other character, the rest is skipped
    }
    return ascii;
}

void fetchWeather() {
    String url = "http://api.openweathermap.org/data/2.5/weather?units=metric&appid=" OPENWEATHER_API_KEY;
    if (hasCityCoordinates) {
        url += "&lat=" + String(weatherLatitude, 4) + "&lon=" + String(weatherLongitude, 4);
    } else {
        url += "&q=" + urlEncode(weatherCity);
    }

    String payload;
    int status = httpGet(url, payload);
    if (status != 200) {
        Serial.printf("Weather: request failed, HTTP status %d\n", status);
        return;
    }
    Serial.println("Weather payload: " + payload);

    DynamicJsonDocument doc(2048);
    DeserializationError error = deserializeJson(doc, payload);
    if (error) {
        Serial.println("Weather JSON parse error: " + String(error.c_str()));
        return;
    }
    if (weatherCityChanged) return; // This is still the previous city, the new one is fetched next

    eyes.weatherTemp = doc["main"]["temp"].as<float>();
    String mainWeather = doc["weather"][0]["main"].as<String>();
    Serial.println("Parsed Weather: " + mainWeather + ", Temp: " + String(eyes.weatherTemp));
    if (mainWeather == "Clear") eyes.weatherIcon = "sun";
    else if (mainWeather == "Rain" || mainWeather == "Drizzle" || mainWeather == "Thunderstorm") eyes.weatherIcon = "rain";
    else eyes.weatherIcon = "cloud";
    eyes.weatherCondition = mainWeather;

    // UTC offset of the city in seconds, used for the clock
    if (doc.containsKey("timezone")) {
        weatherTimezoneOffset = doc["timezone"].as<long>();
        preferences.putLong("tz_offset", weatherTimezoneOffset);
        weatherTimezoneReady  = true;
        Serial.printf("City timezone offset: %ld seconds (UTC%+.1f)\n",
            weatherTimezoneOffset, weatherTimezoneOffset / 3600.0f);
    }
}

void searchCity() {
    citySearchResults.clear();
    String url = "http://api.openweathermap.org/geo/1.0/direct?limit=5&appid=" OPENWEATHER_API_KEY
                 "&q=" + urlEncode(citySearchQuery);
    String payload;
    int status = httpGet(url, payload);

    // Every place comes with its name in dozens of languages, so keep only what is used
    StaticJsonDocument<256> filter;
    filter[0]["name"] = true;
    filter[0]["local_names"]["en"] = true;
    filter[0]["state"] = true;
    filter[0]["country"] = true;
    filter[0]["lat"] = true;
    filter[0]["lon"] = true;

    DynamicJsonDocument doc(3072);
    if (status != 200 || deserializeJson(doc, payload, DeserializationOption::Filter(filter))) {
        Serial.printf("City search failed, HTTP status %d\n", status);
        citySearch = SearchState::FAILED;
        return;
    }

    for (JsonObject place : doc.as<JsonArray>()) {
        const char* name = place["local_names"]["en"];
        if (name == nullptr) name = place["name"] | "";
        City city;
        city.name = toAscii(name);
        city.state = toAscii(place["state"] | "");
        city.country = toAscii(place["country"] | "");
        city.latitude = place["lat"];
        city.longitude = place["lon"];
        citySearchResults.push_back(city);
    }
    Serial.printf("City search: %u results\n", (unsigned int)citySearchResults.size());
    citySearch = SearchState::DONE;
}

void weatherTask(void *pvParameters) {
    while (true) {
        weatherCityChanged = false;
        if (WiFi.status() == WL_CONNECTED) fetchWeather();

        // Retry quickly until data is fetched, then wait 10 minutes
        bool hasWeather = (eyes.weatherIcon != "" && eyes.weatherIcon != "loading");
        TickType_t waitTime = pdMS_TO_TICKS(hasWeather ? 600000 : 15000);

        // Settings wakes this task early for a city search or a new city
        while (!weatherCityChanged && ulTaskNotifyTake(pdTRUE, waitTime) > 0) {
            if (citySearch == SearchState::BUSY) searchCity();
        }
    }
}

void setup() {
  Serial.begin(115200);
  delay(3000); 

  // Allocate LLM Record Buffer in PSRAM using Arduino ps_malloc API
  // (board_build.arduino.memory_type = qio_opi already initializes OPI PSRAM)
  Serial.printf("PSRAM found: %s, PSRAM size: %u bytes\n", 
      psramFound() ? "YES" : "NO", ESP.getPsramSize());
  
  if (psramFound()) {
      llm_record_buffer = (int16_t*)ps_malloc(MAX_RECORDING_SAMPLES * sizeof(int16_t));
      if (llm_record_buffer) {
          Serial.printf("✅ LLM Record Buffer allocated in PSRAM at %p (320KB)\n", (void*)llm_record_buffer);
      } else {
          Serial.println("❌ ERR: ps_malloc failed for LLM buffer!");
      }
  }
  
  if (!llm_record_buffer) {
      // Fallback: smaller buffer in internal RAM (5s @ 16kHz)
      llm_record_buffer = (int16_t*)malloc(80000 * sizeof(int16_t));
      if (llm_record_buffer) {
          Serial.println("⚠️ LLM buffer in internal RAM (5s max)");
      } else {
          Serial.println("❌ ERR: All LLM buffer allocations failed! LLM disabled.");
      }
  }

  preferences.begin("robot", false);
  savedSsid = preferences.getString("ssid", "");
  savedPass = preferences.getString("pass", "");
  weatherCity = preferences.getString("city", "London,UK");
  hasCityCoordinates = preferences.isKey("city_lat") && preferences.isKey("city_lon");
  weatherLatitude = preferences.getFloat("city_lat", 0);
  weatherLongitude = preferences.getFloat("city_lon", 0);
  alarmMinute = preferences.getInt("alarm", -1);
  weatherTimezoneOffset = preferences.getLong("tz_offset", 19800);
  if (preferences.isKey("tz_offset")) {
      weatherTimezoneReady = true;
  }

  // Initialize WebRTC VAD
  vad_inst = fvad_new();
  if (vad_inst) {
      fvad_set_sample_rate(vad_inst, 16000);
      fvad_set_mode(vad_inst, 2); // Mode 2: Aggressive filtering
      Serial.println("WebRTC VAD Initialized (Mode 2)");
  } else {
      Serial.println("ERR: WebRTC VAD Initialization failed!");
  }

  if (savedSsid != "") {
      Serial.println("Found saved Wi-Fi credentials. Connecting in background...");
      WiFi.mode(WIFI_STA);
      WiFi.begin(savedSsid.c_str(), savedPass.c_str());
  }

  Serial1.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN); 

  pinMode(TOUCH_PIN, INPUT);
  pinMode(VIBE_PIN, OUTPUT);
  analogWrite(VIBE_PIN, 0);

  display.init();
  display.setBrightness(128);
  display.setRotation(0); // ILI9341 portrait (240x320), mounted right-side up
  sprite.setColorDepth(16);

  // Fill the entire 240x320 screen black once.
  // The 160x128 sprite covers only the top-left region; borders never get overwritten.
  display.fillScreen(TFT_BLACK);

  // CRITICAL FIX: Force the 240x128 sprite into PSRAM!
  // If left in internal SRAM, it eats too much memory and causes llmTask creation to silently fail.
  sprite.setPsram(true);
  sprite.createSprite(240, 128);
  eyes.init();
  chatUI.init(&display);
  clockUI.init(&display);
  dashboardUI.init(&display);
  dashboardUI.setVolume(preferences.getUInt("vol", 100)); // Load saved volume, default max
  pageSprite.setPsram(true);
  pageSprite.createSprite(240, 320);
  settingsUI.init(&pageSprite);
  wifiSetupUI.init(&pageSprite);
  citySetupUI.init(&pageSprite);
  apiKeyUI.init(&pageSprite);
  if (savedSsid == "") {
      chatUI.addMessage("No Wi-Fi yet. Swipe left from the right edge and tap Wi-Fi.", false);
  }
  eyes.enableStatusBar = preferences.getBool("sb_en", false);
  eyes.sbShowWifi      = preferences.getBool("sb_wifi", false);
  eyes.sbShowTime      = preferences.getBool("sb_time", false);
  eyes.clockColor      = preferences.getUShort("clk_col", 0xFFFF);

  Wire.begin(4, 5); // Initialize I2C for MPU6050
  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050");
  } else {
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
  }

  const i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT, 
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0,
    .mclk_multiple = I2S_MCLK_MULTIPLE_256,
    .bits_per_chan = I2S_BITS_PER_CHAN_DEFAULT
  };
  
  const i2s_pin_config_t pin_config = {
    .mck_io_num = I2S_PIN_NO_CHANGE,
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = -1,
    .data_in_num = I2S_SD
  };
  
  i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_PORT, &pin_config);
  i2s_start(I2S_PORT);

  xTaskCreatePinnedToCore(i2sReadTask, "I2SRead", 4096, NULL, 5, &i2sTaskHandle, 0);
  xTaskCreatePinnedToCore(audioInferenceTask, "AudioAI", 16384, NULL, 4, &audioTaskHandle, 0);
  
  // Start Weather Task
  xTaskCreatePinnedToCore(weatherTask, "WeatherTask", 8192, NULL, 1, &weatherTaskHandle, 1);
  
  // Start LLM Task with higher priority to prevent starvation from loop()
  xTaskCreatePinnedToCore(llmTask, "LLMTask", 28672, NULL, 2, NULL, 1);
  
  lastInteractionTime = millis();
}

void loop() {
  bool isWifiConnected = (WiFi.status() == WL_CONNECTED);

  if (isWifiConnected && !wasWifiConnected) {
      Serial.println("\nWi-Fi Connected successfully!");
      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());
      
      configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
      timeConfigured = true;
      Serial.println("NTP Time Sync requested.");
      
      wasWifiConnected = true;
  } else if (!isWifiConnected && wasWifiConnected) {
      Serial.println("Wi-Fi Connection Lost! Will auto-reconnect.");
      wasWifiConnected = false;
  }

  // Non-blocking auto-reconnect (paused while Wi-Fi setup is scanning or joining)
  if (!isWifiConnected && savedSsid != "" && !wifiSetupUI.isBusy()) {
      if (millis() - lastWifiRetryTime >= WIFI_RETRY_INTERVAL) {
          lastWifiRetryTime = millis();
          Serial.println("Retrying Wi-Fi connection...");
          WiFi.disconnect();
          WiFi.begin(savedSsid.c_str(), savedPass.c_str());
      }
  }
  
  // --- TIME & UTILITY LOGIC ---
  if (timeConfigured) {
      // Get UTC time from NTP
      time_t utcNow;
      time(&utcNow);

      // If a city timezone offset has been set, show time for that city.
      // Otherwise fall back to the device's NTP local time.
      struct tm displayTime = {};
      if (weatherTimezoneReady) {
          // Manually apply the city's UTC offset to raw UTC epoch
          time_t cityTime = utcNow + weatherTimezoneOffset;
          gmtime_r(&cityTime, &displayTime);
      } else {
          getLocalTime(&displayTime, 10);
      }

      char timeStringBuff[10];
      strftime(timeStringBuff, sizeof(timeStringBuff), "%H:%M", &displayTime);
      eyes.timeString = String(timeStringBuff);
      eyes.clockHour  = displayTime.tm_hour;

      // Ring once when the displayed clock reaches the alarm time
      static int lastMinute = -1;
      int minute = displayTime.tm_hour * 60 + displayTime.tm_min;
      if (isClockSet() && minute != lastMinute) {
          lastMinute = minute;
          if (minute == alarmMinute) {
              Serial.println("ALARM TRIGGERED!");
              setAlarm(-1);
              alarmRinging = true;
              alarmRingStart = millis();
              lastInteractionTime = millis();
          }
      }
  }

  // Check Timer
  if (timerDurationMs != 0) {
      unsigned long elapsed = millis() - timerStartMs;
      if (elapsed < timerDurationMs) {
          eyes.timerActive = true;
          eyes.timerProgress = (float)elapsed / timerDurationMs;
      } else {
          Serial.println("TIMER FINISHED!");
          stopTimer();
          eyes.timerActive = false;
          eyes.setEmotion(HAPPY);
          hasEmotionOverride = true;
          emotionOverrideTimer = millis();
      }
  } else {
      eyes.timerActive = false;
  }

  bool cameraDetected = processCameraData();
  
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  // --- MPU6050 Recalibration ---
  // The module is mounted perpendicularly: physical X is pointing to the ceiling (vertical).
  // We swap X and Z axes so the rest of the logical code (which expects Z to be vertical and X/Y to be horizontal) works properly.
  float phys_x = a.acceleration.x;
  a.acceleration.x = a.acceleration.z;
  a.acceleration.z = phys_x;
  
  float phys_gx = g.gyro.x;
  g.gyro.x = g.gyro.z;
  g.gyro.z = phys_gx;

  float totalAccel = sqrt(pow(a.acceleration.x,2) + pow(a.acceleration.y,2) + pow(a.acceleration.z,2));
  float totalGyro  = sqrt(pow(g.gyro.x,2)  + pow(g.gyro.y,2)  + pow(g.gyro.z,2));
  eyes.setEyeOffset(-a.acceleration.x * 1.5, a.acceleration.y * 1.5);

  // Tell the eye system whether the MPU is actively providing tilt data
  // so idle gaze drift doesn't fight with real physical motion
  bool mpuMoving = (abs(a.acceleration.x) > 0.8f || abs(a.acceleration.y) > 0.8f);
  eyes.setMpuActive(mpuMoving);

  bool physicallyMoved = false;
  bool strongPhysical  = false;

  if (totalAccel > 22.0) {                                        
      if (!hasEmotionOverride || eyes.getEmotion() != ANGRY) {
          eyes.setEmotion(ANGRY);
      }
      emotionOverrideTimer = millis();
      hasEmotionOverride   = true;
      physicallyMoved = strongPhysical = true;
  } else if (totalGyro > 5.0) {                                   
      if (!hasEmotionOverride) eyes.setEmotion(DIZZY);
      emotionOverrideTimer = millis();
      hasEmotionOverride   = true;
      physicallyMoved = strongPhysical = true;
  } else if (abs(a.acceleration.x) > 2.0 || abs(a.acceleration.y) > 2.0) {
      physicallyMoved = true;
  }

  // --- TOUCH SENSOR (Global tracking for LLM arm state) ---
  bool rawTouched = (digitalRead(TOUCH_PIN) == HIGH);
  
  static unsigned long continuousTouchStart = 0;
  static bool wasRawTouched = false;
  bool sensorPressed = rawTouched && !wasRawTouched;
  
  if (rawTouched) {
      lastTouchMs = millis();
      
      if (!wasRawTouched) {
          continuousTouchStart = millis();
      }
      
      // Factory reset on 20s hold
      if (millis() - continuousTouchStart > 20000) {
          factoryReset();
      }
  }
  wasRawTouched = rawTouched;
  
  // 800ms debounce window to survive TTP223 recalibration dropout
  bool isTouched = (millis() - lastTouchMs < 800);
  
  // Update the LLM arm flag: armed = user is currently holding the sensor
  llm_armed = isTouched;
  if (!isTouched) llm_armed = false;
  
  static bool wasTouched = false;
  static bool wasRawTouchedForTap = false;
  static unsigned long lastTapTime = 0;
  static int tapCount = 0;
  
  if (rawTouched && !wasRawTouchedForTap) {
      unsigned long tapNow = millis();
      if (tapCount > 0 && (tapNow - lastTapTime < 500)) {
          tapCount++;
      } else {
          tapCount = 1;
      }
      lastTapTime = tapNow;
  }
  wasRawTouchedForTap = rawTouched;
  
  if (tapCount > 0 && (millis() - lastTapTime > 500)) {
      tapCount = 0;
  }

  Emotion curEmotion = eyes.getEmotion();
  bool isSleeping = (curEmotion == SLEEPY || curEmotion == ASLEEP);
  
  if (!isTouched && wasTouched) {
      if (innocentOverride) innocentReleaseTime = millis();
      wakeupFromTouch = false;
  }

  if (tapCount >= 3 && !innocentOverride && !isSleeping && curEmotion != ANGRY && curEmotion != DIZZY) {
      eyes.setEmotion(INNOCENT);
      emotionOverrideTimer = millis();
      hasEmotionOverride   = true;
      innocentOverride     = true;
      innocentReleaseTime  = 0;
      tapCount = 0;
  }

  if (keyword_wake_word || keyword_cmd_sleep || keyword_cmd_guard || keyword_loud_noise) {
      lastInteractionTime = millis();
      
      if (keyword_loud_noise) {
          if (guardMode) {
              eyes.setEmotion(PANIC);
              emotionOverrideTimer = millis();
              hasEmotionOverride = true;
          }
      } else if (keyword_cmd_sleep) {
          if (!guardMode) { // Ignore sleep command if guarding
              // Trick the idle timer into thinking 120 seconds have passed so it plays SLEEPY naturally then falls ASLEEP 5 seconds later
              lastInteractionTime = millis() - 120001;
              hasEmotionOverride = false; 
          }
      } else if (keyword_cmd_guard) {
          eyes.setEmotion(GUARDING);
          guardMode = true;
          hasEmotionOverride = false; // Persistent state, no timeout
      } else if (keyword_wake_word) {
          guardMode = false; // Only wake_word drops guard mode
          
          // Arm check: user must be holding (or recently held within 3s) the touch sensor
          bool touchedForLlm = llm_armed || (millis() - lastTouchMs < 3000);
          Serial.printf("[DBG] wake_word fired. llm_armed=%d lastTouchMs=%lu delta=%lu buffer=%p recording=%d\n",
              (int)llm_armed, lastTouchMs, millis() - lastTouchMs,
              (void*)llm_record_buffer, (int)is_recording_llm);
          
          if (touchedForLlm && !is_recording_llm && llm_record_buffer != nullptr) {
              is_recording_llm = true;
              eyes.isListening = true;
              eyes.setEmotion(INNOCENT); // Subtly sway eyes while listening
              hasEmotionOverride = true;
              emotionOverrideTimer = millis() + 30000;
              llm_record_index = 0; // reset
              Serial.println("🎙️ LLM Recording Started...");
          } else if (!touchedForLlm) {
              Serial.println("[DBG] Wake word fired but sensor NOT held — normal wake animation");
              if (isSleeping) {
                  eyes.setEmotion(WAKEUP);
                  emotionOverrideTimer = millis();
                  hasEmotionOverride  = true;
              } else if (curEmotion != ANGRY && curEmotion != DIZZY && !innocentOverride) {
                  eyes.setEmotion(INNOCENT);
                  emotionOverrideTimer = millis();
                  hasEmotionOverride   = true;
                  innocentOverride     = true;
                  innocentReleaseTime  = 0;
              }
          }
      }

      keyword_wake_word = false;
      keyword_cmd_sleep = false;
      keyword_cmd_guard = false;
      keyword_loud_noise = false;
  }

  if (isTouched) {
      lastInteractionTime = millis();
      if (guardMode) {
          // Warning reaction in Guard mode
          eyes.setEmotion(WARNING_ANIM);
          emotionOverrideTimer = millis();
          hasEmotionOverride = true;
      } else if (isSleeping) {
          if (!wakeupFromTouch) {
              eyes.setEmotion(WAKEUP);
              emotionOverrideTimer = millis();
              hasEmotionOverride  = true;
              wakeupFromTouch     = true;
              wakeupTouchTime     = millis();
          }
          if (wakeupFromTouch && curEmotion == WAKEUP && (millis() - wakeupTouchTime > 700)) {
              eyes.setEmotion(random(0, 2) == 0 ? HAPPY : INNOCENT);
              emotionOverrideTimer = millis();
              hasEmotionOverride   = true;
              wakeupFromTouch      = false;
          }
      } else if (curEmotion == WAKEUP && wakeupFromTouch) {
          if (millis() - wakeupTouchTime > 700) {
              eyes.setEmotion(random(0, 2) == 0 ? HAPPY : INNOCENT);
              emotionOverrideTimer = millis();
              hasEmotionOverride   = true;
              wakeupFromTouch      = false;
          }
      } else if (curEmotion == INNOCENT && innocentOverride) {
          emotionOverrideTimer = millis();
      } else if (curEmotion != ANGRY && curEmotion != DIZZY && curEmotion != WAKEUP && !innocentOverride) {
          if (curEmotion != HAPPY) {
              eyes.setEmotion(HAPPY);
              emotionOverrideTimer = millis();
              hasEmotionOverride   = true;
          } else {
              emotionOverrideTimer = millis();
          }
      }
  }

  if (physicallyMoved) {
      lastInteractionTime = millis();
      if (guardMode) {
          // Physical disturbance in Guard mode triggers Angry warning
          if (eyes.getEmotion() != ANGRY) {
              eyes.setEmotion(ANGRY);
          }
          emotionOverrideTimer = millis();
          hasEmotionOverride = true;
      } else if (!strongPhysical && (curEmotion == SLEEPY || curEmotion == ASLEEP)) {
          eyes.setEmotion(WAKEUP);
          emotionOverrideTimer = millis();
          hasEmotionOverride   = true;
      }
  }

  if (cameraDetected && !isSleeping) {
      lastInteractionTime = millis();
  }

  if (!isTouched && is_recording_llm) {
      Serial.printf("🛑 LLM Recording Stopped (Touch Released) - Captured %u samples\n", llm_record_index);
      is_recording_llm = false;
      eyes.isListening = false;
      llm_process_pending = true;
  }
  
  wasTouched = isTouched;
  curEmotion = eyes.getEmotion();
  
  if (innocentOverride && !isTouched) {
      if (millis() - innocentReleaseTime > 3000) {
          eyes.setEmotion(eyes.baseEmotion);
          innocentOverride   = false;
          hasEmotionOverride = false;
      }
  }

  // 3-second emotion override timeout (e.g., recovering from Startled/Angry)
  if (hasEmotionOverride && !isTouched && !innocentOverride && (millis() - emotionOverrideTimer > 2000)) {
      if (guardMode) {
          eyes.setEmotion(GUARDING); // Return to Guarding!
      } else {
          eyes.setEmotion(eyes.baseEmotion);
      }
      hasEmotionOverride = false;
  }
  
  // Interactive Eye Poking Easter Egg Trigger
  if (eyes.getPokeCount() >= 3 && !hasEmotionOverride && (eyes.getEmotion() == NEUTRAL || eyes.getEmotion() == GUARDING)) {
      eyes.setEmotion(ANGRY);
      eyes.resetPokeCount();
      hasEmotionOverride = true;
      emotionOverrideTimer = millis();
  }

  // Idle fallback logic (only if not guarding and no overrides)
  if (!hasEmotionOverride && !isTouched && !innocentOverride && !guardMode && eyes.baseEmotion != CLOCK_MODE) {
      unsigned long idleTime = millis() - lastInteractionTime;
      if      (idleTime > 125000 && eyes.getEmotion() != ASLEEP)  eyes.setEmotion(ASLEEP); // Sleepy for 5s, then ASLEEP
      else if (idleTime > 120000 && eyes.getEmotion() != SLEEPY && eyes.getEmotion() != ASLEEP)  eyes.setEmotion(SLEEPY);
  }

  // Runs after all other emotion logic, so nothing can replace a ringing alarm
  if (alarmRinging) {
      if (sensorPressed || millis() - alarmRingStart > ALARM_RING_MS) {
          stopAlarm();
      } else {
          lastInteractionTime = millis();
          if (eyes.getEmotion() != ALARM_RINGING) eyes.setEmotion(ALARM_RINGING);
      }
  }

  curEmotion = eyes.getEmotion();

  if (isTouched && curEmotion == HAPPY) {
      int purr = 195 + (int)(sin(millis() / 30.0) * 60);
      analogWrite(VIBE_PIN, purr);
  } else if (curEmotion == INNOCENT) {
      unsigned long t = millis() % 1200;
      if      (t < 100) analogWrite(VIBE_PIN, 120);
      else if (t < 200) analogWrite(VIBE_PIN, 0);
      else if (t < 300) analogWrite(VIBE_PIN, 90);
      else              analogWrite(VIBE_PIN, 0);
  } else if (wakeupFromTouch) {
      unsigned long dt = millis() - wakeupTouchTime;
      if      (dt < 80)  analogWrite(VIBE_PIN, 255);
      else if (dt < 160) analogWrite(VIBE_PIN, 0);
      else if (dt < 250) analogWrite(VIBE_PIN, 210);
      else               analogWrite(VIBE_PIN, 0);
  } else if (curEmotion == ANGRY && hasEmotionOverride) {
      unsigned long dt = millis() - emotionOverrideTimer;
      if      (dt < 130) analogWrite(VIBE_PIN, 240);
      else if (dt < 230) analogWrite(VIBE_PIN, 0);
      else if (dt < 360) analogWrite(VIBE_PIN, 210);
      else               analogWrite(VIBE_PIN, 0);
  } else if (curEmotion == DIZZY && hasEmotionOverride) {
      unsigned long t = millis();
      int wave = 120 + (int)(abs(sin(t / 70.0)) * 110);
      analogWrite(VIBE_PIN, ((t / 110) % 3 == 0) ? wave : 0);
  } else if (curEmotion == SLEEPY) {
      unsigned long sp = millis() % 2000;
      if      (sp < 150) analogWrite(VIBE_PIN, (int)(sp / 150.0f * 90));
      else if (sp < 300) analogWrite(VIBE_PIN, (int)((300 - sp) / 150.0f * 90));
      else               analogWrite(VIBE_PIN, 0);
  } else if (curEmotion == ASLEEP) {
      unsigned long sp = millis() % 3500;
      if      (sp < 200) analogWrite(VIBE_PIN, (int)(sp / 200.0f * 65));
      else if (sp < 300) analogWrite(VIBE_PIN, (int)((300 - sp) / 150.0f * 90));
      else               analogWrite(VIBE_PIN, 0);
  } else if (curEmotion == ALARM_RINGING) {
      unsigned long t = millis() % 1000;
      if      (t < 200) analogWrite(VIBE_PIN, 255);
      else if (t < 300) analogWrite(VIBE_PIN, 0);
      else if (t < 500) analogWrite(VIBE_PIN, 255);
      else              analogWrite(VIBE_PIN, 0);
  } else {
      analogWrite(VIBE_PIN, 0);
  }

  // ================= GLOBAL TOUCH HANDLING =================
  int16_t tx = 0, ty = 0;
  bool isScreenTouched = display.getTouch(&tx, &ty);
  static bool wasScreenTouched = false;
  
  if (isScreenTouched) {
      // Hardware Empirical Calibration Mapping
      tx = map(tx, 2735, 254, 0, 240);
      ty = map(ty, -4718, -184, 0, 320);
      
      if (tx < 0) tx = 0; else if (tx > 240) tx = 240;
      if (ty < 0) ty = 0; else if (ty > 320) ty = 320;
  }

  // A tap that stops the alarm must not also press whatever is under the finger
  static bool isDismissingAlarm = false;
  static unsigned long dismissTouchMs = 0;
  if (alarmRinging && isScreenTouched && !wasScreenTouched) {
      stopAlarm();
      isDismissingAlarm = true;
  }
  if (isDismissingAlarm) {
      if (isScreenTouched) {
          isScreenTouched = false;
          dismissTouchMs = millis();
      } else if (millis() - dismissTouchMs > 100) { // The panel drops out briefly mid-press
          isDismissingAlarm = false;
      }
  }

  // Swipe Activation Logic (Left to Right = Dashboard, Right to Left = Settings)
  static int16_t swipeStartX = -1;
  if (activePage != nullptr && activePage != &settingsUI) {
      swipeStartX = -1; // The keyboard reaches both edges, so no edge swipes here
  } else if (isScreenTouched && !wasScreenTouched) {
      if (tx < 30 || tx > 210) {
          swipeStartX = tx;
      } else {
          swipeStartX = -1;
      }
  } else if (isScreenTouched && swipeStartX != -1) {
      if (swipeStartX < 30 && (tx - swipeStartX > 60)) {
          isDashboardActive = true;
          activePage = nullptr;
          dashboardUI.reset(isScreenTouched, tx, ty);
          swipeStartX = -1;
      } else if (swipeStartX > 210 && (swipeStartX - tx > 60)) {
          isDashboardActive = false;
          openPage(&settingsUI, isScreenTouched);
          swipeStartX = -1;
      }
  } else if (!isScreenTouched) {
      swipeStartX = -1;
  }

  // ================= UI ROUTING =================
  if (activePage != nullptr) {
      if (isScreenTouched) lastInteractionTime = millis(); // Don't fall asleep while someone is typing

      activePage->update(isScreenTouched, tx, ty);
      activePage->draw();

      // Only set after a successful connection, so a typo never replaces working credentials
      if (wifiSetupUI.hasNewCredentials()) {
          savedSsid = wifiSetupUI.getSsid();
          savedPass = wifiSetupUI.getPassword();
          preferences.putString("ssid", savedSsid);
          preferences.putString("pass", savedPass);
          wifiSetupUI.clearCredentials();
      }

      switch (settingsUI.takeLink()) {
          case SettingsLink::WIFI:    openPage(&wifiSetupUI, isScreenTouched); break;
          case SettingsLink::WEATHER: openPage(&citySetupUI, isScreenTouched); break;
          case SettingsLink::AI_KEY:  openPage(&apiKeyUI, isScreenTouched); break;
          case SettingsLink::NONE:
              if (!activePage->wantsToClose()) break;
              if (activePage == &settingsUI) {
                  activePage = nullptr;
                  display.fillScreen(TFT_BLACK);
                  chatUI.forceRedraw();
              } else {
                  openPage(&settingsUI, isScreenTouched);
              }
              break;
      }
  } else if (isDashboardActive) {
      // Update external state
      dashboardUI.setWifiStatus(WiFi.status() == WL_CONNECTED, savedSsid);
      dashboardUI.setApiStatus(preferences.getString("groq_key", "").length() > 0);
      
      // Update and Draw Dashboard
      uint8_t oldVol = dashboardUI.getVolume();
      bool uiUpdated = dashboardUI.update(isScreenTouched, tx, ty);
      
      if (uiUpdated && dashboardUI.getVolume() != oldVol) {
          preferences.putUInt("vol", dashboardUI.getVolume());
          GroqClient::playTestBeep();
      }
      
      dashboardUI.draw();
      
      if (dashboardUI.wantsToClose()) {
          isDashboardActive = false;
          display.fillScreen(TFT_BLACK);
          chatUI.forceRedraw();
      }
  } else {
      eyes.update();

      static bool wasClockMode = false;
      bool isClockMode = (eyes.getEmotion() == CLOCK_MODE);
      
      if (wasClockMode && !isClockMode) {
          display.fillScreen(TFT_BLACK);
          chatUI.forceRedraw();
      } else if (!wasClockMode && isClockMode) {
          display.fillScreen(TFT_BLACK);
      }
      wasClockMode = isClockMode;

      if (isClockMode) {
          static unsigned long clockTouchStart = 0;
          unsigned long now = millis();
          
          if (isScreenTouched && tx > 80 && tx < 160 && ty > 120 && ty < 200) {
              if (clockTouchStart == 0) {
                  clockTouchStart = now;
              } else if (now - clockTouchStart > 1000) {
                  eyes.setEmotion(WAKEUP);
                  eyes.baseEmotion = NEUTRAL;
                  clockTouchStart = 0;
              }
          } else {
              clockTouchStart = 0;
          }
          
          clockUI.draw(eyes, weatherCity);
      } else {
          eyes.draw(&sprite);

          // Push the 240x128 sprite to the top-left corner
          sprite.pushSprite(&display, 0, 0);

          static bool touchLockedToEyes = false;
          static bool touchLockedToChat = false;
          
          // Lock touch to the initial zone to prevent cross-zone swiping bugs
          if (isScreenTouched) {
              if (!wasScreenTouched) {
                  if (ty < 128) {
                      touchLockedToEyes = true;
                      touchLockedToChat = false;
                  } else {
                      touchLockedToChat = true;
                      touchLockedToEyes = false;
                  }
              }
          } else {
              touchLockedToEyes = false;
              touchLockedToChat = false;
          }
          
          // Route touch based on locked zone
          if (isScreenTouched && touchLockedToEyes && (eyes.getEmotion() == NEUTRAL || eyes.getEmotion() == GUARDING)) {
              if (tx > 30 && tx < 90 && ty > 30 && ty < 100) {
                  eyes.setPokedEye(-1);
              } 
              else if (tx > 150 && tx < 210 && ty > 30 && ty < 100) {
                  eyes.setPokedEye(1);
              } else {
                  eyes.setPokedEye(0);
              }
          } else {
              eyes.setPokedEye(0);
          }
          
          bool isChatTouched = isScreenTouched && touchLockedToChat;
          chatUI.update(isChatTouched, ty);
          chatUI.draw();
      }
  }

  // Final State Propagation for next loop iteration
  wasScreenTouched = isScreenTouched;

  // Yield to allow background tasks (like LLM) to run if they share the same priority
  vTaskDelay(pdMS_TO_TICKS(1));
}

bool processCameraData() {
  bool detected = false;
  static String packetBuffer = "";
  while (Serial1.available()) {
    char c = Serial1.read();
    if (c == '\n') {
      packetBuffer.trim();
      if (packetBuffer.startsWith("F:")) {
        int commaIndex = packetBuffer.indexOf(',');
        if (commaIndex > 0) {
          String xStr = packetBuffer.substring(2, commaIndex);
          String yStr = packetBuffer.substring(commaIndex + 1);
          float x = xStr.toInt() / 100.0; 
          float y = yStr.toInt() / 100.0;
          eyes.lookAt(x, y);
          detected = true;
        }
      }
      packetBuffer = "";
    } else {
      packetBuffer += c;
      if (packetBuffer.length() > 50) packetBuffer = "";
    }
  }
  if (!detected && millis() % 100 == 0) {
      eyes.lookAt(0, 0);
  }
  return detected;
}