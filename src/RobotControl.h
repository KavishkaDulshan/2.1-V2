#ifndef ROBOT_CONTROL_H
#define ROBOT_CONTROL_H

#include <Arduino.h>
#include <time.h>
#include <vector>

// What the settings pages can ask the robot to do. Implemented in main.cpp.
// Call these from loop() only. Anything that should survive a reboot is saved.

// --- Sound and vibration ---
void setVolume(int percent); // Also plays a short beep at the new volume
int getVolume();
void setVibration(bool enabled);
bool isVibrationOn();

// --- Display ---
enum class Theme { CLASSIC, NEW };
enum class Liveliness : uint8_t { CALM, NORMAL, PLAYFUL }; // CALM: only answers to people

void setTheme(Theme theme);
Theme getTheme();
void setClockMode(bool enabled);
void setClockColor(uint16_t color); // RGB565
void setStatusBar(bool enabled, bool showWifi, bool showTime); // Only Classic has one

struct ClockColor { uint16_t color; const char* name; };
static const ClockColor CLOCK_COLORS[] = {{0xFFFF, "White"}, {0xFFE0, "Yellow"}, {0xFD20, "Orange"},
                                          {0xF800, "Red"}, {0x07E0, "Green"}, {0x07FF, "Cyan"}};
static const int CLOCK_COLOR_COUNT = 6;

// --- Only in the New theme ---
void setLiveliness(Liveliness liveliness);
Liveliness getLiveliness();
void setQuiet(bool enabled); // Dark eyes, no voice and no vibration, but the alarm and the timer still ring
bool isQuiet();              // False in Classic

struct QuietNights { bool isOn; int from, to; }; // Minutes of the day. Quiet mode then goes on and off by itself
void setQuietNights(const QuietNights& nights);
QuietNights getQuietNights();

struct ViewSettings {
    int eyeColor = 0; // In EYE_PALETTES
    bool is12Hours = false;
    bool isFahrenheit = false;
    bool hasTimeOnFace = true;
};
void setViewSettings(const ViewSettings& settings);
const ViewSettings& getViewSettings();

// --- Timer ---
void startTimer(int minutes);
void stopTimer();
int timerMinutesLeft(); // Rounded up, 0 = not running
int timerSecondsLeft(); // The same
float timerPartLeft();  // 1 = has just been started
void extendTimer(int minutes);

// --- Alarm: rings at a time on the clock the robot shows ---
enum class AlarmRepeat { ONCE, DAILY, WEEKDAYS };

void setAlarm(int minuteOfDay, AlarmRepeat repeat); // 0-1439, or -1 for off
int getAlarm();
AlarmRepeat getAlarmRepeat();
int snoozeMinutesLeft(); // Rounded up, 0 = not snoozing
void stopSnooze();
bool isClockSet(); // False until the time has been fetched over Wi-Fi
bool getClockTime(struct tm* time); // What the clock shows. False = not set yet

// --- Weather city ---
struct City {
    String name, state, country; // Plain ASCII, because that is all the fonts have
    float latitude, longitude;
};
enum class SearchState { IDLE, BUSY, DONE, FAILED };

bool startCitySearch(const String& query); // Runs in weatherTask. False = still busy, try again
SearchState citySearchState();
const std::vector<City>& cityResults();    // Valid while the state is DONE
void setWeatherCity(const City& city);
bool hasCity(); // False = nobody has chosen one yet. Reads the flash, like hasApiKey()

struct Weather {
    bool isKnown = false;
    int code = 0;            // Of OpenWeather: 2.. storm, 3.. and 5.. rain, 6.. snow, 7.. mist, 800 clear, 80. clouds
    bool isNight = false;
    float temperature = 0, feelsLike = 0; // Celsius
    int humidity = 0;        // Percent
    float wind = 0;          // km/h
    String description;
    String city;
};
Weather getWeather();

// --- AI (Groq) key ---
enum class KeyState { IDLE, BUSY, VALID, REJECTED, UNKNOWN }; // UNKNOWN = Groq gave no clear answer

bool startApiKeyCheck(const String& key);  // Runs in llmTask. False = still busy, try again
KeyState apiKeyState();
void saveApiKey(const String& key);
bool hasApiKey(); // Reads the flash, so do not call it in every loop

// --- System ---
void finishWelcome(); // Do not open the welcome guide at the next start
void restartRobot();
void factoryReset(); // Erases every saved setting, including Wi-Fi, and restarts

#endif // ROBOT_CONTROL_H
