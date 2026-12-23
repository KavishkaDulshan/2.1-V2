#ifndef API_KEY_UI_H
#define API_KEY_UI_H

#include "KeyboardPage.h"

// AI key: type the Groq API key and check it with Groq before saving it,
// so a typo never replaces a key that works.
class ApiKeyUI : public KeyboardPage {
private:
    enum class State { ENTER, CHECKING, REJECTED, SAVED };

    State _state = State::ENTER;
    String _key;
    bool _checkStarted = false;
    bool _verified = false;

    void onOpen() override;
    void onUpdate() override;
    void onBack() override;
    void onSubmit() override;
    void onPageTap(int16_t x, int16_t y) override;
    void onPageDraw() override;

    void setState(State state);
    void enterKey();
    void save(bool verified);
};

#endif // API_KEY_UI_H
