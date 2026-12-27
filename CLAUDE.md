# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Desktop companion robot: firmware for an ESP32-S3-N16R8, built with PlatformIO. Everything is configured on the robot's own touchscreen; the earlier Flutter app and its BLE and MQTT links were removed and exist only in git history.

UI, touch and emotion rules for the firmware live in the file below. Follow them when editing `src/`:

@.agents/AGENTS.md

## Commands

If `pio` is not on PATH, use `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"`.

```
pio run                       # build (only env: esp32s3_n16r8)
pio run -t upload             # build and flash
pio run -t upload_voice_model # write the keyword model and the robot's own voice (once per board)
pio device monitor            # serial, 115200 baud
pio run -t menuconfig         # edit sdkconfig.esp32s3_n16r8
```

There are no tests: `test/` holds only the PlatformIO README. Changes are verified on hardware through the serial log.

## Build behaviour

- The framework is `espidf, arduino`: ESP-IDF 4.4.7 with Arduino as a component. ESP-IDF APIs (legacy `driver/i2s.h`, `esp_http_client`) and Arduino libraries are mixed freely.
- `lib_deps` names exact versions, the ones tested on the robot. With ranges, two checkouts silently built with different display libraries. Change a version on purpose and test it on the robot.
- `src/` is compiled with `-Werror=format`, so a mismatched `Serial.printf` specifier fails the build.
- Adding, removing or renaming a source file in `src/`, `include/` or `lib/`, or editing `platformio.ini`, makes PlatformIO wipe the build directory. The next build is a full rebuild.
- Editing `platformio.ini` also makes the IDE's PlatformIO extension re-index in `.pio/build`. A build started at the same moment fails with `Permission denied`; wait for the indexing to finish and build again.
- `sdkconfig.defaults` only seeds `sdkconfig.esp32s3_n16r8`. Existing values in the generated file win, so change them with menuconfig or delete the generated file. After changing a cache size, run `pio run -t clean`: PlatformIO keeps the old `memory.ld`, and the robot then restarts in a loop. Bluetooth is disabled in both. `sdkconfig.4d_systems_*` is left over from an earlier board.
- `partitions.csv` has a single 3 MB `factory` app slot and no OTA slots. The `voice` partition (3 MB at 0x800000) holds the keyword model and `speech` (2.5 MB at 0xB00000) the robot's own voice. A normal upload writes neither. The 4 MB `model` partition is not used by this firmware; on the original robot it still holds an old radio sketch, so do not overwrite it without asking.

## Firmware architecture

`src/main.cpp` owns the hardware setup, all FreeRTOS tasks and the behaviour state machine. Modules reach its globals (`preferences`, `eyes`, `chatUI`, `weatherCity`, ...) through `extern`.

| Task | Core / priority | Role |
| :--- | :--- | :--- |
| `i2sReadTask` | 0 / 5 | Mic (I2S0, 16 kHz) into MultiNet's stream buffer, `SpeechDetector` and, while recording, the PSRAM LLM buffer |
| `multiNetTask` | 0 / 4 | Espressif MultiNet7 on 32 ms slices, all the time; sets `keyword_*` flags |
| `llmTask` | 0 / 2 | Groq speech-to-text and chat, then speaks the answer; also checks a newly typed API key |
| `weatherTask` | 1 / 1 | OpenWeatherMap poll and city search; woken early with `xTaskNotifyGive` |
| `loop()` | 1 / 1 | Wi-Fi, sensors, emotions, timer, alarm, haptics, touch and all drawing |

**Voice flow.** Pressing the capacitive touch sensor (GPIO 14) starts a recording at once, but only as a probe (`isProbing`): `beginChat()` turns it into a question when `SpeechDetector` hears speech, and `dropRecording()` ends it for a tap (released), petting (2 s of silence) or anything else. While probing the motor stays off, because the microphone hears it. The wake word also starts a recording, but only if the sensor is held or was released within the last 3 s; otherwise it just plays a wake animation. If the sensor is held, the wake word is simply part of the recording that already runs. The end of speech, releasing the sensor, or a full buffer (15 s) sets `llm_process_pending` for `llmTask`. The system prompt is built in `llmTask`.

**Sending while recording.** `beginChat()` sets `isQuestionStarted`, and `transcribeQuestion()` in `llmTask` then sends the recording while it still grows. Start sending only from that flag: a silent hold must never send anything. After 0.65 s of silence it already asks for the text, so the text is usually there when 1.2 s of silence end the question. If the person goes on speaking, that text is thrown away and everything is sent again, which costs one more request; Groq's free plan allows 100 a day for each model.

