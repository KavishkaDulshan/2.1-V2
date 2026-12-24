#ifndef API_KEY_UI_H
#define API_KEY_UI_H

#include "KeyboardPage.h"
#include "PhoneKeyServer.h"

// AI key: type the Groq API key, or paste it on a phone that has scanned a QR code.
// The key is checked with Groq before it is saved, so a typo never replaces one that works.
class ApiKeyUI : public KeyboardPage {
private:
    enum class State { CHOOSE, PHONE, PROBLEM, ENTER, CHECKING, REJECTED, SAVED };

    State _state = State::CHOOSE;
    String _key;
    bool _hasOldKey = false;
    bool _checkStarted = false;
    bool _verified = false;

    // With a phone
    PhoneKeyServer _server; // Runs only while _state is PHONE, CHECKING or SAVED
    bool _isFromPhone = false;
    unsigned long _phoneTimer = 0;
    String _phoneNote; // What went wrong with the last key, shown above the QR code
    String _problem1, _problem2;

    void onOpen() override;
    void onUpdate() override;
    void onBack() override;
    void onSubmit() override;
    void onPageTap(int16_t x, int16_t y) override;
    void onPageDraw() override;

    void setState(State state);
    void choose();
    void enterKey();
    void showCode(const String& note);
    void showProblem(const String& line1, const String& line2);
    void updatePhone();
    void finishPhone(PhoneKeyServer::State result, const String& note);
    void checkKey();
    void drawCode();
    void save(bool verified);
};

#endif // API_KEY_UI_H
