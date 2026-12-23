#ifndef ROBOT_CONTROL_H
#define ROBOT_CONTROL_H

#include <Arduino.h>
#include <vector>

// What the settings pages can ask the robot to do. Implemented in main.cpp.
// Call these from loop() only. Anything that should survive a reboot is saved.

// --- Display ---
void setClockMode(bool enabled);
void setClockColor(uint16_t color); // RGB565
void setStatusBar(bool enabled, bool showWifi, bool showTime);

// --- Timer ---
void startTimer(int minutes);
void stopTimer();
int timerMinutesLeft(); // Rounded up, 0 = not running

// --- Alarm: rings once, at a time on the clock the robot shows ---
void setAlarm(int minuteOfDay); // 0-1439, or -1 for off
int getAlarm();
bool isClockSet(); // False until the time has been fetched over Wi-Fi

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

// --- AI (Groq) key ---
enum class KeyState { IDLE, BUSY, VALID, REJECTED, UNKNOWN }; // UNKNOWN = Groq gave no clear answer

bool startApiKeyCheck(const String& key);  // Runs in llmTask. False = still busy, try again
KeyState apiKeyState();
void saveApiKey(const String& key);

// Erases every saved setting, including Wi-Fi, and restarts
void factoryReset();

#endif // ROBOT_CONTROL_H
