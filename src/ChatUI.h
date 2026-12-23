#ifndef CHAT_UI_H
#define CHAT_UI_H

#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <mutex>
#include <vector>

struct ChatMessage {
    String text;
    bool isUser;
};

// The area below the face: the conversation, or the buttons of the bell while the robot rings.
// llmTask adds text while loop() draws it, so every function locks the message list
class ChatUI {
public:
    void init(lgfx::LGFX_Device* display);
    void addMessage(String text, bool isUser);
    void appendLastMessage(String text);
    void updateLastMessage(String text);  // Replace last robot message text entirely

    // Call every frame in loop()
    void update(bool isTouched, int touchY);
    void draw();
    void forceRedraw() { _needsRedraw = true; }
    std::vector<ChatMessage> getMessages();

    void showRingButtons(bool canSnooze);
    void hideRingButtons();
    bool isSnoozeButton(int touchY) const; // Everywhere else stops the ringing

private:
    struct Line { uint16_t start, length; };
    struct Bubble {
        std::vector<Line> lines; // Where the text wraps
        int width = 0;
        int height = 0;
    };

    std::recursive_mutex _mutex;
    lgfx::LGFX_Device* _display = nullptr;
    LGFX_Sprite* _sprite = nullptr;
    std::vector<ChatMessage> _messages;
    std::vector<Bubble> _bubbles; // One for each message
    int _totalHeight = 0;

    float _scrollOffsetY = 0;
    float _velocity = 0;
    int _lastTouchY = 0;
    bool _isDragging = false;
    volatile bool _needsRedraw = true;
    unsigned long _lastTouchTime = 0;

    bool _isRinging = false;
    bool _canSnooze = false;

    Bubble wrap(const String& text) const;
    void onLastMessageChanged(); // Wraps it again and scrolls to the end
    void drawMessages();
    void drawRingButtons();

    static const int MAX_MESSAGES = 25;
};

#endif
