#ifndef NOVA_FONTS_H
#define NOVA_FONTS_H

#include <LovyanGFX.hpp>

// The smooth fonts of the New theme. scripts/make_fonts.py makes FontData.cpp, in the order of this enum
enum class Type { SMALL, TEXT, TITLE, LARGE, NUMBER, BIG, CLOCK, ICONS, COUNT }; // NUMBER, BIG and CLOCK only have 0-9 : - and the degree sign

enum class Icon { TIMER, ALARM, CLOCK, CHAT, MOON, SETTINGS, SOUND, MUTE, NO_WIFI, BACK, NEXT, SUN, CLOUD, RAIN, STORM, SNOW, WIFI, FACE, INFO, KEY };

struct Font {
    const uint8_t* data;
    uint32_t bytes;
    int capital; // Height of a capital letter
    lgfx::PointerWrapper file;
    lgfx::VLWfont vlw;

    Font(const uint8_t* data, uint32_t bytes, int capital) : data(data), bytes(bytes), capital(capital) {}
    bool load() {
        file.set(data, bytes);
        return vlw.loadFont(&file);
    }
};

extern Font typefaces[]; // By Type

#endif // NOVA_FONTS_H