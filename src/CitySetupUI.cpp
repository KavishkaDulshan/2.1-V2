#include "CitySetupUI.h"
#include "RobotControl.h"
#include <WiFi.h>

extern String weatherCity;

void CitySetupUI::onOpen() {
    _query = "";
    enterCity();
}

void CitySetupUI::setState(State state) {
    _state = state;
    closeKeyboard();
}

void CitySetupUI::showMessage(State state, const String& line1, const String& line2) {
    _message1 = line1;
    _message2 = line2;
    setState(state);
}

void CitySetupUI::enterCity() {
    setState(State::ENTER);
    Field field;
    field.text = &_query;
    field.title = "City";
    field.submitLabel = "Search";
    field.minLength = 2;
    field.maxLength = 40;
    field.caption = "Now: " + weatherCity;
    openKeyboard(field);
}

void CitySetupUI::onSubmit() {
    if (WiFi.status() != WL_CONNECTED) {
        showMessage(State::FAILED, "No Wi-Fi", "Connect it first");
        return;
    }
    _searchStarted = false;
    setState(State::SEARCHING);
}

void CitySetupUI::onUpdate() {
    if (_state != State::SEARCHING) return;

    if (!_searchStarted) {
        _searchStarted = startCitySearch(_query);
        return;
    }

    switch (citySearchState()) {
        case SearchState::DONE:
            if (cityResults().empty()) showMessage(State::FAILED, "No city found for", _query);
            else {
                _firstResult = 0;
                setState(State::RESULTS);
            }
            break;
        case SearchState::FAILED:
            showMessage(State::FAILED, "Search failed", "Try again");
            break;
        default:
            break;
    }
}

void CitySetupUI::onBack() {
    if (_state == State::ENTER || _state == State::SAVED) close();
    else enterCity(); // Keeps the typed name for editing
}

void CitySetupUI::onPageTap(int16_t x, int16_t y) {
    bool hasMore = _state == State::RESULTS && cityResults().size() > ROWS_PER_PAGE;
    if (y >= BUTTON_Y) {
        if (hasMore && x >= 162) {
            _firstResult = _firstResult == 0 ? ROWS_PER_PAGE : 0;
            _needsRedraw = true;
        } else if (_state != State::SEARCHING) {
            onBack();
        }
        return;
    }
    if (_state != State::RESULTS) return;

    int row = rowAt(y);
    if (row == -1 || _firstResult + row >= (int)cityResults().size()) return;
    const City& city = cityResults()[_firstResult + row];
    setWeatherCity(city);
    showMessage(State::SAVED, "Weather and clock set to", city.name);
}

void CitySetupUI::onPageDraw() {
    drawHeader("Weather");

    switch (_state) {
        case State::SEARCHING:
            drawMessage("Searching for", _query);
            break;
        case State::RESULTS:
            for (int row = 0; row < ROWS_PER_PAGE && _firstResult + row < (int)cityResults().size(); row++) {
                const City& city = cityResults()[_firstResult + row];
                String label = city.name + ", ";
                if (city.state.length() > 0) label += city.state + ", ";
                drawRow(row, label + city.country, 204, _style->tile);
            }
            if (cityResults().size() > ROWS_PER_PAGE) {
                drawButton(6, BUTTON_Y, 150, BUTTON_H, "Search again", _style->tile);
                drawButton(162, BUTTON_Y, 72, BUTTON_H, "More", _style->tile);
            } else {
                drawButton(6, BUTTON_Y, 228, BUTTON_H, "Search again", _style->tile);
            }
            break;
        case State::FAILED:
            drawMessage(_message1, _message2, PageMood::BAD);
            drawButton(6, BUTTON_Y, 228, BUTTON_H, "Try again", _style->accent);
            break;
        case State::SAVED:
            drawMessage(_message1, _message2, PageMood::GOOD);
            drawButton(6, BUTTON_Y, 228, BUTTON_H, "Done", _style->accent);
            break;
        default:
            break;
    }
}