**SpeechDetector.** ESP-SR's voice detector alone also reacts to noise, hum and a TV, so a sound must also be loud enough compared with the room. It listens all the time to know the room, except while the robot itself makes sound. Its limits were tuned with recordings from the robot's own microphone.

**Keywords (`MultiNet.cpp`).** Phrases are text plus phonemes in the `PHRASES` table, with several pronunciations per id; `tool/multinet_g2p.py` in ESP-SR makes the phonemes. No training is needed. `keywordsPaused()` in `main.cpp` stops detection while the robot thinks, speaks or checks an AI key, and while it records after the wake word. MultiNet stops after 10 s without a phrase and must be cleared, which loses a phrase that is being spoken, so `multiNetTask` lets it hear the last 2 s again. Calling `clean()` at any other moment inside a phrase loses it too. Sound goes into the stream buffer as whole blocks or not at all: a partly written block can split a sample, and everything after it is noise. ESP-SR must stay at 1.9.2: it is the last version for ESP-IDF 4.4, `setCutOff()` writes to a field inside the model because the library's own function is broken, and `lib_fix/` replaces two library objects that leak and crash (they allocate from `mn_pool.c` instead).

**Own voice (`RobotVoice.cpp`).** The robot makes its speech itself, so speaking has no daily limit and needs no internet. `Pronouncer` turns text into phonemes: a dictionary first, then word endings, then spelling rules for words the dictionary does not have. `lib/NanoVoice` (sanoTTS nano, 24 kHz) turns the phonemes into sound. All its data is in `speech_data/speech.dat`, which `scripts/make_speech_data.py` makes; to correct how a word sounds, add it to `EXTRA` there, make the file again and run `upload_voice_model`. The weights are copied to PSRAM and the vector instructions read them there, so the voice needs almost no internal RAM. Making 1 s of speech takes 0.6 to 0.7 s of one core. That is why `llmTask` runs on core 0: on core 1 it would slow the face down, and MultiNet, the other heavy user of core 0, is paused while the robot thinks and speaks. `robotVoiceStart()` maps flash, which is not allowed from a task whose stack is in PSRAM. Without data in the `speech` partition the robot uses Groq's voice.

**GroqClient.** One persistent HTTPS client serves all three phases and dispatches events on `current_api_phase`, so requests must not overlap; make them only from `llmTask`. Speech to text is a chunked upload (`beginTranscription`, `sendAudio`, `finishTranscription`) of a WAV file with an unknown length. When Groq refuses with 429, it uses `whisper-large-v3-turbo`, which has its own limit, for as long as Groq says. `attachCertificates` prefers Groq's RSA certificate, because a new connection with the other one takes 4 to 6 s instead of 1 to 2 s. `checkApiKey` uses its own short-lived client, but closes the persistent connection first because TLS buffers come from internal RAM. Chat replies stream over SSE and must begin with an `[EMOTION]` tag, which the stream handler strips and applies to the face. Failures come back as sentinel strings such as `[RATE_LIMITED]` and `[API_ERROR]`. `playTTS` plays speech on I2S1 through a MAX98357 (BCLK 40, WS 41, DOUT 42) while the rest is still being made or downloaded. Groq's voice, the backup, speaks at most 200 characters per request, so `fetchAllSpeech` sends longer text in pieces. The alarm tone (`startRinging`) uses the same output and waits while the robot speaks.

**Shared state is locked.** `llmTask` and `weatherTask` change `eyes` and `chatUI` while `loop()` draws them. `ChatUI` locks itself. `RobotEyes::update`, `draw` and `setEmotion` do too, but hold `eyes.mutex` around the String members (`timeString`, `weatherIcon`, `weatherCondition`) and around `weatherCity`.

**Screen (240x320).** The normal view is split: `RobotEyes` draws a 240x128 sprite at the top and `ChatUI` a 240x192 sprite below it. While the robot rings, `ChatUI` shows the Snooze and Stop buttons instead of the messages. `ClockUI` and the settings pages are full-screen and replace both. Routing is at the end of `loop()`. Allocate sprites in PSRAM with `setPsram(true)`: using internal RAM previously made `llmTask` creation fail silently.

