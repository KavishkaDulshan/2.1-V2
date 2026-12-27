#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <math.h>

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
#include "SettingsUI.h"
#include "WifiSetupUI.h"
#include "CitySetupUI.h"
#include "ApiKeyUI.h"
#include "WelcomeUI.h"
#include "GroqClient.h"
#include "RobotVoice.h"
#include "MultiNet.h"
#include "SpeechDetector.h"
#include "nova/Behaviour.h"
#include "nova/NovaUI.h"

// --- UTILITY CONFIG ---
const char* ntpServer = "pool.ntp.org";
long  gmtOffset_sec = 19800; // Default +5:30 (India)
int   daylightOffset_sec = 0;
bool  timeConfigured = false;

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
AlarmRepeat alarmRepeat = AlarmRepeat::ONCE;
bool isSnoozing = false;
unsigned long snoozeStartMs = 0;
const unsigned long SNOOZE_MS = 10 * 60000UL;

// Ringing, for the alarm or a finished timer
volatile bool isRinging = false;
unsigned long ringStart = 0;
const unsigned long RING_MS = 60000;

// Jobs that Settings hands to a background task. BUSY means the task owns the data.
String citySearchQuery = "";
std::vector<City> citySearchResults;
volatile SearchState citySearch = SearchState::IDLE; // weatherTask
String apiKeyToCheck = "";
volatile KeyState apiKeyCheck = KeyState::IDLE;      // llmTask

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

// --- MICROPHONE ---
#define SAMPLE_RATE 16000
#define AUDIO_CHUNK_SIZE 160

Adafruit_MPU6050 mpu;
RobotEyes eyes;
ChatUI chatUI;
ClockUI clockUI;
NovaUI nova;         // The New theme, and how its face reacts
Behaviour behaviour;
Theme theme = Theme::CLASSIC;
Liveliness liveliness = Liveliness::NORMAL;
bool isQuietChosen = false;                     // By hand
QuietNights quietNights = {false, 22 * 60, 7 * 60};
bool isQuietTime = false;                       // The clock is between these times
bool isQuietNight = false;                      // And nobody has switched quiet mode off since
ViewSettings viewSettings;
Weather currentWeather; // Under eyes.mutex. Classic has its own copy in eyes
SettingsUI settingsUI;
WifiSetupUI wifiSetupUI;
SpeechDetector speechDetector;
CitySetupUI citySetupUI;
ApiKeyUI apiKeyUI;
WelcomeUI welcomeUI;
TouchPage* activePage = nullptr; // The menu, the welcome guide or one of the setup pages, nullptr = none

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
LGFX_Sprite pageSprite(&display); // Shared by all pages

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
TaskHandle_t weatherTaskHandle;
bool processCameraData();

// --- LLM Recording State ---
#define MAX_RECORDING_SAMPLES 240000 // 15 seconds at 16kHz
int16_t* llm_record_buffer = nullptr;
volatile bool is_recording_llm = false;
volatile bool isProbing = false;       // Recording because the sensor is held, but nobody has spoken yet
volatile bool hasWakeWord = false;     // The recording contains the wake word, so a question is certain
volatile size_t llm_record_index = 0;
volatile bool llm_process_pending = false;
volatile bool isQuestionStarted = false; // Tells llmTask to start sending. Only beginChat() sets it, so a silent hold sends nothing
volatile bool llm_busy = false;        // From the end of a recording until the answer has been spoken
bool chatActive = false;               // From the wake word until the answer has been shown for a moment. The face belongs to the chat
Emotion emotionBeforeChat = NEUTRAL;
volatile unsigned long chatDoneMs = 0; // When llmTask finished
volatile unsigned long chatLingerMs = 0; // How long to keep showing the result after that
volatile unsigned long lastTouchMs = 0; // Global: last millis() touch was HIGH

// --- Hold and speak ---
// Holding the sensor starts a recording at once. It becomes a chat when the person speaks, otherwise it is dropped:
// a short press was a tap, and a silent one is petting.
const unsigned long PRESS_NOISE_MS = 300;  // Sound of the finger on the robot
const unsigned long WAKE_BUZZ_MS = 500;    // The motor greets when a touch wakes the robot
const unsigned long TAP_RELEASE_MS = 120;
const unsigned long MIN_HOLD_MS = 500;
const unsigned long PROBE_MS = 2000;       // Silent for this long means petting
const unsigned long END_SILENCE_MS = 1200; // A pause this long ends the question
const unsigned long EARLY_SILENCE_MS = 650; // After this much, llmTask already asks for the text. It takes about 0.5 s
const unsigned long NO_QUESTION_MS = 5000; // Nothing said after the wake word, and nobody holds the sensor
unsigned long probeStartMs = 0;
bool wasHeldToRecord = false;              // Then letting go of the sensor ends the recording

bool isChatBusy() {
    return (is_recording_llm && !isProbing) || llm_process_pending || llm_busy;
}

// The robot must not react to its own voice, or to keywords inside a question.
// Someone who holds the sensor may still begin with the wake word, so it stays on until then.
// The check of an AI key needs the same core, and takes much longer next to it
bool keywordsPaused() {
    return (is_recording_llm && hasWakeWord) || llm_process_pending || llm_busy || GroqClient::is_tts_playing || apiKeyCheck == KeyState::BUSY;
}

// ignoreMs: sound at the start that cannot be speech
static void startRecording(unsigned long ignoreMs) {
    is_recording_llm = false;
    llm_record_index = 0;
    hasWakeWord = false;
    wasHeldToRecord = false;
    speechDetector.start(ignoreMs);
    is_recording_llm = true;
}

static void dropRecording() {
    is_recording_llm = false; // In this order, so isChatBusy() stays false
    isProbing = false;
}

// From here on the recording is a question, and the face belongs to the chat
static void beginChat() {
    isProbing = false;
    chatActive = true;
    hasEmotionOverride = false;
    innocentOverride   = false;
    wakeupFromTouch    = false;
    eyes.setEmotion(INNOCENT); // Subtly sway eyes while listening
    eyes.isListening = true;
    isQuestionStarted = true;
}

// --- Vibration motor ---
bool isVibrationEnabled = true;
volatile bool isMotorOn = false; // The microphone hears it

static void setMotor(int power) { // 0-255
    if (!isVibrationEnabled || (isQuiet() && !isRinging)) power = 0;
    isMotorOn = power > 0;
    analogWrite(VIBE_PIN, power);
}

