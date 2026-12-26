# Makes speech_data/speech.dat, the data of the robot's own voice (src/RobotVoice.cpp and src/Pronouncer.cpp).
# Only needed to change the voice or the pronunciation of a word; the finished file is in the repository.
#
#   python scripts/make_speech_data.py us_gold.json front_q8.bin model_q8.bin speech_data/speech.dat [--check]
#
# speech_data/README.md says where the three inputs come from. --check also measures how well the spelling rules
# pronounce words they have not seen (takes a minute longer).
import collections
import json
import math
import random
import struct
import sys

# The voice knows a phoneme by its number, which is the position in this list plus 3
PHONEMES = ' !"(),.:;?AIOTWYbdfhijklmnpstuvwzæðŋɐɑɔəɛɜɡɪɹʃʊʌʒʤʧˈˌθᵊᵻ—“”'
ID = {p: i + 3 for i, p in enumerate(PHONEMES)}
VOWELS = set("AIOWYaiuæɐɑɔəɛɜɪʊʌᵊᵻ")
TAGS = {"VERB": 1, "NOUN": 2, "ADJ": 3, "ADV": 4, "VBD": 5, "None": 6}  # The same numbers as in Pronouncer.cpp

# Words the dictionary does not have, or not the way the robot needs them
EXTRA = {
    "wifi": "wˈIfˌI", "WiFi": "wˈIfˌI", "Google": "ɡˈuɡᵊl", "google": "ɡˈuɡᵊl", "Groq": "ɡɹˈɑk", "ChatGPT": "ʧˌætʤˌipˌitˈi",
    "Arduino": "ɑɹdwˈinO", "Raspberry": "ɹˈæzbˌɛɹi", "Bluetooth": "blˈutˌuθ", "Instagram": "ˈɪnstəɡɹˌæm", "TikTok": "tˈɪktˌɑk",
    "WhatsApp": "wˈʌtsˌæp", "iPhone": "ˈIfˌOn", "Android": "ˈændɹˌYd", "Netflix": "nˈɛtflˌɪks", "Pikachu": "pˈikəʧˌu",
    "Minecraft": "mˈInkɹˌæft", "Spiderman": "spˈIdəɹmˌæn", "Tyrannosaurus": "təɹˌænəsˈɔɹəs", "Mozart": "mˈOtsˌɑɹt",
    "Messi": "mˈɛsi", "Ronaldo": "ɹənˈɑldO", "Olivia": "Olˈɪviə", "Mohamed": "mOhˈɑmɪd", "Priya": "pɹˈijə", "Chen": "ʧˈɛn",
    "Sri": "ʃɹˌi", "Lanka": "lˈɑŋkə", "Lankan": "lˈɑŋkən", "Sinhala": "sˈɪnhələ", "Kavishka": "kəvˈɪʃkə", "Dulshan": "dˈʊlʃən",
    "Galle": "ɡˈɑl", "Jaffna": "ʤˈæfnə", "Negombo": "nəɡˈɑmbO", "Kalutara": "kəlˈuTəɹə", "Panadura": "pˌɑnədˈʊɹə",
    "Matara": "mˈɑTəɹə", "Kurunegala": "kˌʊɹunˈAɡələ", "Anuradhapura": "ˌʌnuɹˌɑdəpˈʊɹə", "Trincomalee": "tɹˌɪŋkəməlˈi",
    "Batticaloa": "bˌæTɪkəlˈOə", "Ratnapura": "ɹˌɑtnəpˈʊɹə", "Badulla": "bədˈʊlə", "Nuwara": "nˈuwəɹə", "Eliya": "ˈɛlijə",
    "Moratuwa": "mˌɔɹətˈuwə", "Gampaha": "ɡˈʌmpəhə", "Sigiriya": "sˈiɡɪɹˌijə", "kottu": "kˈɑtu",
    "rupee": "ɹˈupi", "rupees": "ɹˈupiz", "haha": "hɑhˈɑ", "hehe": "hihˈi", "aww": "ˈɔ", "ooh": "ˈu", "boop": "bˈup",
    "versus": "vˈɜɹsəs", "kilobyte": "kˈɪləbˌIt", "gigabyte": "ɡˈɪɡəbˌIt", "megabyte": "mˈɛɡəbˌIt",
    "gigabytes": "ɡˈɪɡəbˌIts", "megabytes": "mˈɛɡəbˌIts", "kilobytes": "kˈɪləbˌIts",
}


def encode(text):
    return bytes(ID[p] for p in text.replace("ɾ", "T").replace("ʔ", "t"))


# ---------------------------------------------------------------- dictionary

BLOCK = 16


def value_bytes(value):
    if isinstance(value, str):
        return encode(value)
    data = encode(value["DEFAULT"])
    for tag, number in TAGS.items():
        if value.get(tag) and value[tag] != value["DEFAULT"]:
            data += bytes([0x80 | number]) + encode(value[tag])
    return data


def pack_dictionary(words):
    keys = sorted(words, key=lambda w: w.encode())
    blob, index, last = bytearray(), [], b""
    for i, key in enumerate(keys):
        k, v = key.encode(), value_bytes(words[key])
        shared = 0
        if i % BLOCK == 0:
            index.append(len(blob))
        else:
            while shared < min(len(k), len(last)) and k[shared] == last[shared]:
                shared += 1
        blob += bytes([shared, len(k) - shared]) + k[shared:] + bytes([len(v)]) + v
        last = k
    return index, bytes(blob)


