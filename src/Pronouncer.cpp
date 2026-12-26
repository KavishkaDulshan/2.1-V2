#include "Pronouncer.h"

#include <ctype.h>
#include <string.h>

using std::string;
using std::vector;

// --- PHONEMES ---
// The numbers are positions in PHONEMES in scripts/make_speech_data.py. Only the ones the rules need have a name
namespace {
enum : char {
    AY = 14, FLAP = 16, D = 20, F = 21, K = 25, L = 26, M = 27, N = 28, P = 29, S = 30, T = 31, U = 32, V = 33, Z = 35,
    TH_SOFT = 37, NG = 38, SHORT_A = 39, SCHWA = 42, SMALL_I = 46, R = 47, SH = 48, SMALL_U = 49, ZH = 51, J = 52, CH = 53,
    PRIMARY = 54, SECONDARY = 55, TH = 56, WEAK = 57, WEAK_I = 58, LETTER_A = 13
};

bool isVowel(char p) {
    return p == 13 || p == 14 || p == 15 || p == 17 || p == 18 || p == 23 || p == 32 || p == 36 ||
           (p >= 39 && p <= 44) || p == 46 || p == 49 || p == 50 || p == 57 || p == 58;
}
bool isDiphthong(char p) { return (p >= 13 && p <= 15) || p == 17 || p == 18 || p == J || p == CH; }
bool has(const string& s, char p) { return s.find(p) != string::npos; }
bool isIn(char p, std::initializer_list<char> list) {
    for (char x : list) if (x == p) return true;
    return false;
}

// Puts a stress mark in front of the first vowel
string stressFirstVowel(string s, char mark) {
    for (size_t i = 0; i < s.size(); i++) if (isVowel(s[i])) return s.insert(i, 1, mark);
    return s;
}

string replaceAll(string s, char from, char to) {
    for (char& p : s) if (p == from) p = to;
    return s;
}

// Makes a word less important: the main stress becomes a side stress
string weaken(const string& s) {
    if (!has(s, PRIMARY)) return s;
    string out;
    for (char p : s) if (p != SECONDARY) out += p == PRIMARY ? (char)SECONDARY : p;
    return out;
}

string emphasize(const string& s) {
    if (has(s, PRIMARY)) return s;
    return has(s, SECONDARY) ? replaceAll(s, SECONDARY, PRIMARY) : stressFirstVowel(s, PRIMARY);
}

// --- ENDINGS ---
string withS(const string& s) {
    if (isIn(s.back(), {P, T, K, F, TH})) return s + (char)S;
    if (isIn(s.back(), {S, Z, SH, ZH, CH, J})) return s + (char)WEAK_I + (char)Z;
    return s + (char)Z;
}

bool isFlapped(const string& s) { // American: the T in "getting" sounds almost like a D
    return s.size() > 1 && s.back() == T && (isVowel(s[s.size() - 2]) || s[s.size() - 2] == R) && !isIn(s[s.size() - 2], {WEAK, WEAK_I});
}

string withEd(const string& s) {
    if (isIn(s.back(), {P, K, F, TH, SH, S, CH})) return s + (char)T;
    if (s.back() == D) return s + (char)WEAK_I + (char)D;
    if (s.back() != T) return s + (char)D;
    return (isFlapped(s) ? s.substr(0, s.size() - 1) + (char)FLAP : s) + (char)WEAK_I + (char)D;
}

string withIng(const string& s) {
    return (isFlapped(s) ? s.substr(0, s.size() - 1) + (char)FLAP : s) + (char)SMALL_I + (char)NG;
}

// --- TEXT ---
bool isLetter(char c) { return isalpha((unsigned char)c); }
bool isDigit(char c) { return isdigit((unsigned char)c); }
bool isUpper(const string& s) {
    bool any = false;
    for (char c : s) {
        if (islower((unsigned char)c)) return false;
        if (isLetter(c)) any = true;
    }
    return any;
}
bool isSpelled(const string& s) { // A-M
    for (size_t i = 0; i < s.size(); i++) if (i % 2 ? s[i] != '-' : !isupper((unsigned char)s[i])) return false;
    return s.size() > 2 && s.size() % 2;
}
string lower(string s) { for (char& c : s) c = tolower((unsigned char)c); return s; }
string capital(string s) { s = lower(s); if (!s.empty()) s[0] = toupper((unsigned char)s[0]); return s; }
bool endsWith(const string& s, const char* end) {
    size_t n = strlen(end);
    return s.size() >= n && s.compare(s.size() - n, n, end) == 0;
}
// list: words with a space before and after each
bool inList(const string& word, const char* list) {
    return !word.empty() && strstr(list, (" " + word + " ").c_str()) != nullptr;
}

// --- NUMBERS ---
const char* const ONES[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve", "thirteen",
                            "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
const char* const TENS[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};

string cardinal(uint64_t n) {
    static const struct { uint64_t value; const char* name; } STEPS[] = {
        {1000000000000ULL, "trillion"}, {1000000000ULL, "billion"}, {1000000ULL, "million"}, {1000ULL, "thousand"}, {100ULL, "hundred"}};
    for (const auto& step : STEPS) {
        if (n < step.value) continue;
        string s = cardinal(n / step.value) + " " + step.name;
        return n % step.value ? s + " " + cardinal(n % step.value) : s;
    }
    if (n < 20) return ONES[n];
    return n % 10 ? string(TENS[n / 10]) + " " + ONES[n % 10] : TENS[n / 10];
}

string digits(const string& s, const char* zero) {
    string out;
    for (char c : s) if (isDigit(c)) out += (out.empty() ? "" : " ") + string(c == '0' ? zero : ONES[c - '0']);
    return out;
}

string whole(const string& s) { // Any row of digits
    if (s.size() > 15 || (s.size() > 1 && s[0] == '0')) return digits(s, "zero");
    return cardinal(strtoull(s.c_str(), nullptr, 10));
}

string year(int n) {
    if (n % 1000 < 10) return cardinal(n);
    if (n % 100 == 0) return cardinal(n / 100) + " hundred";
    return cardinal(n / 100) + (n % 100 < 10 ? " oh " : " ") + cardinal(n % 100);
}

string ordinal(const string& number) {
    static const char* const IRREGULAR[][2] = {{"one", "first"}, {"two", "second"}, {"three", "third"}, {"five", "fifth"}, {"eight", "eighth"}, {"nine", "ninth"}, {"twelve", "twelfth"}};
    size_t at = number.rfind(' ');
    at = at == string::npos ? 0 : at + 1;
    string last = number.substr(at);
    for (const auto& pair : IRREGULAR) if (last == pair[0]) return number.substr(0, at) + pair[1];
    if (last.back() == 'y') return number.substr(0, number.size() - 1) + "ieth";
    return number + "th";
}

struct Unit { const char* text; const char* one; const char* many; };
const Unit UNITS[] = { // Only after a number
    {"km/h", "kilometer per hour", "kilometers per hour"}, {"m/s", "meter per second", "meters per second"}, {"mph", "mile per hour", "miles per hour"},
    {"km", "kilometer", "kilometers"}, {"cm", "centimeter", "centimeters"}, {"mm", "millimeter", "millimeters"}, {"m", "meter", "meters"},
    {"kg", "kilogram", "kilograms"}, {"g", "gram", "grams"}, {"ml", "milliliter", "milliliters"}, {"L", "liter", "liters"},
    {"ft", "foot", "feet"}, {"lbs", "pound", "pounds"}, {"min", "minute", "minutes"}, {"s", "second", "seconds"}, {"h", "hour", "hours"},
    {"GB", "gigabyte", "gigabytes"}, {"MB", "megabyte", "megabytes"}, {"KB", "kilobyte", "kilobytes"}, {"MHz", "megahertz", "megahertz"},
    {"C", "degree celsius", "degrees celsius"}, {"F", "degree fahrenheit", "degrees fahrenheit"}, {"%", "percent", "percent"}};
} // namespace

// Words and punctuation. Numbers and signs become words here
vector<Pronouncer::Word> Pronouncer::split(const string& t) const {
    vector<Word> out;
    auto mark = [&](uint8_t m) {
        if (!out.empty() && out.back().text.empty()) return; // Never two in a row
        if (out.empty()) return;
        out.push_back({"", m});
    };
    auto say = [&](const string& words) {
        for (size_t from = 0; from < words.size();) {
            size_t to = words.find(' ', from);
            if (to == string::npos) to = words.size();
            if (to > from) out.push_back({words.substr(from, to - from), 0});
            from = to + 1;
        }
    };
    auto at = [&](size_t i) { return i < t.size() ? t[i] : '\0'; };
    auto betweenNumbers = [&](size_t i) { // As in "10 / 2"
        return i > 1 && t[i - 1] == ' ' && isDigit(t[i - 2]) && at(i + 1) == ' ' && isDigit(at(i + 2));
    };
    auto wordAt = [&](size_t i, const char* w) { // The word w and nothing longer
        size_t n = strlen(w);
        return t.compare(i, n, w) == 0 && !isLetter(at(i + n)) && !isDigit(at(i + n));
    };

    for (size_t i = 0; i < t.size();) {
        char c = t[i];

        if (isDigit(c) || (c == '.' && isDigit(at(i + 1)) && (i == 0 || t[i - 1] == ' '))) {
            size_t start = i;
            string number, fraction;
            while (isDigit(at(i)) || (at(i) == ',' && isDigit(at(i + 1)) && isDigit(at(i + 2)) && isDigit(at(i + 3)) && !isDigit(at(i + 4)) && !number.empty())) {
                if (t[i] != ',') number += t[i];
                i++;
            }
            bool hasComma = i - start != number.size();
            if (at(i) == '.' && isDigit(at(i + 1))) for (i++; isDigit(at(i)); i++) fraction += t[i];
            char before = start > 0 ? t[start - 1] : ' ';
            bool isMoney = before == '$';

            if (before == '-') {
                char earlier = start > 1 ? t[start - 2] : ' ';
                if (isDigit(earlier)) say("to");                // 5-10
                else if (!isLetter(earlier)) say("minus");
            }
            if (!isMoney && fraction.empty() && at(i) == ':' && isDigit(at(i + 1)) && isDigit(at(i + 2)) && !isDigit(at(i + 3))) { // 7:30
                string minutes = t.substr(i + 1, 2);
                i += 3;
                say(whole(number == "00" ? "0" : number[0] == '0' && number.size() == 2 ? number.substr(1) : number));
                size_t next = i;
                while (at(next) == ' ') next++;
                bool hasAmPm = isLetter(at(next)) && strchr("aApP", t[next]) && (at(next + 1) == '.' || at(next + 1) == 'M' || at(next + 1) == 'm');
                if (minutes == "00") say(hasAmPm ? "" : "o'clock");
                else say(minutes[0] == '0' ? "oh " + whole(minutes.substr(1)) : whole(minutes));
            } else if (isMoney) {
                bool hasCents = fraction.size() == 2 && fraction != "00";
                string more; // "$5 million"
                for (const char* big : {" million", " billion", " thousand"}) if (t.compare(i, strlen(big), big) == 0) { more = big; i += more.size(); }
                say(whole(number.empty() ? "0" : number) + (!fraction.empty() && !hasCents && fraction != "00" ? " point " + digits(fraction, "zero") : "") + more);
                say(number == "1" && more.empty() ? "dollar" : "dollars");
                if (hasCents) say("and " + cardinal(atoi(fraction.c_str())) + " cents");
            } else {
                string suffix;
                for (const char* s : {"st", "nd", "rd", "th", "s"}) if (suffix.empty() && fraction.empty() && wordAt(i, s)) suffix = s;
                int value = number.size() == 4 && !hasComma && fraction.empty() ? atoi(number.c_str()) : 0;
                string words = value >= 1100 ? year(value) : number.empty() ? "" : whole(number);
                if (!fraction.empty()) words += (words.empty() ? "point " : " point ") + digits(fraction, "zero");
                if (suffix == "s" && (value >= 1100 || number.size() == 2)) { // The 1990s
                    words = words.back() == 'y' ? words.substr(0, words.size() - 1) + "ies" : words + "s";
                    i++;
                } else if (!suffix.empty() && suffix != "s") {
                    words = ordinal(words);
                    i += 2;
                }
                say(words);
                size_t unit = at(i) == ' ' ? i + 1 : i;
                for (const Unit& u : UNITS) {
                    bool isSign = !isLetter(u.text[0]);
                    if (!(isSign ? t.compare(unit, strlen(u.text), u.text) == 0 : wordAt(unit, u.text))) continue;
                    if (unit != i && strlen(u.text) == 1 && !isSign && !strchr("CFL", u.text[0])) continue; // "2 m" may also be a letter
                    say(number == "1" && fraction.empty() ? u.one : u.many);
                    i = unit + strlen(u.text);
                    break;
                }
            }
            continue;
        }

        if (isLetter(c)) {
            size_t start = i;
            // a.m., U.S., e.g.
            size_t dots = i;
            while (isLetter(at(dots)) && at(dots + 1) == '.') dots += 2;
            if (dots - i >= 4 && !isLetter(at(dots))) {
                string letters;
                for (; i < dots; i += 2) letters += (letters.empty() ? "" : "-") + string(1, toupper((unsigned char)t[i]));
                if (letters == "E-G") say("for example");
                else if (letters == "I-E") say("that is");
                else out.push_back({letters, 0});
                if (at(i) == '\0') mark(PERIOD);
                continue;
            }
            while (isLetter(at(i)) || ((at(i) == '\'' || at(i) == '-') && isLetter(at(i + 1)) && i > start)) i++;
            string word = t.substr(start, i - start);
            bool afterNumber = start > 0 && (isDigit(t[start - 1]) || (start > 1 && t[start - 1] == ' ' && isDigit(t[start - 2])));
            if (afterNumber && inList(lower(word), " am pm ")) word = word[0] == 'a' || word[0] == 'A' ? "A-M" : "P-M";
            else if (!out.empty() && inList(out.back().text, " degrees degree ") && (word == "C" || word == "F")) word = word == "C" ? "celsius" : "fahrenheit";
            else if (at(i) == '.' && inList(word, " Mr Mrs Ms Dr Prof St vs etc ")) {
                bool isEnd = i + 1 >= t.size() || t[i + 1] != ' ';
                i++;
                if (word == "vs") word = "versus";
                else if (word == "St") word = "Saint";
                else if (word == "Ms") word = "Miz";
                out.push_back({word, 0});
                if (isEnd) mark(PERIOD);
                continue;
            } else if (word == "vs") word = "versus";
            out.push_back({word, 0});
            continue;
        }

        i++;
        switch (c) {
            case '.': {
                bool isPause = at(i) == '.';
                while (at(i) == '.') i++;
                size_t next = i;
                while (at(next) == ' ') next++;
                mark(isPause && islower((unsigned char)at(next)) ? COMMA : PERIOD);
                break;
            }
            case '!': case '?':
                while (at(i) == '!' || at(i) == '?') if (t[i++] == '?') c = '?';
                mark(c == '!' ? EXCLAMATION : QUESTION);
                break;
            case ',': mark(COMMA); break;
            case ';': mark(SEMICOLON); break;
            case ':': mark(COLON); break;
            case '(': case ')': mark(COMMA); break;
            case '\n': mark(PERIOD); break;
            case '/':
            case '*':
                if (betweenNumbers(i - 1)) say(c == '/' ? "divided by" : "times");
                break;
            case '-':
                if (betweenNumbers(i - 1)) say("minus");
                else if (at(i) == ' ' || at(i) == '-') {
                    while (at(i) == '-') i++;
                    mark(DASH);
                }
                break;
            case '&': say("and"); break;
            case '+': say("plus"); break;
            case '=': say("equals"); break;
            case '@': say("at"); break;
            case '%': say("percent"); break;
            default: break; // Quotes, brackets, stars and everything else is not spoken
        }
    }
    return out;
}

// --- DICTIONARY ---
void Pronouncer::begin(const uint32_t* index, size_t indexBytes, const uint8_t* words, size_t wordsBytes, const uint8_t* rules, size_t rulesBytes) {
    _index = index;
    _blocks = indexBytes / sizeof(uint32_t);
    _words = words;
    _wordsEnd = words + wordsBytes;
    _rules = rules;
    _ruleCount = rulesBytes / 13;
}

// The words are sorted. Every 16 begin with a complete one, and the others only have what differs from the word before
bool Pronouncer::find(const string& word, Tag tag, string& sounds) const {
    if (word.empty() || _blocks == 0) return false;
    auto compare = [&](const char* key, size_t length) {
        int d = memcmp(key, word.data(), length < word.size() ? length : word.size());
        return d != 0 ? d : (int)length - (int)word.size();
    };
    size_t low = 0, high = _blocks; // The last block that does not begin after the word
    while (high - low > 1) {
        size_t middle = (low + high) / 2;
        const uint8_t* p = _words + _index[middle];
        if (compare((const char*)p + 2, p[1]) <= 0) low = middle;
        else high = middle;
    }

    const uint8_t* p = _words + _index[low];
    string key;
    for (int i = 0; i < 16 && p < _wordsEnd; i++) {
        key.resize(p[0]);
        key.append((const char*)p + 2, p[1]);
        p += 2 + p[1];
        int d = compare(key.data(), key.size());
        if (d > 0) return false;
        if (d == 0) {
            string wanted, normal;
            string* to = &normal;
            for (int k = 1; k <= p[0]; k++) {
                if (p[k] & 0x80) to = (p[k] & 0x7F) == tag ? &wanted : nullptr;
                else if (to) *to += (char)p[k];
            }
            sounds = wanted.empty() ? normal : wanted;
            return !sounds.empty();
        }
        p += 1 + p[0];
    }
    return false;
}

bool Pronouncer::findAnyCase(const string& word, Tag tag, string& sounds) const {
    if (find(word, tag, sounds)) return true;
    string small = lower(word);
    return (small != word && find(small, tag, sounds)) || (capital(word) != word && find(capital(word), tag, sounds));
}

bool Pronouncer::findEnding(const string& word, Tag tag, string& sounds) const {
    size_t n = word.size();
    auto stem = [&](size_t cut, const char* add) { return findAnyCase(word.substr(0, n - cut) + add, tag, sounds); };

    if (n > 2 && word[n - 1] == 's' &&
        ((!endsWith(word, "ss") && stem(1, "")) || (endsWith(word, "'s") && stem(2, "")) ||
         (n > 4 && endsWith(word, "ies") && stem(3, "y")) || (n > 4 && endsWith(word, "es") && !endsWith(word, "ies") && stem(2, "")))) {
        sounds = withS(sounds);
        return true;
    }
    if (n > 3 && word[n - 1] == 'd' &&
        ((!endsWith(word, "dd") && word[n - 2] == 'e' && stem(1, "")) || (n > 4 && endsWith(word, "ed") && !endsWith(word, "eed") && stem(2, "")) ||
         (n > 5 && endsWith(word, "ed") && word[n - 3] == word[n - 4] && stem(3, "")))) {
        sounds = withEd(sounds);
        return true;
    }
    if (n > 4 && endsWith(word, "ing") &&
        ((n > 5 && stem(3, "")) || stem(3, "e") || (n > 5 && word[n - 4] == word[n - 5] && stem(4, "")))) {
        sounds = withIng(sounds);
        return true;
    }
    return false;
}

// --- WORDS THAT ARE NOT IN THE DICTIONARY ---
string Pronouncer::sayLetters(const string& word) const { // TV, USB
    string all, one;
    for (char c : word) if (isLetter(c) && find(string(1, toupper((unsigned char)c)), ANY_TAG, one)) all += weaken(one);
    size_t last = all.rfind(SECONDARY); // The last letter is the loudest
    if (last != string::npos) all[last] = PRIMARY;
    return all;
}

// Every rule has 9 letters to look at (the letter, then one neighbour more at a time) and up to 4 sounds.
// The rule with the longest context wins
string Pronouncer::fromSpelling(const string& word) const {
    static const int CONTEXT[9] = {0, 1, -1, 2, -2, 3, -3, 4, -4};
    const string small = lower(word), padded = "####" + small + "####";
    string out, from; // from: the letter that every sound belongs to
    size_t before = 0; // Where the sounds of the last letter begin
    for (size_t i = 0; i < word.size(); i++) {
        size_t begin = out.size();
        // Of a double letter at least one is heard
        bool isLost = i > 0 && small[i] == small[i - 1] && before == begin && !strchr("aeiou", small[i]);
        for (int depth = isLost ? 1 : 9; depth > 0; depth--) {
            char key[9] = {0};
            for (int k = 0; k < depth; k++) key[k] = padded[i + 4 + CONTEXT[k]];
            size_t low = 0, high = _ruleCount;
            while (low < high) {
                size_t middle = (low + high) / 2;
                if (memcmp(_rules + middle * 13, key, 9) < 0) low = middle + 1;
                else high = middle;
            }
            const uint8_t* rule = _rules + low * 13;
            if (low == _ruleCount || memcmp(rule, key, 9) != 0) continue;
            for (int k = 9; k < 13 && rule[k]; k++) out += (char)rule[k];
            break;
        }
        from.append(out.size() - begin, small[i]);
        before = begin;
    }

    // One main stress. The rules look at every letter alone, so there may be none or several
    size_t stress = out.find(PRIMARY);
    if (stress == string::npos) stress = out.find(SECONDARY);
    if (stress == string::npos) {
        for (stress = 0; stress < out.size() && !isVowel(out[stress]);) stress++;
        if (stress == out.size()) return out;
        out.insert(stress, 1, PRIMARY);
        from.insert(stress, 1, from[stress]);
    }
    for (char& p : out) if (p == PRIMARY) p = SECONDARY;
    out[stress] = PRIMARY;

    // The vowel after it is never a weak one
    static const char STRONG[][2] = {{'a', 36}, {'e', 43}, {'i', SMALL_I}, {'o', 40}, {'u', 50}, {'y', SMALL_I}};
    if (stress + 1 < out.size() && isIn(out[stress + 1], {SCHWA, WEAK, WEAK_I})) {
        for (const auto& strong : STRONG) if (from[stress + 1] == strong[0]) out[stress + 1] = strong[1];
    }
    return out;
}

// "well-known", "WiFi": together one word, with the main stress on the heavier parts
string Pronouncer::sayParts(const vector<string>& parts, Tag tag) const {
    vector<string> said;
    int stressed = 0;
    for (const string& part : parts) {
        string s;
        if (!findAnyCase(part, tag, s) && !findEnding(part, tag, s)) s = sayUnknown(part, tag);
        if (has(s, PRIMARY)) stressed++;
        said.push_back(s);
    }
    while (stressed > ((int)parts.size() + 1) / 2) {
        size_t lightest = 0;
        int least = 1000;
        for (size_t i = 0; i < said.size(); i++) {
            int weight = 0;
            for (char p : said[i]) weight += isDiphthong(p) ? 2 : 1;
            if (has(said[i], PRIMARY) && weight < least) {
                least = weight;
                lightest = i;
            }
        }
        said[lightest] = weaken(said[lightest]);
        stressed--;
    }
    string all;
    for (const string& s : said) all += s;
    return all;
}

string Pronouncer::sayUnknown(const string& word, Tag tag) const {
    static const struct { const char* text; const char sounds[3]; } CONTRACTIONS[] = {
        {"n't", {WEAK, N, T}}, {"'ll", {SCHWA, L, 0}}, {"'ve", {SCHWA, V, 0}}, {"'re", {SCHWA, R, 0}}, {"'d", {D, 0, 0}}, {"'m", {M, 0, 0}}, {"'s", {Z, 0, 0}}};
    size_t cut = word.find('-');
    if (cut != string::npos) {
        vector<string> parts;
        for (size_t from = 0; from <= word.size(); from = cut + 1) {
            cut = word.find('-', from);
            if (cut == string::npos) cut = word.size();
            if (cut > from) parts.push_back(word.substr(from, cut - from));
        }
        return sayParts(parts, tag);
    }
    for (const auto& c : CONTRACTIONS) {
        if (!endsWith(word, c.text) || word.size() == strlen(c.text)) continue;
        string base = word.substr(0, word.size() - strlen(c.text)), s;
        if (!findAnyCase(base, tag, s)) s = sayUnknown(base, tag);
        if (strcmp(c.text, "'s") == 0) return withS(s);
        for (char p : c.sounds) if (p) s += p;
        return s;
    }

    string letters;
    for (char c : word) if (isLetter(c)) letters += c;
    if (letters.empty()) return "";
    if (letters.size() > 2 && letters.back() == 's' && isUpper(letters.substr(0, letters.size() - 1))) return withS(sayLetters(letters.substr(0, letters.size() - 1))); // TVs
    bool hasVowel = lower(letters).find_first_of("aeiouy") != string::npos;
    if ((isUpper(letters) && letters.size() < 5) || !hasVowel) return sayLetters(letters);

    // SmartHome
    for (size_t i = 1; i < letters.size(); i++) {
        if (islower((unsigned char)letters[i - 1]) && isupper((unsigned char)letters[i])) return sayParts({letters.substr(0, i), letters.substr(i)}, tag);
    }
    return fromSpelling(letters);
}

// --- ONE WORD IN ITS SENTENCE ---
// Which pronunciation of a word like "live" or "read" fits, judged by its neighbours
Pronouncer::Tag Pronouncer::guessTag(const string& before, const string& after) {
    if (inList(before, " have has had i've you've we've they've been was were is are be got get he she it ")) return PAST;
    if (inList(before, " to will would can could should must may might shall do does did don't doesn't didn't can't won't wouldn't couldn't shouldn't cannot "
                       "i you we they who let's please not never always often just also i'll you'll we'll they'll it'll ")) return VERB;
    if (inList(before, " the a an my your his her its our their this that these those some any no every each of for in on with from good great new one ")) return NOUN;
    if (inList(after, " the a an my your me you him her it us them this that ")) return VERB;
    return ANY_TAG;
}

string Pronouncer::sayWord(const vector<Word>& words, size_t i, Next next) const {
    const string& word = words[i].text;
    const string small = lower(word);
    const string before = i > 0 ? lower(words[i - 1].text) : "", after = i + 1 < words.size() ? lower(words[i + 1].text) : "";
    const bool isLast = after.empty();

    // The small words change with the sound that follows
    if (isSpelled(word)) return sayLetters(word);
    if (small == "a") return isLast ? string{PRIMARY, LETTER_A} : string{SHORT_A};
    if (small == "an") return {SHORT_A, N};
    if (word == "I") return {SECONDARY, AY};
    if (small == "am" && !isLast) return {SHORT_A, M};
    if (small == "the") return {TH_SOFT, next == VOWEL ? (char)23 : (char)SCHWA};
    if (small == "to" && !isLast) return {T, next == VOWEL ? (char)SMALL_U : (char)SCHWA};
    if (small == "in") return isLast ? string{PRIMARY, SMALL_I, N} : string{SMALL_I, N};

    Tag tag = guessTag(before, after);
    if (small == "used" && after == "to") tag = PAST;
    if (small == "live" && inList(after, " in on at with near here there together for under without by ")) tag = VERB;
    if (small == "close" && tag == NOUN) tag = ANY_TAG;

    string s;
    if (small == "that" && before.empty()) return {TH_SOFT, PRIMARY, 36, T};
    if (isLast) { // "Yes, I can."
        string normal;
        if (find(small, LAST, s) && find(small, ANY_TAG, normal) && s != normal) return s;
    }
    bool isShouted = word.size() > 1 && isUpper(word);
    if (isShouted) {
        if (find(word, tag, s)) return emphasize(s);
        if (word.size() > 1 && find(small, tag, s)) return emphasize(s);
        if (word.size() > 4 && findEnding(small, tag, s)) return emphasize(s);
        return sayUnknown(word, tag);
    }
    if (!findAnyCase(word, tag, s) && !findEnding(word, tag, s)) return sayUnknown(word, tag);
    // A capital letter gives a word without any stress a little
    if (word != small && !has(s, PRIMARY) && !has(s, SECONDARY)) s = stressFirstVowel(s, SECONDARY);
    return s;
}

string Pronouncer::pronounce(const string& text) const {
    vector<Word> words = split(text);
    vector<string> said(words.size());
    Next next = NOTHING;
    for (size_t i = words.size(); i-- > 0;) { // Backwards, because a word depends on the next sound
        if (words[i].text.empty()) {
            next = NOTHING;
            continue;
        }
        said[i] = sayWord(words, i, next);
        for (char p : said[i]) {
            if (p == PRIMARY || p == SECONDARY) continue;
            next = isVowel(p) ? VOWEL : CONSONANT;
            break;
        }
    }
    string all;
    for (size_t i = 0; i < words.size(); i++) {
        bool isMark = words[i].text.empty();
        if (!isMark && said[i].empty()) continue;
        if (!all.empty() && (!isMark || words[i].mark == DASH)) all += (char)SPACE;
        all += isMark ? string(1, (char)words[i].mark) : said[i];
    }
    return all;
}

size_t Pronouncer::pieceLength(const string& sounds, size_t most) {
    if (sounds.size() <= most) return sounds.size();
    size_t sentence = 0, pause = 0, word = 0;
    for (size_t i = 1; i <= most; i++) {
        if (sounds[i] != SPACE) continue;
        char before = sounds[i - 1];
        if (isIn(before, {PERIOD, QUESTION, EXCLAMATION})) sentence = i;
        else if (isIn(before, {COMMA, SEMICOLON, COLON, DASH})) pause = i;
        else word = i;
    }
    return sentence ? sentence : pause ? pause : word ? word : most;
}
