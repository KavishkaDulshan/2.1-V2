#pragma once
#include <stdint.h>
#include <string>
#include <vector>

// Turns English text into the phoneme numbers that the robot's voice speaks.
//
// The rules follow misaki by hexgrad (Apache-2.0, github.com/hexgrad/misaki), and so does the dictionary.
// Different here: numbers, times and units become words first, a few neighbouring words decide between two
// pronunciations ("I live", "a live show"), and words that are not in the dictionary are read letter by letter
// with rules that scripts/make_speech_data.py learned from the dictionary.
//
// No Arduino code in here, so it can also be tested on a PC.
class Pronouncer {
public:
    // Phoneme numbers that have a meaning outside this class
    enum : uint8_t { SPACE = 3, EXCLAMATION = 4, COMMA = 8, PERIOD = 9, COLON = 10, SEMICOLON = 11, QUESTION = 12, DASH = 59 };

    // index and words: the dictionary, rules: the spelling rules. All three stay in flash
    void begin(const uint32_t* index, size_t indexBytes, const uint8_t* words, size_t wordsBytes, const uint8_t* rules, size_t rulesBytes);

    // One byte per phoneme, with SPACE between words
    std::string pronounce(const std::string& text) const;

    // Length of the first piece of the phonemes: whole sentences if possible, and no longer than most
    static size_t pieceLength(const std::string& sounds, size_t most);

private:
    struct Word {
        std::string text;     // Empty for punctuation
        uint8_t mark;         // The punctuation, or 0
    };
    enum Next { NOTHING, CONSONANT, VOWEL }; // The sound that follows a word
    enum Tag : uint8_t { ANY_TAG = 0, VERB, NOUN, ADJ, ADV, PAST, LAST };

    const uint32_t* _index = nullptr;
    size_t _blocks = 0;
    const uint8_t* _words = nullptr;
    const uint8_t* _wordsEnd = nullptr;
    const uint8_t* _rules = nullptr;
    size_t _ruleCount = 0;

    static Tag guessTag(const std::string& before, const std::string& after);
    std::vector<Word> split(const std::string& text) const;
    std::string sayWord(const std::vector<Word>& words, size_t i, Next next) const;
    std::string sayUnknown(const std::string& word, Tag tag) const;
    std::string sayParts(const std::vector<std::string>& parts, Tag tag) const;
    std::string sayLetters(const std::string& word) const;
    std::string fromSpelling(const std::string& word) const;

    bool find(const std::string& word, Tag tag, std::string& sounds) const;     // Exactly this word
    bool findAnyCase(const std::string& word, Tag tag, std::string& sounds) const;
    bool findEnding(const std::string& word, Tag tag, std::string& sounds) const; // Without -s, -ed or -ing
};
