# Robot improvement plan

Study of the whole firmware at commit `7229e7a`, December 2026. New voice commands come later and are not part of this plan.

**Status, 24 December 2026:** Stage 1 is done and merged into `main` (commit `f6d6bc5`). It was tested on the robot with simulated touches and keywords: chat, a 298-character answer, the 10 s limit, all ringing cases, a restart in Clock Mode, a 22 s sensor hold, and 5,945 rapid changes against the new locks. The alarm tone, a spoken chat and the Control Center were then checked by hand. Line numbers and the picture below show the firmware before Stage 1.

**Stage 2, part 1** (items 14, 16 to 19, 23a to 23f and 27) was checked by hand and is merged into `main` (commit `e7627ec`). **Part 2** (items 15 and 21) was also checked by hand and is merged into `main` (commit `159fa36`).

What the tests on the robot showed:

- **Hold and speak:** a chat started for 84 of 87 of the owner's recorded phrases and for 25 of 25 other voices. Background noise and a quiet TV never started one. A loud TV still did in 32 to 44% of the holds. In a quiet room, none of 764 simulated holds started a chat by mistake.
- **End of the question:** recording stops 1.2 s after the last speech, or after 15 s.
- **Keywords:** MultiNet used to forget a phrase that was being spoken when its 6 s limit ran out. It now hears the last 2 s again. With such a restart forced around each phrase, 38 of 38 recordings were heard, before it was 21 of 38.
- **Buffer overflow:** if the keyword sound buffer ever overflowed, the robot stayed deaf to keywords until a restart. This is fixed.
- **AI key with a phone:** tested from a PC with a browser that behaves like a phone. A wrong key was refused by Groq and the saved one kept, the right one was accepted in about 3 s. Unusable input, unknown addresses, unused connections and 45 page loads from three phones at once caused no problem. The page closed after 5 minutes, without Wi-Fi and when leaving the screen. The drawn QR code was read in 27 of 27 simulated photos. The owner then checked it by hand.
- **Web server:** ESP-IDF's server keeps its port occupied until a restart if it finds no memory for its task. The robot now checks the memory first.
- **Welcome guide:** it opened on a robot without Wi-Fi, came back after a restart in the middle, and stayed away once finished.

**The robot's own voice, 26 December 2026.** Groq's free plan allows so little speech a day that the robot fell silent. It now makes its speech itself with sanoTTS nano, and Groq's voice is only the backup. The owner checked it by hand, and it is merged into `main` (commit `4ffaee1`). Measured on the robot with the microphone switched off and the same three questions, spoken by a computer voice:

| From the end of the question, in seconds | Own voice | Groq's voice |
| :--- | ---: | ---: |
| Noticing that the person stopped speaking | 1.2 | 1.3 |
| Speech to text (Groq) | 2.0 | 1.8 |
| Thinking (Groq) | 0.7 | 0.9 |
| First sound of the voice | 0.3 | 0.5 |
| **Total until the robot speaks** | **4.3** | **4.4** |

- **What it fixes:** the daily limit on speech, and speaking without Wi-Fi or an AI key. It hardly makes answers faster, because most of the wait comes before the voice (item 24).
- **Quality:** a speech recognition program understood every word of 24 test sentences. The robot makes the same sound as the PC version, apart from rounding.
- **Load:** 1 s of speech takes 0.6 to 0.7 s to make while the face keeps moving at 37 to 46 pictures a second. At least 0.2 s of sound was always in reserve, so there were no gaps in up to 19 s of speech. It uses almost no internal RAM and 0.5 MB of PSRAM.
- **Stack of the playback task:** it overflowed once in a test build with extra measurements. It was nearly full, so it is now 6 KB instead of 4 KB.

**Faster answers, 27 December 2026** (item 24). The robot now sends the question while it is still being spoken, and asks for the text at the first short pause. The owner checked it by hand, and it is merged into `main` (commit `a8c3995`). Measured on the robot with the microphone switched off and questions spoken by a computer voice:

