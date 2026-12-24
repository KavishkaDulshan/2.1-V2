# Keyword detection: findings and plan

Updated on 23 December 2026 after testing MultiNet7 on the robot. The Edge Impulse and microWakeWord figures come from a PC. The MultiNet7 figures come from the robot itself, with the same audio files sent over USB. One short test used a real voice through the robot's microphone (section 4).

## 1. The decision

**Replace Edge Impulse with Espressif's MultiNet7. Keep retraining as the fallback.** The first speaking test supports this, but it was short and had one speaker. False triggers in normal use still have to be counted, in stage 2.

- The real problem is how little speech the current model has heard, not Edge Impulse itself. Training a different kind of network on the same data did not help (section 3).
- MultiNet7 is already trained on a large amount of English speech. You type each phrase as text, so it needs no recordings and no training.
- It fits this project and runs next to the screen, Wi-Fi and weather.
- On the robot it had no false triggers in 2.7 hours of non-stop speech, and heard 91 to 100% of the phrases from British and non-native voices.
- Espressif's library has two memory bugs that make it unsafe to use as it is. Both are fixed on the test branch (section 4).

## 2. What is wrong today

### The model learned one voice

Detection with the current firmware rule:

| Voice | hey two point one | guard my desk | go to sleep |
| :--- | ---: | ---: | ---: |
| Your own test clips | 86% | 77% | 85% |
| Your clips, pitch and speed 25% higher | 49% | 9% | 38% |
| 904 synthetic US English voices | 25% | 34% | 51% |

On 5.4 hours of audiobook speech from 40 people it triggered falsely **552 times an hour**. This is non-stop talking, so a normal room will be lower.

### Why

| Class | Clips | Minutes | Edge Impulse suggests [1] |
| :--- | ---: | ---: | ---: |
| wake_word | 246 | 6.2 | 10 or more |
| cmd_guard | 148 | 3.7 | 10 or more |
| cmd_sleep | 198 | 4.9 | 10 or more |
| unknown | 318 | 7.9 | 10 or more |
| **noise** | **2** | **0.05** | 10 or more |

- **One speaker in every class**, including `unknown`. The model has never heard anyone else.
- **One window decides.** A single score of 0.60 triggers an action.
- **The volume check loses real commands.** It looks only at the last 0.5 s, so a phrase that ends just before that is ignored.
- **The robot listens to itself** while it speaks and while it records a question.

### Unused chip speed

The boot log shows the CPU at 160 MHz. The ESP32-S3 can run at 240 MHz, and Espressif's speed figures assume that.

## 3. The options compared

### Ready-made models show what enough training data does

Measured on the same 5.4 hours of speech. Each model listens for its own phrase, so this compares engines, not your phrases.

| Model | False triggers | British voices | Non-native voices |
| :--- | ---: | ---: | ---: |
| Your current model | 552/h | 22 to 79%\* | 38 to 98%\* |
| microWakeWord "Hey Jarvis" | 0/h | 99% | 92% |
| microWakeWord "Okay Nabu" | 0/h | 70% | 74% |
| microWakeWord "Alexa" | 0.2/h | 99% | 93% |
| microWakeWord "Hey Mycroft" | 0.6/h | 100% | 80% |

\* Range over your three phrases, scored every 0.25 s. The high values come with the high false-trigger rate.

### The training tool makes little difference

I trained both kinds of network on your three phrases with identical data: your clips, 709 synthetic voices, other people's speech and noise. Thresholds were set for under 1 false trigger an hour. Results are wake / guard / sleep:

| Network | Your voice | Unseen non-native voices |
| :--- | ---: | ---: |
| Edge Impulse style (MFCC, 3 convolution layers) | 100 / 100 / 98% | 70 / 68 / 86% |
| microWakeWord style (streaming) | 91 / 89 / 96% | 33 / 50 / 64% |

This was one quick attempt with little tuning. It does show that changing tools will not fix the problem without much more data.

### Summary

