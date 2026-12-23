#ifndef KEYBOARD_PAGE_H
#define KEYBOARD_PAGE_H

#include "TouchPage.h"
#include <vector>

// A page that can show an on-screen keyboard to edit one text field.
// While the keyboard is open it handles all touches and drawing. Otherwise the
// page gets them through onPageTap() and onPageDraw().
class KeyboardPage : public TouchPage {
protected:
    struct Field {
        String* text = nullptr;
        const char* title = "";
        const char* submitLabel = "OK";
        size_t minLength = 1;
        size_t maxLength = 32;
        bool allowEmpty = false; // Also accept no text at all
        String caption;          // Small line above the field
        const char* hint = "";   // Shown instead of the caption until the text can be submitted
        bool canHide = false;    // Offer Hide/Show
        bool isLong = false;     // Small text on several lines, so a long key can be checked at a glance
    };

    void openKeyboard(const Field& field);
    void closeKeyboard();

    virtual void onSubmit() = 0;
    virtual void onPageTap(int16_t x, int16_t y) = 0;
    virtual void onPageDraw() = 0;

private:
    struct Key {
        int16_t x, y, w, h;
        char code; // Printable character, or one of the KEY_* codes in the .cpp
    };

    Field _field;
    std::vector<Key> _keys;
    bool _typing = false;
    bool _hidden = false;
    bool _shift = false;
    bool _symbols = false;
    int _pressedKey = -1; // Index into _keys, -1 = none

    void onPress(int16_t x, int16_t y) override;
    void onDrag(int16_t dy) override;
    void onRelease() override;
    void onTap(int16_t x, int16_t y) override;
    void onDraw() override;

    void buildKeys();
    int keyAt(int16_t x, int16_t y) const;
    void pressKey(char code);
    void cancelPress();
    bool canSubmit() const;

    void drawField();
    void drawKeys();
};

#endif // KEYBOARD_PAGE_H