// Ends any temporary face
static void restoreFace() {
    hasEmotionOverride = false;
    eyes.setEmotion(chatActive ? NEUTRAL : guardMode ? GUARDING : eyes.baseEmotion);
}

// ================= ACTIONS FOR THE SCREENS (RobotControl.h) =================

void setVolume(int percent) {
    preferences.putUInt("vol", percent);
    if (!isQuiet()) GroqClient::playTestBeep();
}

int getVolume() {
    return preferences.getUInt("vol", 100);
}

void setVibration(bool enabled) {
    isVibrationEnabled = enabled;
    preferences.putBool("vibe", enabled);
}

bool isVibrationOn() {
    return isVibrationEnabled;
}

void setClockMode(bool enabled) {
    eyes.baseEmotion = enabled ? CLOCK_MODE : NEUTRAL;
    eyes.setEmotion(eyes.baseEmotion);
    preferences.putBool("clk_mode", enabled);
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

int timerSecondsLeft() {
    unsigned long elapsed = millis() - timerStartMs;
    if (elapsed >= timerDurationMs) return 0;
    return (timerDurationMs - elapsed + 999) / 1000;
}

float timerPartLeft() {
    unsigned long elapsed = millis() - timerStartMs;
    if (elapsed >= timerDurationMs) return 0;
    return 1 - (float)elapsed / timerDurationMs;
}

void extendTimer(int minutes) {
    static const unsigned long LONGEST_MS = 180 * 60000UL;
    if (timerDurationMs != 0) timerDurationMs = min(timerDurationMs + minutes * 60000UL, LONGEST_MS);
}

void setAlarm(int minuteOfDay, AlarmRepeat repeat) {
    alarmMinute = minuteOfDay;
    alarmRepeat = repeat;
    preferences.putInt("alarm", alarmMinute);
    preferences.putUChar("alarm_rep", (uint8_t)alarmRepeat);
}

int getAlarm() {
    return alarmMinute;
}

AlarmRepeat getAlarmRepeat() {
    return alarmRepeat;
}

int snoozeMinutesLeft() {
    unsigned long elapsed = millis() - snoozeStartMs;
    if (!isSnoozing || elapsed >= SNOOZE_MS) return 0;
    return (SNOOZE_MS - elapsed + 59999) / 60000;
}

void stopSnooze() {
    isSnoozing = false;
}

bool isClockSet() {
    return time(nullptr) > 1600000000; // The clock starts in 1970 until the first NTP sync
}

bool getClockTime(struct tm* time) {
    if (!timeConfigured || !isClockSet()) return false;
    if (!weatherTimezoneReady) return getLocalTime(time, 10); // No city yet
    time_t cityTime = ::time(nullptr) + weatherTimezoneOffset;
    gmtime_r(&cityTime, time);
    return true;
}

// text: what is ringing, nullptr = the alarm, which shows the time
static void startRinging(const char* text) {
    isRinging = true;
    ringStart = millis();
    eyes.ringText = text;
    chatUI.showRingButtons(text == nullptr); // Only the alarm can snooze
    GroqClient::startRinging();
}

static void stopRinging() {
    isRinging = false;
    lastInteractionTime = millis();
    GroqClient::stopRinging();
    chatUI.hideRingButtons();
    restoreFace();
}

static void snoozeAlarm() {
    stopRinging();
    isSnoozing = true;
    snoozeStartMs = millis();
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
    std::lock_guard<std::recursive_mutex> lock(eyes.mutex);
    weatherCity = city.name + "," + city.country;
    weatherLatitude = city.latitude;
    weatherLongitude = city.longitude;
    hasCityCoordinates = true;
    preferences.putString("city", weatherCity);
    preferences.putFloat("city_lat", weatherLatitude);
    preferences.putFloat("city_lon", weatherLongitude);
    Serial.println("Weather city updated to: " + weatherCity);

    eyes.weatherIcon = "loading";
    currentWeather.isKnown = false;
    weatherCityChanged = true;
    xTaskNotifyGive(weatherTaskHandle);
}

bool hasCity() {
    return preferences.isKey("city");
}

Weather getWeather() {
    std::lock_guard<std::recursive_mutex> lock(eyes.mutex);
    Weather weather = currentWeather;
    weather.city = weatherCity;
    return weather;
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

bool hasApiKey() {
    return preferences.getString("groq_key", "").length() > 0;
}

void finishWelcome() {
    if (preferences.getBool("welcome", true)) preferences.putBool("welcome", false);
}

void restartRobot() {
    ESP.restart();
}

void factoryReset() {
    Serial.println("FACTORY RESET: erasing all settings...");
    setMotor(0);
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

void setTheme(Theme newTheme) {
    theme = newTheme;
    preferences.putUChar("theme", (uint8_t)theme);
}

Theme getTheme() {
    return theme;
}

void setLiveliness(Liveliness newLiveliness) {
    liveliness = newLiveliness;
    preferences.putUChar("lively", (uint8_t)liveliness);
}

Liveliness getLiveliness() {
    return liveliness;
}

void setQuiet(bool enabled) {
    isQuietNight = enabled && isQuietTime; // Then it ends in the morning
    isQuietChosen = enabled && !isQuietTime;
    preferences.putBool("quiet", isQuietChosen);
}

bool isQuiet() {
    return (isQuietChosen || isQuietNight) && theme == Theme::NEW;
}

void setQuietNights(const QuietNights& nights) {
    quietNights = nights;
    preferences.putBool("quiet_nights", nights.isOn);
    preferences.putShort("quiet_from", nights.from);
    preferences.putShort("quiet_to", nights.to);
}

QuietNights getQuietNights() {
    return quietNights;
}

// Quiet mode goes on and off with the clock. In between it can be changed by hand
static void trackQuietNight(int minute) { // Of the day
    const QuietNights& nights = quietNights;
    bool isAfterStart = minute >= nights.from, isBeforeEnd = minute < nights.to;
    bool isTime = nights.isOn && (nights.from <= nights.to ? isAfterStart && isBeforeEnd : isAfterStart || isBeforeEnd);
    if (isTime != isQuietTime) isQuietNight = isTime;
    isQuietTime = isTime;
}

void setViewSettings(const ViewSettings& settings) {
    viewSettings = settings;
    preferences.putUChar("eye_col", settings.eyeColor);
    preferences.putBool("h12", settings.is12Hours);
    preferences.putBool("unit_f", settings.isFahrenheit);
    preferences.putBool("face_time", settings.hasTimeOnFace);
}

const ViewSettings& getViewSettings() {
    return viewSettings;
}

// After a page or the clock. The New theme fills the display itself
static void clearDisplay() {
    if (theme == Theme::CLASSIC) display.fillScreen(TFT_BLACK);
    chatUI.forceRedraw();
}

static void openPage(TouchPage* page, bool isTouched) {
    activePage = page;
    page->setStyle(theme == Theme::NEW ? novaPageStyle() : CLASSIC_STYLE);
    page->open(isTouched);
}

static void closePage() {
    activePage = nullptr;
    clearDisplay();
}

static TouchPage* linkingPage = nullptr; // Comes back when a setup page closes, nullptr = the main view

static void openLink(PageLink link, bool isTouched) {
    if (link == PageLink::WIFI || link == PageLink::WEATHER || link == PageLink::AI_KEY) linkingPage = activePage;
    switch (link) {
        case PageLink::WIFI:    openPage(&wifiSetupUI, isTouched); break;
        case PageLink::WEATHER: openPage(&citySetupUI, isTouched); break;
        case PageLink::AI_KEY:  openPage(&apiKeyUI, isTouched); break;
        case PageLink::WELCOME:
            welcomeUI.restart();
            openPage(&welcomeUI, isTouched);
            break;
        case PageLink::NONE: break;
    }
}

// How much of the answer has been spoken, 0 to 1
static float spokenPart() {
    static bool hasSpoken = false;
    if (!chatActive || !llm_busy || isQuiet()) {
        hasSpoken = false;
        return 1;
    }
    if (GroqClient::is_tts_playing) {
        hasSpoken = true;
        return GroqClient::tts_progress;
    }
    return hasSpoken ? 1 : 0; // Before that, the text is still arriving
}

// Everything on the display in the New theme
static void updateNova(bool isTouched, int16_t x, int16_t y) {
    nova.stage.face.setBrightness(isQuiet() && !isRinging ? 0.4f : 1);
    if (isTouched) {
        lastInteractionTime = millis();
        behaviour.feelContact();
        if (eyes.getEmotion() == ASLEEP) { // As when the sensor is touched
            eyes.setEmotion(WAKEUP);
            emotionOverrideTimer = millis();
            hasEmotionOverride = true;
        }
    }
    if (activePage != nullptr && !isRinging) {
        nova.updateSetup(*activePage, isTouched, x, y);
        return;
    }

    NovaState state;
    state.isTouched = isTouched;
    state.x = x;
    state.y = y;
    state.isChatting = chatActive;
    state.isListening = eyes.isListening;
    state.voiceLevel = eyes.isListening ? speechDetector.voiceLevel() : 0;
    state.spokenPart = spokenPart();
    state.isRinging = isRinging;
    state.ringText = eyes.ringText;
    state.isClockHome = eyes.baseEmotion == CLOCK_MODE;
    state.needsWifi = savedSsid == "";
    nova.update(state);

    eyes.setPokedEye(guardMode ? nova.pokedEye() : 0); // Counts them, too many make a guarding robot angry
    openLink(nova.takeLink(), isTouched);
    if (theme == Theme::CLASSIC) { // Has just been chosen. The way back is on the same page there
        openPage(&settingsUI, isTouched);
        settingsUI.openDisplay();
    }
}

void i2sReadTask(void *pvParameters) {
    int32_t mic_dma_chunk[AUDIO_CHUNK_SIZE];
    int16_t samples[AUDIO_CHUNK_SIZE];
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
                samples[i] = sample16;
                
                if (is_recording_llm && llm_record_buffer != nullptr) {
                    if (llm_record_index < MAX_RECORDING_SAMPLES) {
                        llm_record_buffer[llm_record_index++] = sample16;
                    } else if (!isProbing) {
                        // The buffer is full. In this order, so isChatBusy() stays true
                        llm_process_pending = true;
                        is_recording_llm = false;
                    }
                }
            }
            multiNetFeed(samples, samples_read);
            speechDetector.feed(samples, samples_read, !is_recording_llm && !keywordsPaused() && !isRinging && !isMotorOn);
        }
    }
}