| | Training needed | Other voices | Fits this project |
| :--- | :--- | :--- | :--- |
| **MultiNet7** (Espressif) | None, phrases are typed | Trained for general English. 97% of commands in quiet and 91% with other speech, at 3 m [2] | Yes, with ESP-SR 1.9.2 |
| **WakeNet9** (Espressif) | None, but only fixed wake words | Good | Yes. "Hi ESP", "Jarvis", "Computer", "Sophia", "Mycroft", "Hey Willow" are free. A custom phrase is a paid service [3] |
| **microWakeWord** | Thousands of synthetic clips, a large speech collection and a GPU | Good in the ready-made models | Yes, but the feature code has to be ported from ESPHome |
| **Edge Impulse** | 20 to 30 real people plus synthetic voices | Depends on your data | Already in place |

### Does MultiNet7 fit?

| | Needs | Available |
| :--- | ---: | ---: |
| ESP-IDF | 4.4 or newer (ESP-SR 1.9.2) | 4.4.7 |
| Model storage | 2,761 KB | Unused flash, or the `model` partition (section 4) |
| PSRAM | about 2.9 MB [2] | 8 MB, about 1.2 MB used by buffers and sprites |
| Internal RAM | about 18 KB [2] | Removing the Edge Impulse buffer frees 48 KB |
| CPU | 11 ms of every 32 ms at 240 MHz [2] | One core at 160 MHz today |

- The licence is free for use on Espressif chips.
- Espressif documents MultiNet for use after a wake word. The open-source xiaozhi-esp32 project runs it all the time as a custom wake word [4], so that works in practice, but Espressif publishes no false-trigger figures for it.
- ESP-SR 1.9.2 is from September 2024. Later versions need ESP-IDF 5, which would be a much larger upgrade.

## 4. MultiNet7 on the robot

### Accuracy

Cut-off 0.08, with extra pronunciations such as "he two point one". The settings were chosen on other recordings. Two exceptions flatter the figures a little: your clips were also used for the first look at the cut-off, and some of the other voices for choosing the extra pronunciations.

| Voice | Clips | hey two point one | guard my desk | go to sleep |
| :--- | ---: | ---: | ---: | ---: |
| You | 118 | 86 to 91% | 100% | 90 to 93% |
| British, synthetic | 120 | 94% | 100% | 93% |
| Non-native, synthetic | 120 | 91% | 94% | 95% |

- **False triggers: 0 in 2.7 hours** of non-stop speech from 20 people. The true rate is therefore probably no more than about 1 an hour. The current model triggers 552 times an hour on this kind of speech.
- **Similar phrases still trigger it:** "going to sleep late" 13 of 15 times, "go to sheep" 12 of 19, "hey, two coins on" 14 of 23, "card, my desk" 9 of 17. "Go to work", "guard my door", "hey there" and "hey Tony" never did.

### Live test through the microphone

You spoke the three phrases in random order for about 90 seconds, with both models listening. The order was not written down, so there is no exact detection rate.

| | MultiNet7 | Edge Impulse |
| :--- | ---: | ---: |
| Detections | 22 | 15 |
| Both models heard the same phrase | 8 | 8 |
| The models heard different phrases at the same moment | 4 | 4 |
| Only this model heard something | 10 | 3 |

- In three of the four conflicts, Edge Impulse reported the wake word where MultiNet7 heard "guard my desk".
- During the one voice chat, speech-to-text wrote "Hey 2.1, guard my disk", which matches what both models heard.
- In the 19 minutes before the speaking, neither model triggered. The room may simply have been quiet.
- **Both models together are too much for core 0.** During continuous sound MultiNet7 needed up to 35 ms for every 32 ms of sound, so it fell behind and lost some audio. The task watchdog printed 12 warnings, but nothing crashed. Alone, MultiNet7 needs about 15 ms (see "Cost").

### Bugs in ESP-SR 1.9.2, and the fixes

| Bug | Effect | Fix on the test branch |
| :--- | :--- | :--- |
| `set_det_threshold` stores the wrong kind of number | Nothing is detected after it is called | Write the logarithm of the cut-off instead |
| Search paths are never released [7] | About 5 KB lost per minute of speech, so the robot runs out of memory after about 20 minutes of talking | The decoders get private memory that is cleaned after every slice of sound |
| Memory is read just after it is freed [8] | Random crashes when other tasks use memory. With a test task doing that, it crashed in 2 of 3 runs, within minutes | The same private memory. No crash in 2 hours of audio, with two copies and the same test task on both cores |