| From the end of the question to the first word, in seconds | Before | Now |
| :--- | ---: | ---: |
| First question after a start | 5.9 | 2.2 |
| "What is the weather like right now?" | 3.6 | 2.2 |
| "Tell me a short fun fact about cats." | 5.0 | 2.4 |
| **Average** | **4.8** | **2.3** |
| Questions with pauses of 0.7 to 1 s inside | not measured | 2.4 to 2.7 |

- **Where the time goes now:** 1.2 s to be sure that the question has ended, 0.6 s for thinking and 0.3 s for the voice. The text usually arrives before the 1.2 s are over.
- **Nobody is cut off sooner:** the question still ends after 1.2 s of silence. If the person goes on after a shorter pause, everything is sent again.
- **Requests:** the owner's Groq plan allows 100 requests a day for each model. A pause of 0.7 s or more inside a question costs one more. When Groq refuses, `whisper-large-v3-turbo` takes over, which has its own 100.
- **New connections:** checking Groq's elliptic curve certificate took 4 to 6 s while the keyword detection was running. With the RSA certificate it is 1 to 2 s.
- **Sending:** with a TCP send buffer of 23 KB instead of 5.8 KB, 96 KB take 0.8 s instead of 3.0 s on average. Sometimes sending still stops for exactly 2 s (about 1 in 10 times 96 KB, before 4 in 10). The cause is unknown: pauses between the pieces and shorter TCP timers did not help.
- **Idle connections:** Groq closes them after 200 to 420 s. The next question then fails on the old connection, so everything is sent again on a new one. Before, there was no second try.
- **Not worth building:** speaking the first sentence while the rest of the answer still arrives. In 27 answers, the rest came at most 0.3 s after the first sentence, and mostly within 0.1 s.