# ---------------------------------------------------------------- spelling rules
# Every letter becomes 0 to 2 sounds. Which ones depends on the letters around it, looked at in the order below:
# the letter itself, then one more neighbour at a time. A longer context is only kept if it changes the answer.

CONTEXT = [0, 1, -1, 2, -2, 3, -3, 4, -4]
MIN_SEEN = 3


def sounds(text):  # A stress mark belongs to the sound after it
    out, mark = [], ""
    for p in text.replace("ɾ", "T").replace("ʔ", "t"):
        if p in "ˈˌ":
            mark = p
        else:
            out.append(mark + p)
            mark = ""
    return tuple(out)


def align(word, snd, score):
    best = {0: (0.0, None)}
    history = []
    for i, letter in enumerate(word):
        now = {}
        for used, (s, _) in best.items():
            for n in range(3):
                if used + n <= len(snd):
                    t = s + score(letter, snd[used:used + n], i / len(word), used / len(snd))
                    if used + n not in now or t > now[used + n][0]:
                        now[used + n] = (t, n)
        history.append(now)
        best = now
    if len(snd) not in best:
        return None
    parts, used = [], len(snd)
    for now in reversed(history):
        n = now[used][1]
        parts.append(snd[used - n:used])
        used -= n
    return parts[::-1]


def learn_rules(pairs):
    rnd = random.Random(1)
    sample = rnd.sample(pairs, min(12000, len(pairs)))
    plain = lambda s: tuple(x.strip("ˈˌ") for x in s)
    score = lambda c, s, a, b: -3 * abs(a - b) - (0.7 if len(s) == 2 else 0) - (1.5 if s and (c in "aeiouy") != (plain(s)[-1] in VOWELS) else 0) - (0.5 if not s else 0)
    for _ in range(5):
        count = collections.defaultdict(collections.Counter)
        for w, s in sample:
            for c, part in zip(w, align(w, s, score) or ()):
                count[c][plain(part)] += 1
        logs = {c: (sum(k.values()), k) for c, k in count.items()}
        score = lambda c, s, a, b, logs=logs: math.log((logs[c][1].get(plain(s), 0) + 0.01) / (logs[c][0] + 1)) if c in logs else -9

    letters = []
    for w, s in pairs:
        parts = align(w, s, score)
        if parts:
            padded = "####" + w + "####"
            for i, part in enumerate(parts):
                letters.append(("".join(padded[i + 4 + d] for d in CONTEXT), part))
    rules, known = {}, {"": None}
    for depth in range(1, len(CONTEXT) + 1):
        count = collections.defaultdict(collections.Counter)
        for context, part in letters:
            count[context[:depth]][part] += 1
        answers = {}
        for key, seen in count.items():
            before = known.get(key[:-1])
            answer, n = seen.most_common(1)[0]
            if answer != before and (n >= MIN_SEEN or depth == 1) and n > seen.get(before, 0):
                rules[key] = answer
                answers[key] = answer
            else:
                answers[key] = before
        known = answers
    return rules


def spell_out(word, rules):  # The same as Pronouncer::fromSpelling()
    padded, out = "####" + word + "####", []
    for i in range(len(word)):
        context = "".join(padded[i + 4 + d] for d in CONTEXT)
        for depth in range(len(CONTEXT), 0, -1):
            if context[:depth] in rules:
                out += rules[context[:depth]]
                break
    return out


def pack_rules(rules):
    data = bytearray()
    for key in sorted(rules, key=lambda k: k.encode().ljust(len(CONTEXT), b"\0")):
        data += key.encode().ljust(len(CONTEXT), b"\0") + encode("".join(rules[key])).ljust(4, b"\0")
    return bytes(data)


def training_pairs(gold):
    pairs = []
    for w, v in gold.items():
        text = v if isinstance(v, str) else v["DEFAULT"]
        if w.isalpha() and w.isascii() and 1 < len(w) and w[1:] == w[1:].lower() and text and any(p in VOWELS for p in text):
            pairs.append((w.lower(), sounds(text)))
    return pairs


def check(pairs):
    random.Random(2).shuffle(pairs)
    test, train = pairs[:4000], pairs[4000:]
    rules = learn_rules(train)
    bare = lambda s: [x.strip("ˈˌ").replace("ᵻ", "ə").replace("ᵊ", "ə").replace("ɪ", "ə") for x in s]
    right = sum(bare(spell_out(w, rules)) == bare(s) for w, s in test)
    print(f"unknown words: {100 * right / len(test):.0f}% completely right, for example", [(w, "".join(spell_out(w, rules))) for w, _ in test[:6]])


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    gold = json.load(open(args[0], encoding="utf8"))
    pairs = training_pairs(gold)
    if "--check" in sys.argv:
        check(list(pairs))
    rules = learn_rules(pairs)
    index, words = pack_dictionary({**gold, **EXTRA})
    parts = [struct.pack(f"<{len(index)}I", *index), words, pack_rules(rules), open(args[1], "rb").read(), open(args[2], "rb").read()]
    head = 16 + 8 * len(parts)
    body, table = bytearray(), b""
    for p in parts:
        body += b"\0" * (-(head + len(body)) % 16)
        table += struct.pack("<II", head + len(body), len(p))
        body += p
    data = b"R21VOICE" + struct.pack("<II", 1, head + len(body)) + table + bytes(body)
    open(args[3], "wb").write(data)
    print(f"{len(gold) + len(EXTRA)} words {len(words) + len(parts[0])} bytes, {len(rules)} spelling rules {len(parts[2])} bytes, total {len(data)} bytes")


if __name__ == "__main__":
    main()