**Two themes.** `theme` in `main.cpp` chooses the main view: Classic (`RobotEyes`, described above) or New (`src/nova/`). `UI_REVAMP_PLAN.md` is the plan for New, which is built in stages. Classic must keep looking and behaving as it does, so do not change its files for the New theme. The setup pages (Wi-Fi, city, AI key, welcome guide) belong to both, see below.
- `RobotEyes` stays the robot's state (emotion, time, `isListening`, ...) in both themes, and the emotion logic in `loop()` runs in both. `Behaviour` only watches that state (`Senses`) and decides what the New face shows and what the motor does. It never changes the state, so a change for New cannot break Classic.
- In `Behaviour` a state has an expression (`stateExpression()`), and an event (`Reaction`) plays a scene from `Scenes.h` on top of it. To add a reaction, add it to `Reaction` and, in the same order, to `REACTIONS`, with two or more scenes. `Priority` says which scene may interrupt which. No scene plays while the robot rings or chats. Movement and noise are ignored shortly after a touch or the motor, because the hand and the motor cause them.
- `Expressions.h` holds each expression as a set of numbers, `Face` moves the eyes towards them with springs, and `FaceRenderer` calculates their pixels. Only `loop()` may use anything in `src/nova/`.
- `NovaUI` decides which screen is shown (`Page`, or the chat or the ringing on top of it) and turns touches into taps, drags and swipes. The screens are the classes in `Views.h` and, for the settings, `SettingsViews.h`. `updateNova()` in `main.cpp` gives it the robot's state (`NovaState`); a screen changes the robot only through `RobotControl.h`.
- A screen draws all of itself in `draw(Painter&)`, never the eyes, and says where they belong with `eyePlace()`. When something changes it calls `redraw(box)`: `Stage` then runs `draw()` again with everything outside of the box cut off. So `draw()` must depend only on the members of the screen, and `onUpdate()` compares them with the robot and calls `redraw()`.
- `Stage` keeps two PSRAM layers: the content without the eyes, and what is on the display. The renderer puts the eyes over the content and sends only rows that differ. Moving and sliding is done there, screens do not need to care.
- To add a screen: a class in `Views.h`, a member and a `Page` in `NovaUI`, and a case in `currentView()` and in `back()`.
- To add a setting: a row in one of the groups in `SettingsViews.cpp` (`rowCount()`, `rowBox()`, `row()`, `choose()`), and a function in `RobotControl.h`. `ViewSettings` holds the ones that only change how New looks.
- The eye colour is also the accent colour of every screen (`Color::accent`), so do not use a fixed cyan. `NovaUI::applyEyeColor()` changes both.
- A second tap within 0.35 s after a screen has opened by itself or after a setup page is ignored, and `QuestionView` ignores one after 0.4 s. Without that, a double tap could erase everything.
- Texts and icons come from `FontData.cpp`, which `scripts/make_fonts.py` makes from `fonts/Nunito.ttf`. The icons are drawn in that script. The large digits have only the characters listed there.
- Quiet mode (NVS `quiet`) exists only in New: `isQuiet()` is always false in Classic. `trackQuietNight()` turns it on and off with the clock; what someone chooses by hand at night only lasts until the morning, and is kept in RAM. `say()` in `main.cpp` is silent then, so use it instead of `GroqClient::playTTS()`.
- `FaceRenderer` sends rows with DMA while it calculates the next ones. Keep divisions, `sqrtf()` and `double` (Arduino's `PI` is one) out of its loops: they run in software and cost most of the frame rate.
- After anything else has been on the display, call `nova.show()`.
- `ui_preview/index.html` shows the whole design in a browser, with the same numbers.

**Memory.** Large buffers go in PSRAM and large JSON documents on the heap. Task stacks are tight.

**Wi-Fi.** `loop()` retries the saved network every 10 s, which aborts a scan or join in progress, so it is skipped while `wifiSetupUI.isBusy()`. `WifiSetupUI` hands over credentials only after it has connected with them.

### Settings pages

`SettingsUI` is Classic's menu. It opens with the button drawn by `drawMenuButton()` or a swipe from either edge. New has its own settings in `SettingsViews.h`, and shows `SettingsUI` only for the way back after someone has chosen Classic. The setup pages are shared. All of these derive from `TouchPage`, which turns raw touches into taps and drags and redraws only when `_needsRedraw` is set. `KeyboardPage` adds the on-screen keyboard for `WifiSetupUI`, `CitySetupUI` and `ApiKeyUI`. A page opens another one with `openLink()`; `loop()` does it, and returns to the linking page when a setup page closes. `activePage` in `main.cpp` is the open page. In Classic all of them share `pageSprite`.

A setup page draws with the colours, fonts and sizes of its `PageStyle`: `CLASSIC_STYLE` or `novaPageStyle()`. In New, `NovaUI::updateSetup()` runs the page and `SetupView` draws it into the `Stage` with `drawOn()`, so the eyes stay visible: `_eyeRoom` says where the page leaves room for them, and the mood given to `drawMessage()` how they look. When you change such a page, check it in both themes.

- Pages change the robot through the functions in `RobotControl.h`, implemented in `main.cpp`, which also save to NVS.
- Network work must not block `loop()`. A page starts a job (`startCitySearch`, `startApiKeyCheck`), a background task runs it, and the page polls its state from `onUpdate()`. While the state is `BUSY` the task owns the job's data.
- To add a setting to Classic: add a tile and menu in `SettingsUI`, or a `KeyboardPage` plus a `PageLink` if it needs typing, and a function in `RobotControl.h`.
- `WelcomeUI` is the guide for a new robot. It only links to the setup pages. `setup()` opens it while the NVS entry `welcome` is true, or when there is neither that entry nor a saved network.
- `PhoneKeyServer` (used by `ApiKeyUI`) is an `esp_http_server` page where a phone can paste the AI key. It is plain HTTP, so it must only run while its QR code is on the screen, and its random path must not be logged. Its handlers run in the server's task and may only touch what `_mutex` protects. `CONFIG_HTTPD_MAX_REQ_HDR_LEN` is raised because phone browsers send more than the default 512 bytes of headers.

Settings live in the NVS namespace `robot`: `ssid`, `pass`, `groq_key`, `city`, `city_lat`, `city_lon`, `tz_offset`, `alarm`, `alarm_rep`, `clk_col`, `clk_mode`, `vol`, `vibe`, `sb_en`, `sb_wifi`, `sb_time`, `theme`, `lively`, `quiet`, `quiet_nights`, `quiet_from`, `quiet_to` (minutes of the day), `eye_col`, `h12`, `unit_f`, `face_time`, `welcome`. `factoryReset()` clears it and the Wi-Fi driver's own copy of the network; only the System page of the settings calls it.

The alarm is a minute of the day compared with the *displayed* time, which uses the weather city's UTC offset. A snoozing alarm is only kept in RAM. The alarm and a finished timer both call `startRinging()`. While `isRinging` is set, `loop()` forces `ALARM_RINGING` after all other emotion logic, and shows the face over an open page without closing it.

### Emotions

`RobotEyes::currentEmotion` is what is showing; `baseEmotion` is what it returns to. In `loop()`, `hasEmotionOverride` marks a temporary emotion, and `restoreFace()` ends it.

From the wake word until a moment after the answer, `chatActive` is set and the face belongs to `llmTask`: touch, motion and timeouts in `loop()` must leave it alone. Only `loop()` changes `chatActive` and restores the face afterwards.

`emotionOverrideTimer` is a *start* time: the override ends when `millis() - emotionOverrideTimer > 2000`. Never store a future deadline in it: that underflows and ends the override immediately.

A new emotion has to be added in each of these places:
- the `Emotion` enum, plus `setEmotion`, `update` and `draw`/`drawEye` in `RobotEyes`
- `Behaviour::stateExpression()`, for the New theme
- the emotion switch and the allowed-tag list in the `llmTask` prompt (`main.cpp`)
- the tag parser in `_llm_stream_event_handler` (`GroqClient.cpp`)
- optionally, the vibration patterns: in `loop()` for Classic, `Behaviour::motorPower()` for New

## Where the existing docs are wrong

`VAD_IMPLEMENTATION.md` describes the earlier Edge Impulse and libfvad design, which MultiNet7 replaced.

## Other directories

- `lib_fix/` holds the patched ESP-SR objects and the script that makes them. `scripts/voice_model.py` adds the `upload_voice_model` target.
- `lib/NanoVoice/` is third-party MIT code with small changes. The rest of its repository is GPL-3.0, so take only files with an MIT notice from there. `speech_data/` has the packed voice data, where it comes from and its licences.
- `animations/*.ino` and `original/main.ino` are reference sketches and are not built.
- `scripts/png_to_rgb565.py <in.png> <var_name> <out.h>` converts an image to a 32x32 RGB565 header and needs Pillow. The `icon_*.h` and `wifi_icons.h` headers in `src/` are not currently included anywhere.
