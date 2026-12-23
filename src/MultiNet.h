#pragma once
#include <stdint.h>

// Keyword detection with Espressif's MultiNet7. Sets the keyword_* flags in main.cpp.
bool multiNetStart();                                  // Loads the model and starts the listening task
void multiNetFeed(const int16_t* samples, int count);  // 16 kHz mono, called from i2sReadTask
