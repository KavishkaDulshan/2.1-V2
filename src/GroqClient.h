#ifndef GROQ_CLIENT_H
#define GROQ_CLIENT_H

#include <Arduino.h>
#include "ChatUI.h"

class GroqClient {
public:
    static void init();

    // Ask Groq whether it accepts this key. Returns the HTTP status (401 = rejected),
    // or 0 or less if there was no answer. Call only from llmTask, like the requests below.
    static int checkApiKey(const String& key);
    
    // Speech to text for 16 kHz, 16 bit mono sound, which can be sent while it is still being recorded:
    // beginTranscription(), sendAudio() for every piece, finishTranscription().
    // False or "[API_ERROR]" = it did not work, so begin again and send everything again
    static const size_t MAX_AUDIO_PIECE = 1600; // Samples
    static bool beginTranscription();
    static bool sendAudio(const int16_t* samples, size_t count);
    static String finishTranscription();
    
    // Send conversation history and live system context to Llama 3 and get a conversational response
    static String chatCompletion(const std::vector<ChatMessage>& history, const String& systemContext);

    // Speak the text with the robot's own voice (RobotVoice), or with Groq Orpheus if that is not in flash.
    // Plays via MAX98357 on I2S_NUM_1. Returns when everything has been spoken.
    static void playTTS(const String& text);

    // Play a very short 30ms test tone to preview the volume immediately without blocking
    static void playTestBeep();

    // Alarm tone in the background until stopRinging(). Waits while the robot speaks
    static void startRinging();
    static void stopRinging();

    static volatile bool is_tts_playing;
    static volatile float tts_level; // Loudness of the voice that is heard now, 0 to 1
    static volatile float tts_progress; // How much of the text has been heard, 0 to 1

private:
    static const uint32_t WAV_LENGTH_UNKNOWN = 0xFFFFFFFF - 36; // So that the length of the whole file fits as well
    static void cancelTranscription();
    static void generateWavHeader(uint8_t* header, uint32_t sampleRate, uint16_t bitsPerSample, uint16_t channels, uint32_t dataSize);
    static void initSpeakerI2S();
};

#endif