The first two reports are still open for the newest versions, so an update would not help. The fix depends on version 1.9.2 exactly, so the version must stay pinned.

### Cost on the full robot firmware

| | Edge Impulse only | Both models | MultiNet7 only |
| :--- | ---: | ---: | ---: |
| Screen updates | 43 a second | 40 a second | 44 a second |
| Free internal RAM | 110 KB | 100 KB | 129 KB |
| Time per 32 ms of sound, quiet room | | 23 to 27 ms | 12 ms |
| Time per 32 ms of sound, during speech | | up to 35 ms | 15 ms |

MultiNet7 first needed 23 ms during speech. Larger memory caches (32 KB for instructions, 64 KB for data) brought this down to 15 ms and cost about 48 KB of internal RAM, which is already included in the table.

### The `model` partition is not empty

An earlier version of this plan said the 4 MB `model` partition was free. It holds an old Arduino internet radio sketch from February 2026 that the robot never starts. It has not been overwritten. MultiNet7 has its own partition, `voice`, in flash that was unused before.

## 5. Targets

| Measure | Target |
| :--- | ---: |
| False triggers during non-stop speech | under 1 an hour |
| False triggers in normal use | under 0.5 an hour |
| Detected, your voice at 1 to 2 m | 95% or more |
| Detected, other people at 1 to 2 m | 90% or more |

## 6. The plan

### Stage 1: test MultiNet7 on the robot

The test firmware is on the git branch `test/multinet7`. It runs both models through the robot's microphone and only logs what they hear. The one exception is the wake word while the touch sensor is held, so that voice chat can be tested.

1. Done: run MultiNet7 on the robot with the PC's test audio (section 4).
2. Done: run it with the full robot firmware at 240 MHz.
3. Partly done: you spoke the phrases in random order (section 4). Counted tests at 1 m and 2 m, and tests with other people, move to stage 2.
4. Partly done: the wake word, recording, speech-to-text and speech output worked. The chat request failed because Groq shut down the `llama-3.1-8b-instant` model on 16 August 2026 [9]. This affects the normal firmware too and has nothing to do with keyword detection.
5. Moved to stage 2: count false triggers over several hours. With both models running, audio was lost, so a count from this firmware would not be reliable.

**What happens next depends on the result:**

| Result | Next step |
| :--- | :--- |
| All three phrases meet the targets | Stage 2, all phrases always on |
| Good detection, too many false triggers | Stage 2, with commands accepted only for 6 s after the wake word |
| Commands work, the wake word does not | Stage 2 for commands, plus stage 3 for the wake word |
| Poor detection for your accent | Stage 4 |

### Stage 2: replace Edge Impulse in the firmware

This work was done on the git branch `feat/multinet7`, which is now merged into `main`. After a first try, the user found it good and reliable. Steps 7 and 8 would put numbers on that.

1. Done: a MultiNet task replaces `audioInferenceTask`. The `keyword_*` flags stay, so the rest of the robot does not change.
2. Done: detection pauses from the start of a recording until 0.5 s after the answer has been spoken. In a test, none of 12 phrases played during a pause was detected.
3. Done: `lib/edge-impulse-kws` and `lib/webrtc_vad` are removed on the branch.
4. Done: the library fixes are in `lib_fix/`, and ESP-SR is pinned to 1.9.2.
5. Done: the model has its own partition, `voice`, at 0x800000. The old radio sketch is not touched. `pio run -t upload_voice_model` writes the model.
6. Done: MultiNet7 alone keeps up. In 79 s of non-stop speech with the screen and Wi-Fi running, there was no lost audio, no watchdog warning and no false trigger. Twelve recorded phrases were played twice: 11 and then 12 were heard, and each set off the right action. This firmware is now on the robot.
7. **To do:** say each phrase 10 times at 1 m and 2 m, in a fixed order, and ask two other people to do the same. Compare with the targets in section 5.
8. **To do:** leave the robot running for a day and count false triggers.

Voice chat was fixed on the same branch, in its own commit: it now uses `openai/gpt-oss-20b`.