// While the sensor is held the robot records, so "go to sleep" and "guard my desk" arrive as text.
// Returns the keyword flag for a sentence that is nothing but such a command, otherwise nullptr
static volatile bool* findSpokenCommand(const String& text) {
    static const char* const FILLERS[] = {"hey", "two", "point", "one", "2", "1", "please", "now"};
    String words = "", word = "";
    for (size_t i = 0; i <= text.length(); i++) {
        char c = i < text.length() ? text[i] : ' ';
        if (isAlphaNumeric(c)) {
            word += (char)tolower(c);
            continue;
        }
        bool isFiller = word.length() == 0;
        for (const char* filler : FILLERS) if (word == filler) isFiller = true;
        if (!isFiller) words += word + " ";
        word = "";
    }
    if (words == "go to sleep ") return &keyword_cmd_sleep;
    if (words == "guard my desk ") return &keyword_cmd_guard;
    return nullptr;
}

static bool hasWords(const String& text) {
    for (size_t i = 0; i < text.length(); i++) if (isAlphaNumeric(text[i])) return true;
    return false;
}

static void say(const String& text) {
    if (!isQuiet()) GroqClient::playTTS(text);
}

// Only the robot's own voice can speak without Wi-Fi and an AI key
static void sayWithoutInternet(const String& text) {
    chatUI.addMessage(text, false);
    if (isRobotVoiceReady()) say(text);
}