![Screens drawn on a PC by the robot's own code](robot_screens_now.png)

## How this was checked

- **Code:** every file in `src/` that draws, reads touch, talks to the network or runs the robot was read.
- **Screens:** the robot's own screen code was compiled for a PC and 29 screens were drawn with it. Contrast, text widths and changed areas were calculated from those pictures.
- **Robot:** timings come from logs recorded during the MultiNet7 work. No new firmware was flashed for this study.

Each finding is marked:

- **[measured]** seen in a robot log, or calculated from the drawn screens
- **[code]** follows from reading the code, not yet seen on the robot

Sizes in millimetres assume the 2.4-inch panel named in `main.cpp`.

## What already works well

- Keyword detection, Wi-Fi setup, city search and the AI key check.
- A wrong Wi-Fi password never replaces a working one.
- Every spoken answer is also shown as text, which helps anyone who cannot hear it.
- Normal chat text fits its bubbles.
- The settings pages share one style and redraw only when something changes.

## Stage 1: Fix what is broken or risky (done)

Decided: the backlight is wired to 3.3 V and there is no battery, so the brightness slider and the battery tile were removed. A backlight pin on the ESP32 would bring brightness back.

| # | Problem | Evidence | Fix |
| :-- | :--- | :--- | :--- |
| 1 | Holding the touch sensor for 20 s erases Wi-Fi, AI key, city and alarm, with no warning. The same sensor is used for petting and talking. The sensor module may let go by itself before 20 s. | [code] [main.cpp:912](src/main.cpp#L912) | Remove it. Settings > Reset already does this and asks first. |
| 2 | REBOOT in the Control Center restarts the robot on the first touch. | [code] [DashboardUI.cpp](src/DashboardUI.cpp) | Ask first. |
| 3 | The brightness slider does nothing, because the display setup has no backlight pin. | [code] [main.cpp:96](src/main.cpp#L96) | Connect the backlight to a free pin and set it up, or remove the slider. |
| 4 | The battery always shows 100%. Nothing measures it. Its label is drawn in the tile's own colour, so it is invisible. | [measured] | Remove the tile, or add a measuring circuit. |
| 5 | A finished timer only shows a happy face for 2 s. No sound, no vibration. | [code] [main.cpp:841](src/main.cpp#L841) | Ring like the alarm until it is dismissed. |
| 6 | The alarm has no sound, although there is a speaker. With Settings or the Control Center open, it has no picture either, only vibration. | [code] [main.cpp:1123](src/main.cpp#L1123) | Add a tone, and close the open page when it rings. |
| 7 | Speaking for the full 10 s leaves the "listening" picture on while the robot thinks and answers. | [code] [main.cpp:334](src/main.cpp#L334) | Clear the listening state when recording ends. |
| 8 | The thinking face disappears after about 0.025 s. Only the small icon stays. | [measured] in all 6 chats logged | Store a start time, not a future time ([main.cpp:380](src/main.cpp#L380)). |
| 9 | Groq's speech service takes at most 200 characters, but answers may be 45 words. A 36-word answer was already 183 characters. Longer ones will probably be shown but not spoken. | [measured] length, failure not seen | Send the speech sentence by sentence (also item 24). |
| 10 | After a voice chat the clock does not come back, and Clock Mode is lost after a restart. | [code] [main.cpp:467](src/main.cpp#L467) | Return to the chosen mode and save it. |
| 11 | On the clock, city names of about 11 letters or more do not fit, and very long ones push the temperature off the screen. The degree sign is missing. | [measured] Trincomalee needs 247 px of 240, Sri Jayawardenepura Kotte 409 | Put temperature and city on separate lines, shorten long names, draw the degree sign. |
| 12 | Moving the volume slider saves to flash and beeps at every step, up to 100 times per movement. | [code] [main.cpp:1274](src/main.cpp#L1274) | Save and beep once, on release. |
| 13 | `llmTask` changes the chat list while `loop()` may be drawing it, which can crash the robot at a bad moment. No such crash has been seen. | [code] | Guard the chat list and face with a lock. |

## Stage 2: Easier to use

| # | Today | Better |
| :-- | :--- | :--- |
| 14 | Two menus, opened by invisible swipes from the left and right edge. Wi-Fi and AI key appear in both. Volume and brightness are only in one. | **Done.** One menu, opened by a small menu button. Swipes stay as a shortcut. |
| 15 | Nothing on the screen explains how to start. | **Done.** A short welcome guide on first start: Wi-Fi, city, AI key, how to talk. Also under System in the menu. |
| 16 | Talking needs three things at once: hold the sensor, say the wake word, then ask. | **Done.** Hold and speak, without breaking the other touches: taps never listen; a hold listens for speech for 2 s with the motor off; without speech it becomes petting. The wake word stays. |
| 17 | Recording runs until the sensor is released, plus 0.8 s. | **Done.** Stop when the person stops speaking. The installed ESP-SR 1.9.2 includes speech detection (`esp_vad.h`). This makes hands-free chat possible. |
| 18 | The alarm rings once and switches itself off. No snooze. | **Done.** Every day or weekdays, and a snooze button (10 minutes). |
| 19 | The motor pulses every 3.5 s for as long as the robot sleeps, also at night. | **Done:** no vibration while asleep, and a vibration switch. The screen cannot be dimmed, because its backlight is wired to 3.3 V. |
| 20 | Dropped. The status bar already shows a yellow, moving Wi-Fi icon while the connection is lost. | Nothing to do. |
| 21 | An AI key of about 56 characters has to be typed on tiny keys. | **Done.** A QR code opens a small page from the robot in any phone browser. No app needed. |
| 22 | A robot tilted more than about 12 degrees counts as "moved" all the time, so it never sleeps and stays angry in guard mode. | React to changes in tilt, not to the tilt itself. |

## Stage 3: Easier to see, hear and touch

| # | Measured | Goal |
| :-- | :--- | :--- |
| 23a, larger text done | Capitals are 1.1 mm high (Control Center, hints), 1.5 mm (chat) and 1.6 mm (Settings). | One workplace guideline asks for 2.6 mm at 50 cm. Offer normal and large text, and tap a message to enlarge it. |
| 23b, done where it fits | Keyboard keys are 3.7 mm wide, most buttons 5.5 to 6.1 mm high. | Guidelines ask for 7 to 10 mm ([Android](https://support.google.com/accessibility/android/answer/7101858)) or 10 mm ([Nielsen Norman Group](https://www.nngroup.com/articles/touch-target-size/)). Full-size keys cannot fit in 37 mm, so item 21 helps most. Buttons and rows can grow. |
| 23c, done | Contrast: red clock on day sky 1.6, volume label on orange 2.2, white on blue buttons 3.9. | 4.5 for normal text, 3 for large text ([W3C](https://w3.org/WAI/WCAG20/Understanding/contrast-minimum)). Darker blue, a dark outline or panel behind the clock. |
| 23d, done | The green listening lines lie on white eyes, contrast 1.4. The code has a function to dim the eyes, but nothing calls it. | Dim the eyes while listening, thinking and waiting, and add a word such as "Listening". |
| 23e, done | The clock colours are plain squares without names. | Show the name of the chosen colour. Keep using words next to colours, as the status texts already do. |
| 23f, done | Alerts use only vibration or only a picture. | Sound, vibration and picture together, each can be switched off. |
| 23g | Only 24-hour time and Celsius. | Add 12-hour time and Fahrenheit. |
| 23h | Default volume is 100%, which amplifies speech 4 times and cuts off everything above a quarter of full scale. [code] | Check by ear on the robot, then set a clean maximum. The robot's own voice is as loud as Groq's. At 100% about 4% of its loudest samples are cut off, at 50% almost none (calculated). |

## Stage 4: Faster and lighter

| # | Today | Better |
| :-- | :--- | :--- |
| 24 | From the end of the question to the first word took 3.2 to 5.8 s, on average 4.3 s. The first question after a pause is the slowest: writing down the words then takes 3.2 to 3.6 s instead of 1.1 to 2.3 s. | **Done:** 2.3 s on average. The robot connects and sends while the person is still talking. |
| 25 | The face is redrawn and sent 44 times a second. When idle, 41% of the pictures are identical to the one before, and only 10% of the rows need sending. Sending takes about 12 of the 23 ms per picture (calculated). | Send only the rows that changed. When idle this could save up to about half of the time per picture. |
| 26 | The clock redraws the whole screen all the time, about 31 ms of sending per picture (calculated). | Redraw 5 to 10 times a second. |
| 27 | The Control Center reads the AI key from flash in every loop. (It also redrew in every loop; that was fixed with Stage 1.) | **Done** with item 14. |
| 28 | The motion sensor is read in every loop over a slow connection, about 2 ms (calculated). | Read it 20 times a second. |
| 29 | Hearts spend about two thirds of their time off screen, fireflies and stars almost half, because their start positions still belong to an older, taller face area. | Move their start positions. |
| 30 | 3 s of blank screen at start. | Show a start picture at once and drop the wait. |
| 31 | A lost Wi-Fi network is retried every 10 s forever, on top of the driver's own retries. | Wait longer after each failure. |
| 32 | The weather key is written in the source code and sent without encryption. | Replace the key, keep it out of git, and use HTTPS. |

Notes for whoever does this work:

- `cfg.freq_write` asks for 60 MHz, but LovyanGFX divides the 80 MHz bus clock by whole numbers, so the display really runs at 40 MHz. The next step is 80 MHz, which is risky on breadboard wires.
- `whisper-large-v3-turbo` is faster but makes more mistakes than `whisper-large-v3` (12% against 10.3% according to [Groq](https://console.groq.com/docs/speech-to-text)), so it is only the backup.
- The 200-character limit is on [Groq's Orpheus page](https://console.groq.com/docs/text-to-speech/orpheus).
- Dead code to remove: `showSpeechBubble()`, the unused clock particles in `RobotEyes.h`, and the `icon_*.h` and `wifi_icons.h` headers.

## Order

1. **Stage 1**, in one go, then test on the robot.
2. **Stage 2 with items 23a to 23f**, because the same screens are rebuilt.
3. **Stage 4.** Item 24 can be moved forward if waiting for answers is the biggest annoyance.
4. New voice commands, which then get clear feedback on the screen.

## To decide or check on the robot

- How loud and clear is speech at 100% volume? (item 23h)
