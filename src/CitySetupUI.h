#ifndef CITY_SETUP_UI_H
#define CITY_SETUP_UI_H

#include "KeyboardPage.h"

// Weather city: type a name, search OpenWeatherMap, pick a match.
// The city also sets the time zone of the clock.
class CitySetupUI : public KeyboardPage {
private:
    enum class State { ENTER, SEARCHING, RESULTS, FAILED, SAVED };

    State _state = State::ENTER;
    String _query;
    bool _searchStarted = false;
    int _firstResult = 0; // Shown in the first row
    String _message1, _message2; // Shown in FAILED and SAVED

    void onOpen() override;
    void onUpdate() override;
    void onBack() override;
    void onSubmit() override;
    void onPageTap(int16_t x, int16_t y) override;
    void onPageDraw() override;

    void setState(State state);
    void enterCity();
    void showMessage(State state, const String& line1, const String& line2);
};

#endif // CITY_SETUP_UI_H