// Sends the question while it is still being spoken, and returns the text once the recording has ended.
// At the first short pause it already asks for the text. If the question ends there, no time was lost by waiting for
// the end of it. If the person goes on speaking, everything is sent again.
// i2sReadTask runs on the same core with a higher priority, so the samples it has counted are always written.
static String transcribeQuestion() {
    static const int MAX_TRIES = 2; // Groq may have closed the old connection, or Wi-Fi was gone for a moment
    static const unsigned long GIVE_UP_MS = 25000; // Longer than any recording
    int failures = 0;
    unsigned long earlySilenceMs = EARLY_SILENCE_MS;
    while (true) {
        unsigned long beganMs = millis();
        size_t sent = 0;
        bool isEarly = false;
        bool isSending = GroqClient::beginTranscription();
        while (isSending) {
            bool hasEnded = !is_recording_llm; // Before looking at the length, or the last piece could get lost
            size_t count = llm_record_index - sent;
            if (count > GroqClient::MAX_AUDIO_PIECE) count = GroqClient::MAX_AUDIO_PIECE;
            if (count == GroqClient::MAX_AUDIO_PIECE || (hasEnded && count > 0)) {
                isSending = GroqClient::sendAudio(llm_record_buffer + sent, count);
                sent += count;
            } else if (hasEnded) {
                break;
            } else if (speechDetector.hasSpeech() && speechDetector.silenceMs() >= earlySilenceMs) {
                isEarly = true;
                break;
            } else {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        }

        unsigned long askedMs = millis();
        String text = isSending ? GroqClient::finishTranscription() : "[API_ERROR]";
        if (text == "[API_ERROR]" && ++failures < MAX_TRIES && millis() - beganMs < GIVE_UP_MS) continue;
        if (!isEarly) return text;

        // Wait for the end of the recording, unless the person goes on speaking
        bool hasEnded, hasGoneOn;
        do {
            hasEnded = !is_recording_llm;
            hasGoneOn = (long)(millis() - speechDetector.silenceMs() - askedMs) > -(long)(EARLY_SILENCE_MS / 2);
            if (!hasEnded && !hasGoneOn) vTaskDelay(pdMS_TO_TICKS(10));
        } while (!hasEnded && !hasGoneOn);
        if (!hasGoneOn) return text;
        earlySilenceMs += 250; // This person makes longer pauses, and Groq limits the number of requests
    }
}

// --- LLM Background Task ---
static String temperatureText(float celsius) {
    bool isFahrenheit = viewSettings.isFahrenheit && theme == Theme::NEW;
    return String((int)(isFahrenheit ? celsius * 1.8f + 32 : celsius)) + (isFahrenheit ? "°F" : "°C");
}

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

        if (isQuestionStarted) {
            isQuestionStarted = false;
            WiFi.setSleep(false); // Power saving delays everything that arrives
            String apiKey = preferences.getString("groq_key", "");
            bool isOnline = WiFi.status() == WL_CONNECTED;
            String transcribedText = "";
            if (apiKey.length() > 0 && isOnline) {
                eyes.isThinking = true; // Shown as soon as eyes.isListening ends
                transcribedText = transcribeQuestion();
                eyes.isThinking = false;
            }
            while (!llm_process_pending) vTaskDelay(pdMS_TO_TICKS(10)); // The recording may still run
            llm_busy = true;
            llm_process_pending = false;
            unsigned long lingerMs = 3000;
            volatile bool* command = nullptr;
            
            if (llm_record_index > 0) {
                Serial.printf("🧠 llmTask: Processing %u samples...\n", llm_record_index);
                
                if (apiKey.length() == 0) {
                    Serial.println("🧠 llmTask: Aborting. No API Key set!");
                    eyes.setEmotion(SAD);
                    sayWithoutInternet("Please add your AI key. It is in the menu.");
                    lingerMs = 5000; // It may not be spoken, so leave time to read it
                    // FIX: Do not 'continue' here, otherwise it skips vTaskDelay!
                    // Instead, just skip the rest of the processing for this block.
                } else if (!isOnline) {
                    eyes.setEmotion(SAD);
                    sayWithoutInternet("I need Wi-Fi to answer, and I am not connected.");
                    lingerMs = 5000;
                } else {

                if (hasWords(transcribedText)) {
                    if (transcribedText == "[API_ERROR]") {
                        String errMsg = "Something went wrong on my end. Sorry!";
                        eyes.setEmotion(SAD);
                        chatUI.addMessage(errMsg, false);
                        say(errMsg);
                    } else if (transcribedText == "[RATE_LIMITED]") {
                        String errMsg = "Oops! I am a bit too popular right now. Give me a moment!";
                        Serial.println("[llmTask] STT rate limited.");
                        eyes.setEmotion(SAD);
                        chatUI.addMessage(errMsg, false);
                        say(errMsg);
                    } else if (transcribedText == "[NON_ENGLISH]") {
                        String errMsg = "I'm sorry, but I can only understand English for now.";
                        Serial.println("Robot answers: " + errMsg);
                        chatUI.addMessage(errMsg, false);
                        say(errMsg);
                    } else if ((command = findSpokenCommand(transcribedText)) != nullptr) {
                        chatUI.addMessage(transcribedText, true);
                    } else {
                        Serial.println("You said: " + transcribedText);
                        chatUI.addMessage(transcribedText, true);
                        
                        String emotionStr = "Neutral";
                        switch(emotionBeforeChat) {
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
                        
                        std::unique_lock<std::recursive_mutex> lock(eyes.mutex); // For the weather and time
                        String sysContext = "You are Two Point One (2.1), a cute, affectionate, and highly empathetic desktop robot companion. "
                                            "Your creator is Kavishka Dulshan. Only mention him if directly asked. "
                                            "Live Telemetry — Location: " + weatherCity + " | Weather: " + temperatureText(eyes.weatherTemp) + ", " + eyes.weatherCondition + " | "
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
                        lock.unlock();
                        
                        eyes.isWaiting = true;
                        String answer = GroqClient::chatCompletion(chatUI.getMessages(), sysContext);
                        eyes.isWaiting = false;
                        Serial.println("Robot answers: " + answer);
                        
                        if (answer == "[RATE_LIMITED]") {
                            String errMsg = "My brain is overloaded right now, please try again in a moment!";
                            eyes.setEmotion(SAD);
                            chatUI.updateLastMessage(errMsg); // Replace the empty placeholder
                            say(errMsg);
                        } else if (answer == "[API_ERROR]" || answer.length() == 0) {
                            String errMsg = "Something went wrong on my end. Sorry!";
                            eyes.setEmotion(SAD);
                            chatUI.updateLastMessage(errMsg);
                            say(errMsg);
                        } else {
                            // The text was already streamed to chatUI inside chatCompletion.
                            // Do not call addMessage again here.
                            say(answer);
                        }
                    }
                } else {
                    Serial.println("🧠 llmTask: Transcribed text was empty (likely silence).");
                    if (hasWakeWord) {
                        chatUI.addMessage("I could not hear anything.", false);
                        lingerMs = 5000;
                    } else {
                        lingerMs = 0; // The sensor was only held, and some noise sounded like speech
                    }
                }
                } // End of apiKey else block
            } else {
                Serial.println("🧠 llmTask: WARNING — process_pending fired but llm_record_index=0! Possible race condition.");
            }
            WiFi.setSleep(true);
            llm_record_index = 0;
            chatLingerMs = lingerMs; // loop() restores the face after this
            chatDoneMs = millis();
            llm_busy = false;
            if (command != nullptr) *command = true; // loop() ends the chat and does it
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
        std::lock_guard<std::recursive_mutex> lock(eyes.mutex);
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

    std::lock_guard<std::recursive_mutex> lock(eyes.mutex);
    if (weatherCityChanged) return; // This is still the previous city, the new one is fetched next

    eyes.weatherTemp = doc["main"]["temp"].as<float>();
    String mainWeather = doc["weather"][0]["main"].as<String>();
    Serial.println("Parsed Weather: " + mainWeather + ", Temp: " + String(eyes.weatherTemp));
    if (mainWeather == "Clear") eyes.weatherIcon = "sun";
    else if (mainWeather == "Rain" || mainWeather == "Drizzle" || mainWeather == "Thunderstorm") eyes.weatherIcon = "rain";
    else eyes.weatherIcon = "cloud";
    eyes.weatherCondition = mainWeather;

    currentWeather.isKnown = true;
    currentWeather.code = doc["weather"][0]["id"].as<int>();
    currentWeather.isNight = doc["weather"][0]["icon"].as<String>().endsWith("n");
    currentWeather.temperature = eyes.weatherTemp;
    currentWeather.feelsLike = doc["main"]["feels_like"].as<float>();
    currentWeather.humidity = doc["main"]["humidity"].as<int>();
    currentWeather.wind = doc["wind"]["speed"].as<float>() * 3.6f; // m/s
    currentWeather.description = doc["weather"][0]["description"].as<String>();
    if (currentWeather.description.length() > 0) currentWeather.description[0] = toupper(currentWeather.description[0]);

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
        bool hasWeather;
        {
            std::lock_guard<std::recursive_mutex> lock(eyes.mutex);
            hasWeather = (eyes.weatherIcon != "" && eyes.weatherIcon != "loading");
        }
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
          Serial.printf("✅ LLM Record Buffer allocated in PSRAM at %p (480KB)\n", (void*)llm_record_buffer);
      } else {
          Serial.println("❌ ERR: ps_malloc failed for LLM buffer! LLM disabled.");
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
  alarmRepeat = (AlarmRepeat)preferences.getUChar("alarm_rep", (uint8_t)AlarmRepeat::ONCE);
  isVibrationEnabled = preferences.getBool("vibe", true);
  weatherTimezoneOffset = preferences.getLong("tz_offset", 19800);
  if (preferences.isKey("tz_offset")) {
      weatherTimezoneReady = true;
  }

  if (savedSsid != "") {
      Serial.println("Found saved Wi-Fi credentials. Connecting in background...");
      WiFi.mode(WIFI_STA);
      WiFi.begin(savedSsid.c_str(), savedPass.c_str());
  }

  Serial1.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN); 

  pinMode(TOUCH_PIN, INPUT);
  pinMode(VIBE_PIN, OUTPUT);
  setMotor(0);

  display.init();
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
  pageSprite.setPsram(true);
  pageSprite.createSprite(240, 320);
  nova.init(&display, &behaviour);
  theme = preferences.getUChar("theme", 0) == (uint8_t)Theme::NEW ? Theme::NEW : Theme::CLASSIC;
  liveliness = (Liveliness)min((int)preferences.getUChar("lively", (uint8_t)Liveliness::NORMAL), 2);
  isQuietChosen = preferences.getBool("quiet", false);
  quietNights.isOn = preferences.getBool("quiet_nights", false);
  quietNights.from = constrain((int)preferences.getShort("quiet_from", quietNights.from), 0, 1439);
  quietNights.to   = constrain((int)preferences.getShort("quiet_to", quietNights.to), 0, 1439);
  viewSettings.eyeColor      = min((int)preferences.getUChar("eye_col", 0), EYE_PALETTE_COUNT - 1);
  viewSettings.is12Hours     = preferences.getBool("h12", false);
  viewSettings.isFahrenheit  = preferences.getBool("unit_f", false);
  viewSettings.hasTimeOnFace = preferences.getBool("face_time", true);
  settingsUI.init(&pageSprite);
  wifiSetupUI.init(&pageSprite);
  citySetupUI.init(&pageSprite);
  apiKeyUI.init(&pageSprite);
  welcomeUI.init(&pageSprite);
  if (savedSsid == "" && theme == Theme::CLASSIC) { // The New theme says it on the face
      chatUI.addMessage("No Wi-Fi yet. Tap the menu button next to my eyes, then Wi-Fi.", false);
  }
  eyes.enableStatusBar = preferences.getBool("sb_en", false);
  eyes.sbShowWifi      = preferences.getBool("sb_wifi", false);
  eyes.sbShowTime      = preferences.getBool("sb_time", false);
  eyes.clockColor      = preferences.getUShort("clk_col", 0xFFFF);
  if (preferences.getBool("clk_mode", false)) {
      eyes.baseEmotion = CLOCK_MODE;
      eyes.setEmotion(CLOCK_MODE);
  }

  // The welcome guide belongs to a robot without Wi-Fi, and stays until it has been finished or skipped,
  // also after a restart in the middle. A robot that was set up before the guide existed has no "welcome" entry
  if (preferences.getBool("welcome", savedSsid == "")) {
      if (!preferences.isKey("welcome")) preferences.putBool("welcome", true);
      openPage(&welcomeUI, false);
  }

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

  if (!multiNetStart()) {
      chatUI.addMessage("My voice model is missing, so I cannot hear keywords.", false);
      nova.showMessages();
  }
  robotVoiceStart(); // Without it the robot uses Groq's voice
  if (!speechDetector.init()) Serial.println("❌ ERR: No memory for the speech detector!");
  xTaskCreatePinnedToCore(i2sReadTask, "I2SRead", 6144, NULL, 5, &i2sTaskHandle, 0);
  
  // Start Weather Task
  xTaskCreatePinnedToCore(weatherTask, "WeatherTask", 8192, NULL, 1, &weatherTaskHandle, 1);
  
  // On core 0, because making speech needs half of a core and loop() draws the face on core 1.
  // MultiNet does not listen while this task works
  xTaskCreatePinnedToCore(llmTask, "LLMTask", 28672, NULL, 2, NULL, 0);
  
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
      behaviour.loseWifi();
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
  struct tm displayTime = {}; // Of the weather city, or of the robot itself if there is none
  if (getClockTime(&displayTime)) {
      char timeStringBuff[10];
      strftime(timeStringBuff, sizeof(timeStringBuff), "%H:%M", &displayTime);
      if (eyes.timeString != timeStringBuff) { // Only loop() changes it, so reading needs no lock here
          std::lock_guard<std::recursive_mutex> lock(eyes.mutex);
          eyes.timeString = timeStringBuff;
      }
      eyes.clockHour  = displayTime.tm_hour;

      // Ring when the displayed clock reaches the alarm time
      static int lastMinute = -1;
      int minute = displayTime.tm_hour * 60 + displayTime.tm_min;
      trackQuietNight(minute);
      if (minute != lastMinute) {
          lastMinute = minute;
          bool isWeekday = displayTime.tm_wday >= 1 && displayTime.tm_wday <= 5;
          if (minute == alarmMinute && (alarmRepeat != AlarmRepeat::WEEKDAYS || isWeekday)) {
              Serial.println("ALARM TRIGGERED!");
              if (alarmRepeat == AlarmRepeat::ONCE) setAlarm(-1, alarmRepeat);
              stopSnooze();
              startRinging(nullptr);
          }
      }
  }

  if (isSnoozing && millis() - snoozeStartMs >= SNOOZE_MS) {
      Serial.println("SNOOZE FINISHED!");
      stopSnooze();
      startRinging(nullptr);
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
          startRinging("Time is up!");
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
  nova.stage.face.setTilt(-a.acceleration.x * 1.5, a.acceleration.y * 1.5);

  // Tell the eye system whether the MPU is actively providing tilt data
  // so idle gaze drift doesn't fight with real physical motion
  bool mpuMoving = (abs(a.acceleration.x) > 0.8f || abs(a.acceleration.y) > 0.8f);
  eyes.setMpuActive(mpuMoving);

  bool physicallyMoved = false;
  bool strongPhysical  = false;

  if (totalAccel > 22.0) {                                        
      if (!chatActive) {
          if (!hasEmotionOverride || eyes.getEmotion() != ANGRY) eyes.setEmotion(ANGRY);
          emotionOverrideTimer = millis();
          hasEmotionOverride   = true;
      }
      physicallyMoved = strongPhysical = true;
  } else if (totalGyro > 5.0) {                                   
      if (!chatActive) {
          if (!hasEmotionOverride) eyes.setEmotion(DIZZY);
          emotionOverrideTimer = millis();
          hasEmotionOverride   = true;
      }
      physicallyMoved = strongPhysical = true;
  } else if (abs(a.acceleration.x) > 2.0 || abs(a.acceleration.y) > 2.0) {
      physicallyMoved = true;
  }

  // --- TOUCH SENSOR (Global tracking for LLM arm state) ---
  bool rawTouched = (digitalRead(TOUCH_PIN) == HIGH);
  
  static bool wasRawTouched = false;
  bool sensorPressed = rawTouched && !wasRawTouched;
  if (rawTouched) lastTouchMs = millis();
  wasRawTouched = rawTouched;
  
  // 800ms debounce window to survive TTP223 recalibration dropout
  bool isTouched = (millis() - lastTouchMs < 800);
  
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

  // --- CHAT ---
  // Keep the last face for a moment after the answer. A new keyword ends that moment early
  bool heardKeyword = keyword_wake_word || keyword_cmd_sleep || keyword_cmd_guard;
  if (chatActive && !isChatBusy() && (heardKeyword || millis() - chatDoneMs > chatLingerMs)) {
      chatActive = false;
      restoreFace();
  }
  if (chatActive) lastInteractionTime = millis();
  eyes.isListening = is_recording_llm && !isProbing;

  Emotion curEmotion = eyes.getEmotion();
  bool isSleeping = (curEmotion == SLEEPY || curEmotion == ASLEEP);

  if (sensorPressed && !isChatBusy() && !guardMode && !isRinging && activePage == nullptr && llm_record_buffer != nullptr) {
      emotionBeforeChat = curEmotion;
      probeStartMs = millis();
      isProbing = true;
      startRecording(isSleeping ? WAKE_BUZZ_MS : PRESS_NOISE_MS);
  }
  if (isProbing) {
      unsigned long heldMs = millis() - probeStartMs;
      if (millis() - lastTouchMs > TAP_RELEASE_MS || strongPhysical || guardMode || isRinging || activePage != nullptr) {
          dropRecording(); // Only a tap, or something else is going on
      } else if (speechDetector.hasSpeech() && heldMs >= MIN_HOLD_MS) {
          Serial.printf("🎙️ LLM Recording: speech heard %lu ms after the touch\n", heldMs);
          beginChat();
      } else if (heldMs > PROBE_MS && !speechDetector.isSpeechStarting()) {
          dropRecording(); // Petting
      }
  }
  
  if (!isTouched && wasTouched) {
      if (innocentOverride) innocentReleaseTime = millis();
      wakeupFromTouch = false;
  }

  if (tapCount >= 3 && !chatActive && !innocentOverride && !isSleeping && curEmotion != ANGRY && curEmotion != DIZZY) {
      eyes.setEmotion(INNOCENT);
      emotionOverrideTimer = millis();
      hasEmotionOverride   = true;
      innocentOverride     = true;
      innocentReleaseTime  = 0;
      tapCount = 0;
  }

  // The New theme takes longer to fall asleep, and sleeps sooner at night
  const unsigned long sleepAfterMs = theme == Theme::NEW ? behaviour.sleepAfterMs() : 120000;
  const unsigned long drowsyMs = theme == Theme::NEW ? (unsigned long)Behaviour::DROWSY_MS : 5000;

  if (keyword_wake_word || keyword_cmd_sleep || keyword_cmd_guard || keyword_loud_noise) {
      lastInteractionTime = millis();
      if (keyword_loud_noise) behaviour.hearNoise();
      bool isQuestion = is_recording_llm && !isProbing; // It may contain a command as part of a longer sentence
      
      if (keyword_cmd_sleep) {
          if (!guardMode && !isQuestion) { // Ignore sleep command if guarding
              // Trick the idle timer into thinking that enough time has passed, so it plays SLEEPY naturally then falls ASLEEP
              lastInteractionTime = millis() - sleepAfterMs - 1;
              hasEmotionOverride = false; 
          }
      } else if (keyword_cmd_guard) {
          if (!isQuestion) {
              eyes.setEmotion(GUARDING);
              guardMode = true;
              hasEmotionOverride = false; // Persistent state, no timeout
          }
      } else if (keyword_wake_word) {
          guardMode = false; // Only wake_word drops guard mode
          
          // Arm check: user must be holding (or recently held within 3s) the touch sensor
          bool touchedForLlm = millis() - lastTouchMs < 3000;
          Serial.printf("[DBG] wake_word fired. lastTouchMs=%lu delta=%lu recording=%d probing=%d\n",
              lastTouchMs, millis() - lastTouchMs, (int)is_recording_llm, (int)isProbing);
          
          if (is_recording_llm) {
              // Already recording because the sensor is held. The question comes after the wake word
              if (isProbing) beginChat();
              hasWakeWord = true;
              speechDetector.start(0);
          } else if (touchedForLlm && !isChatBusy() && llm_record_buffer != nullptr) {
              emotionBeforeChat = curEmotion;
              startRecording(0);
              hasWakeWord = true;
              beginChat();
              Serial.println("🎙️ LLM Recording Started...");
          } else if (!touchedForLlm) {
              Serial.println("[DBG] Wake word fired but sensor NOT held — normal wake animation");
              behaviour.hearName();
              if (isSleeping) {
                  eyes.setEmotion(WAKEUP);
                  emotionOverrideTimer = millis();
                  hasEmotionOverride  = true;
              } else if (curEmotion != ANGRY && curEmotion != DIZZY && !innocentOverride) {
                  eyes.setEmotion(INNOCENT);
                  emotionOverrideTimer = millis();
                  hasEmotionOverride   = true;
                  innocentOverride     = true;
                  innocentReleaseTime  = millis(); // Nobody is touching the sensor, so the 3 s start now
              }
          }
      } else if (guardMode) { // Loud noise
          eyes.setEmotion(PANIC);
          emotionOverrideTimer = millis();
          hasEmotionOverride = true;
      }

      keyword_wake_word = false;
      keyword_cmd_sleep = false;
      keyword_cmd_guard = false;
      keyword_loud_noise = false;
  }

  if (isTouched) {
      lastInteractionTime = millis();
      if (chatActive || isRinging) {
          // The sensor is held to talk, or was touched to stop the ringing
      } else if (guardMode) {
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

  if (is_recording_llm && !isProbing) {
      if (rawTouched) wasHeldToRecord = true;
      const char* reason = nullptr;
      if (wasHeldToRecord && !isTouched) {
          reason = "sensor released";
      } else if (speechDetector.hasSpeech()) {
          if (speechDetector.silenceMs() > END_SILENCE_MS) reason = "end of speech";
      } else if (!wasHeldToRecord && speechDetector.silenceMs() > NO_QUESTION_MS) {
          reason = "nothing said";
      }
      if (reason != nullptr) {
          Serial.printf("🛑 LLM Recording Stopped (%s) - Captured %u samples\n", reason, llm_record_index);
          llm_process_pending = true; // In this order, so isChatBusy() stays true
          is_recording_llm = false;
      }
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
  if (eyes.getPokeCount() >= 3 && !chatActive && !hasEmotionOverride && (eyes.getEmotion() == NEUTRAL || eyes.getEmotion() == GUARDING)) {
      eyes.setEmotion(ANGRY);
      eyes.resetPokeCount();
      hasEmotionOverride = true;
      emotionOverrideTimer = millis();
  }

  // Idle fallback logic (only if not guarding and no overrides)
  if (!chatActive && !hasEmotionOverride && !isTouched && !innocentOverride && !guardMode && eyes.baseEmotion != CLOCK_MODE) {
      unsigned long idleTime = millis() - lastInteractionTime;
      if      (idleTime > sleepAfterMs + drowsyMs && eyes.getEmotion() != ASLEEP)  eyes.setEmotion(ASLEEP); // Sleepy for a while, then ASLEEP
      else if (idleTime > sleepAfterMs && eyes.getEmotion() != SLEEPY && eyes.getEmotion() != ASLEEP)  eyes.setEmotion(SLEEPY);
      else if (theme == Theme::NEW && idleTime < sleepAfterMs && eyes.getEmotion() == SLEEPY) eyes.setEmotion(eyes.baseEmotion); // Something keeps it awake
  }

  // Runs after all other emotion logic, so nothing can replace the bell
  if (isRinging) {
      if (sensorPressed || millis() - ringStart > RING_MS) {
          stopRinging();
      } else {
          lastInteractionTime = millis();
          if (eyes.getEmotion() != ALARM_RINGING) eyes.setEmotion(ALARM_RINGING);
      }
  }

  curEmotion = eyes.getEmotion();

  // The reactions of the New theme
  if (theme == Theme::NEW) {
      Senses senses;
      senses.emotion = curEmotion;
      senses.isRinging = isRinging;
      senses.isChatting = chatActive;
      senses.isListening = eyes.isListening;
      senses.isThinking = eyes.isThinking || eyes.isWaiting;
      senses.isGuarding = guardMode;
      senses.isTouched = rawTouched;
      senses.isProbing = isProbing;
      senses.acceleration = totalAccel;
      senses.rotation = totalGyro;
      senses.hearsVoice = speechDetector.hearsVoice();
      senses.voiceLevel = eyes.isListening ? speechDetector.voiceLevel() : GroqClient::tts_level;
      if (isClockSet()) senses.hour = eyes.clockHour;
      senses.liveliness = liveliness;
      senses.calmLook = nova.calmLook();
      behaviour.update(senses, nova.stage.face);
  }

  // The motor would drown out the voice while the robot listens, and distract while it thinks.
  // Only the short buzz when a touch wakes the robot is allowed, because the speech detector ignores that moment
  bool isWakeBuzz = isProbing && wakeupFromTouch;
  bool isMotorMuted = !isRinging && !isWakeBuzz && (is_recording_llm || llm_process_pending || eyes.isThinking || eyes.isWaiting);

  if (isMotorMuted) {
      setMotor(0);
  } else if (theme == Theme::NEW && !isRinging) {
      setMotor(behaviour.motorPower());
  } else if (isTouched && curEmotion == HAPPY) {
      int purr = 195 + (int)(sin(millis() / 30.0) * 60);
      setMotor(purr);
  } else if (curEmotion == INNOCENT) {
      unsigned long t = millis() % 1200;
      if      (t < 100) setMotor(120);
      else if (t < 200) setMotor(0);
      else if (t < 300) setMotor(90);
      else              setMotor(0);
  } else if (wakeupFromTouch) {
      unsigned long dt = millis() - wakeupTouchTime;
      if      (dt < 80)  setMotor(255);
      else if (dt < 160) setMotor(0);
      else if (dt < 250) setMotor(210);
      else               setMotor(0);
  } else if (curEmotion == ANGRY && hasEmotionOverride) {
      unsigned long dt = millis() - emotionOverrideTimer;
      if      (dt < 130) setMotor(240);
      else if (dt < 230) setMotor(0);
      else if (dt < 360) setMotor(210);
      else               setMotor(0);
  } else if (curEmotion == DIZZY && hasEmotionOverride) {
      unsigned long t = millis();
      int wave = 120 + (int)(abs(sin(t / 70.0)) * 110);
      setMotor(((t / 110) % 3 == 0) ? wave : 0);
  } else if (curEmotion == ALARM_RINGING) {
      unsigned long t = millis() % 1000;
      if      (t < 200) setMotor(255);
      else if (t < 300) setMotor(0);
      else if (t < 500) setMotor(255);
      else              setMotor(0);
  } else {
      setMotor(0);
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

  // A tap that stops the ringing must not also press whatever is under the finger
  static bool isDismissingRing = false;
  static unsigned long dismissTouchMs = 0;
  if (isRinging && isScreenTouched && !wasScreenTouched) {
      if (theme == Theme::NEW ? nova.isSnoozeButton(ty) : chatUI.isSnoozeButton(ty)) snoozeAlarm();
      else stopRinging();
      isDismissingRing = true;
  }
  if (isDismissingRing) {
      if (isScreenTouched) {
          isScreenTouched = false;
          dismissTouchMs = millis();
      } else if (millis() - dismissTouchMs > 100) { // The panel drops out briefly mid-press
          isDismissingRing = false;
      }
  }

  // The menu opens with its button, or with a swipe from the left or right edge. NovaUI has its own touch handling
  static bool isMenuPressed = false;
  static int16_t menuPressX = 0, menuPressY = 0;
  static unsigned long menuTouchMs = 0;
  if (activePage != nullptr || isRinging || theme == Theme::NEW) {
      isMenuPressed = false;
  } else if (isScreenTouched) {
      if (!wasScreenTouched && millis() - menuTouchMs > 40) { // The panel drops out briefly mid-press
          isMenuPressed = (tx >= 192 && ty >= 84 && ty < 146); // Larger than the button, to make it easy to hit
          menuPressX = tx;
          menuPressY = ty;
      } else if (abs(tx - menuPressX) > 15 || abs(ty - menuPressY) > 15) {
          isMenuPressed = false;
      }
      menuTouchMs = millis();
  } else if (isMenuPressed && millis() - menuTouchMs > 40) {
      isMenuPressed = false;
      openPage(&settingsUI, false);
  }

  static int16_t swipeStartX = -1;
  if (activePage != nullptr || theme == Theme::NEW) {
      swipeStartX = -1; // The pages have their own swipes, and the keyboard reaches both edges
  } else if (isScreenTouched && !wasScreenTouched) {
      if (tx < 30 || tx > 210) {
          swipeStartX = tx;
      } else {
          swipeStartX = -1;
      }
  } else if (isScreenTouched && swipeStartX != -1) {
      if ((swipeStartX < 30 && tx - swipeStartX > 60) || (swipeStartX > 210 && swipeStartX - tx > 60)) {
          openPage(&settingsUI, isScreenTouched);
          swipeStartX = -1;
      }
  } else if (!isScreenTouched) {
      swipeStartX = -1;
  }

  // The bell covers an open page. The page stays as it was and comes back afterwards
  static bool wasRinging = false;
  if (isRinging != wasRinging && activePage != nullptr) {
      if (isRinging) {
          clearDisplay();
      } else {
          activePage->forceRedraw();
      }
  }
  wasRinging = isRinging;
  if (isRinging && activePage != nullptr) activePage->update(false, 0, 0); // Keeps a Wi-Fi join or search going

  // ================= UI ROUTING =================
  static bool wasNovaShown = false;
  bool isNovaShown = false;
  if (activePage != nullptr && !isRinging) {
      if (isScreenTouched) lastInteractionTime = millis(); // Don't fall asleep while someone is typing

      if (theme == Theme::NEW) {
          isNovaShown = true;
          if (!wasNovaShown) nova.show(isScreenTouched);
          updateNova(isScreenTouched, tx, ty);
      } else {
          activePage->update(isScreenTouched, tx, ty);
          activePage->draw();
      }

      // Only set after a successful connection, so a typo never replaces working credentials
      if (wifiSetupUI.hasNewCredentials()) {
          savedSsid = wifiSetupUI.getSsid();
          savedPass = wifiSetupUI.getPassword();
          preferences.putString("ssid", savedSsid);
          preferences.putString("pass", savedPass);
          wifiSetupUI.clearCredentials();
      }

      if (theme == Theme::NEW && activePage == &settingsUI) { // Has just been chosen
          nova.open(Page::LOOK);
          closePage();
      } else if (activePage->wantsToClose()) {
          bool isSetupPage = activePage != &settingsUI && activePage != &welcomeUI;
          if (isSetupPage && linkingPage != nullptr) openPage(linkingPage, isScreenTouched);
          else closePage();
      } else {
          openLink(activePage->takeLink(), isScreenTouched);
      }
  } else {
      eyes.update();

      static bool wasClockMode = false;
      bool isClockMode = (eyes.getEmotion() == CLOCK_MODE && theme == Theme::CLASSIC);
      
      if (wasClockMode && !isClockMode) {
          clearDisplay();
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
                  setClockMode(false);
                  eyes.setEmotion(WAKEUP);
                  emotionOverrideTimer = lastInteractionTime = now; // Not a reason to fall asleep right away
                  hasEmotionOverride = true;
                  clockTouchStart = 0;
              }
          } else {
              clockTouchStart = 0;
          }
          
          clockUI.draw(eyes, weatherCity);
      } else if (theme == Theme::NEW) {
          isNovaShown = true;
          if (!wasNovaShown) nova.show(isScreenTouched); // A page or Classic was here
          updateNova(isScreenTouched, tx, ty);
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

  wasNovaShown = isNovaShown;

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
          nova.stage.face.lookAt(x, y);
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