After this, a new voice command is one line of text, for example "WHAT IS THE WEATHER" or "SET A TIMER".

### Stage 3: a better wake word, only if needed

Choose one:

- **A free Espressif wake word**, such as "Jarvis" or "Computer". No training, but the robot would no longer answer to "hey two point one".
- **A microWakeWord model for "hey two point one"**, trained with its own tools on a rented or free cloud GPU. It needs several thousand synthetic voices, recordings of real people, and its large collection of background speech. That collection is licensed for non-commercial use only [5].

### Stage 4: retrain in Edge Impulse, only if MultiNet7 fails

In my PC test, better data took this kind of model from 552 false triggers an hour to 0.7, so this route also works. It needs much more effort from you.

1. **Firmware:** check the volume over the whole 1.5 s, score every 0.25 s, and trigger when 2 of the last 3 windows reach 0.80. With the current model this cut false triggers from 552 to 93 an hour, with slightly better detection.
2. **Test set:** 5 to 8 people who are never used for training, plus 6 hours of normal room sound.
3. **Keywords:** 20 to 30 real people, 10 takes of each phrase at different speeds and distances, plus 600 or more synthetic voices from at least 3 voice models.
4. **Unknown:** several hours of speech from many people, and near misses such as "two point five", "guard my door", "go to work". Include synthetic voices here too, or the model learns that "synthetic" means "keyword".
5. **Noise:** 30 minutes or more of fan, TV, music, typing and the vibration motor.
6. **Network:** keep the 1.5 s window and MFCC block, and use three 1D convolution layers with 32, 48 and 64 filters and kernel size 5.
7. **Old clips:** listen to the ones below, then fix or delete the bad ones.

Google researchers got good results from recordings of 100 real speakers combined with a large amount of synthetic speech [6].

**Clips where the model strongly disagrees with the label:**
`cmd_guard_118`, `unknown_100`, `unknown_102`, `unknown_103`, `unknown_104`, `unknown_224`, `unknown_233`, `unknown_234`, `unknown_295`, `wake_word_011`, `wake_word_045`, and the `cmd_sleep` clip with ID `6se1i92s`.

**Clips with hardly any speech above the noise:**
`cmd_guard_034`, `050`, `092`, `093`; `cmd_sleep_033`, `060`; `unknown_040`, `079`, `100`, `115`, `170`, `259`; `wake_word_005`, `013`, `017`, `037`, `043`, `044`, `135`. Some wake-word numbers exist twice, so check both.

## 7. Limits of these measurements

- Except in the live test, audio went straight into the models, without the robot's microphone, room echo or distance.
- The live test had one speaker, no written order and no measured distance, and some audio was lost near the end.
- The other voices are synthetic. Real people will differ.
- The false-trigger speech is English audiobooks. Your home, language and TV will give different numbers.
- Thresholds for the networks I trained were chosen on the same speech they are reported for, which flatters them a little.

## Sources

1. [Edge Impulse keyword spotting tutorial](https://docs.edgeimpulse.com/tutorials/end-to-end/keyword-spotting)
2. [Espressif: speech command recognition](https://docs.espressif.com/projects/esp-sr/en/latest/speech_command_recognition/README.html). Figures are for the newest version; 1.9.2 may differ slightly.
3. [Espressif: custom wake words](https://docs.espressif.com/projects/esp-sr/en/latest/wake_word_engine/ESP_Wake_Words_Customization.html)
4. [xiaozhi-esp32: custom wake word code](https://github.com/78/xiaozhi-esp32/blob/main/main/audio/wake_words/custom_wake_word.cc)
5. [microWakeWord](https://github.com/OHF-Voice/micro-wake-word) and its [training data](https://huggingface.co/datasets/kahrendt/microwakeword)
6. [Utilizing TTS Synthesized Data for Efficient Development of Keyword Spotting Model](https://arxiv.org/abs/2407.18879), 2024
7. [esp-sr issue 225: search paths are never freed](https://github.com/espressif/esp-sr/issues/225)
8. [esp-sr issue 226: random crash in the decoder](https://github.com/espressif/esp-sr/issues/226). Reported for MultiNet6, with the same decoder file.
9. [Groq: model deprecations](https://console.groq.com/docs/deprecations)
