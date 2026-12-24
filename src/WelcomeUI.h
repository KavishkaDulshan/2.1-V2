#ifndef WELCOME_UI_H
#define WELCOME_UI_H

#include "TouchPage.h"

// The guide for a new robot: Wi-Fi, city, AI key and how to talk to it.
// It opens by itself until it has been finished or skipped once, and from the
// menu's System page. The setup itself happens on the same pages as in the menu.
class WelcomeUI : public TouchPage {
public:
    void restart() { _step = HELLO; } // Call before open(), which otherwise goes on where it was

private:
    enum Step { HELLO, WIFI, CITY, AI_KEY, TALK, MORE, STEP_COUNT };

    int _step = HELLO;
    bool _hasCity = false;
    bool _hasApiKey = false;
    bool _isOnline = false;
    unsigned long _stepOpenedMs = 0;
    bool _isDoubleTap = false; // This touch still belongs to the tap that opened the step

    void onOpen() override;
    void onUpdate() override;
    void onPress(int16_t x, int16_t y) override;
    void onTap(int16_t x, int16_t y) override;
    void onSwipeRight() override;
    void onBack() override;
    void onDraw() override;

    bool isStepDone() const;
    bool isStepPossible() const;
    PageLink setupPage() const;
    void goTo(int step);
    void finish();
};

#endif // WELCOME_UI_H
