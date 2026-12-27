#pragma once
#include <Arduino.h>

// The robot's own voice, made on the chip: no internet and no daily limit.
// Pronouncer turns the text into phonemes and lib/NanoVoice turns those into sound, faster than it plays.
// The voice and the dictionary are in the 'speech' partition, written by: pio run -t upload_voice_model

const int ROBOT_VOICE_RATE = 24000; // Mono, 16 bit

// Call from setup(). False if the partition has no voice, or there is not enough memory
bool robotVoiceStart();
bool isRobotVoiceReady();

// Samples of the whole text that is being spoken now. An estimate, until all of it has been made
uint32_t robotVoiceLength();

// Makes the sound for the text and gives it to play() in small parts. Returns when all of it has been made.
// Only one task may call this. play() may wait, for example until there is space in a buffer
bool robotVoiceSpeak(const String& text, void (*play)(const int16_t* samples, size_t count));
