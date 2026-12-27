# ESP32-S3 Companion Robot (v2.1)

This project runs a companion robot control system on an **ESP32-S3-N16R8** development board. It features animated robot eyes on a touchscreen, voice conversations, motion sensing (MPU6050), physical/haptic feedback (vibration motor and touch sensor) and background I2S audio monitoring. Everything is set up on the robot's own touchscreen, so no app or computer is needed after flashing.

---

## Hardware Configuration & Pin Mappings

| Module | Interface | Pin / Port | Notes |
| :--- | :--- | :--- | :--- |
| **TFT Display** (ILI9341, 2.4") | SPI (SPI2) | `SCLK=12`, `MOSI=11`, `MISO=6`, `DC=9`, `CS=8`, `RST=10` | 240×320, LovyanGFX, 60 MHz |
| **Touch Controller** (XPT2046) | SPI (shared) | `T_CS=3`, `T_CLK=12`, `T_DIN=11`, `T_DO=6` | T_IRQ unconnected |
| **MPU6050 Accelerometer** | I2C | `SDA = 4`, `SCL = 5` | `Wire.begin(4,5)` |
| **Capacitive Touch** | GPIO | `GPIO 14` | Input trigger |
| **Vibration Motor** | GPIO | `GPIO 13` | Analog PWM output |
| **I2S Microphone** | I2S | `WS = 15`, `SD = 7`, `SCK = 16` | Port: `I2S_NUM_0` |
| **Serial Camera Interface** | UART | `RX = 18`, `TX = 17` | Connected to UART1 |


---

## Directory Structure

```
2.1/
├── .gitignore                   # Optimized Git exclude configurations
├── platformio.ini               # PlatformIO project environment definitions
├── partitions.csv               # Flash partition layout for ESP32-S3 (16MB)
├── src/                         # Active PlatformIO Source
│   ├── main.cpp                 # Main setup, loop, and background tasks
│   ├── RobotEyes.cpp            # Eye physics, UI overlays, & rendering logic
│   ├── RobotEyes.h              # Eye structures and declarations
│   ├── nova/                    # The New theme: face, reactions and screens
│   ├── SettingsUI.cpp           # The menu on the touchscreen
│   ├── WelcomeUI.cpp            # The guide for a new robot
│   ├── WifiSetupUI.cpp          # Wi-Fi setup (also CitySetupUI, ApiKeyUI)
│   ├── PhoneKeyServer.cpp       # The web page for pasting the AI key on a phone
│   ├── MultiNet.cpp             # Keyword detection
│   ├── SpeechDetector.cpp       # Notices when someone speaks, for hold and speak
│   ├── RobotVoice.cpp           # The robot's own voice
│   ├── Pronouncer.cpp           # Turns text into the sounds of the voice
│   └── GroqClient.cpp           # Speech-to-text and chat
├── fonts/                       # The font of the New theme
├── lib/NanoVoice/               # The engine of the robot's voice
├── speech_data/                 # The data of the robot's voice
├── lib_fix/                     # Fixes for Espressif's speech library
└── README.md                    # Project documentation
```

---

## Features & Capabilities

### 1. Dynamic Eye Physics & Emotion Engine
The core of the robot is an advanced physics-based eye rendering engine powered by **LovyanGFX**. The eyes exhibit fluid, spring-physics-based movements (`spring`, `damping`, `mass`) to simulate natural saccades and emotion. 
Supported states include: `NEUTRAL`, `HAPPY`, `SAD`, `ANGRY`, `SLEEPY`, `ASLEEP`, `DIZZY`, `PANIC`, and `INNOCENT`.

### 2. Talking to the Robot
**Hold the touch sensor and speak.** The robot shows "Listening", stops recording when you stop speaking, and answers. You can also say "Hey two point one" first.

| Touch | What happens |
| :--- | :--- |
| Quick tap | Happy face |
| Three quick taps | Playful face |
| Hold and speak | Voice chat |
| Hold and stay silent | After 2 seconds the robot purrs. Nothing is sent, and the sound is thrown away |
| Touch while it sleeps | It wakes up |
| Touch in guard mode | Warning |
| Touch while it rings | The ringing stops |

Someone else talking close to the robot while you hold the sensor can start a chat by mistake.

**With the New theme** the robot reacts to more, and not always in the same way:

| You | The robot |
| :--- | :--- |
| Tap the sensor | Winks, smiles or hops |
| Hold it silently | Smiles, then closes its eyes and purrs, then gets hearts in its eyes |
| Stroke across the face on the screen | Is tickled |
| Poke an eye | Closes it. After three it is annoyed |
| Pick it up or shake it | Is startled, then curious, or gets dizzy |
| Clap or make another loud noise | Is startled and looks around |
| Leave it alone | Looks around, yawns, and sleeps after 2 minutes, or after 1 minute at night |

**Liveliness** in the settings under **Face** sets how much it does on its own: **Calm** (only answers you), **Normal** or **Playful**.

The robot understands you and thinks of answers with Groq, which needs Wi-Fi and an AI key. It makes its voice itself, so speaking has no daily limit. See [The Robot's Voice](#the-robots-voice).

### 3. The Screens of the New Theme
Choose the theme in Classic's menu under **Display**, or in New's settings under **Face**. In the New theme the robot's eyes stay on every screen, and three things are enough to use it:

1. **Tap the bar at the bottom**, or swipe up from it, for the quick panel.
2. **Tap or hold the sensor** to play or talk.
3. **Tap the arrow**, or swipe to the right, to go one step back.

| Screen | What it does |
| :--- | :--- |
| **Quick panel** | Volume, timer, alarm, clock, last chat, quiet mode and settings. Tap above it to close it |
| **Chat** | Opens by itself when you talk to the robot. The words turn bright as the robot says them. Drag to see older messages, tap to close |
| **Timer** | Turn the wheel, or tap 1, 5, 10 or 30 minutes. While it runs: **+1 min** and **Stop** |
| **Alarm** | Two wheels for the time, and **Once**, **Daily** or **Mon-Fri** |
| **Clock** | Large digits, date and weather. Tap the weather for details, tap anywhere else for the face |
| **Weather** | Temperature, feels like, humidity and wind |

**Quiet mode** makes the eyes dark and turns off vibration and every sound except the alarm and the timer. Answers are then only shown as text. It can also turn on by itself every night. If you switch it off at night, it comes back the next night.

**Settings** has five groups:

| Group | What is in it |
| :--- | :--- |
| **Connection** | Wi-Fi and the AI key |
| **Face** | The colour of the eyes and of the buttons, the theme, and **Liveliness** |
| **Sound** | Volume, vibration, quiet mode, and the times for **Quiet at night** |
| **Clock, weather** | Your city, the colour of the clock, 24 or 12 hours, Celsius or Fahrenheit, and whether the face shows the time |
| **System** | The welcome guide, restart, and erasing all settings |

The panel closes after 15 seconds without a touch, the settings after a minute and the other pages after 30 seconds. The clock and a running timer stay.

### 4. The Menu of Classic
Tap the button with three lines next to the eyes, or swipe in from the left or right edge. In both themes, settings are saved on the robot and survive a restart, except a running timer and a snoozing alarm.

| Tile | What it does |
| :--- | :--- |
| **Sound** | Volume, and a switch that turns all vibration off |
| **Display** | Switches between the robot eyes and the clock, sets the clock colour, chooses the theme, and has the small status bar with Wi-Fi and time |
| **Timer** | Starts or cancels a timer of 1 to 120 minutes |
| **Alarm** | Rings once, every day or on weekdays |
| **Weather** | Searches for your city, which also sets the clock's time zone |
| **Wi-Fi** | Connects the robot to a network |
| **AI key** | Stores the Groq API key used for voice conversations |
| **System** | Shows the welcome guide again, restarts the robot, or erases every setting |

#### First-time setup
A new robot starts with a short welcome guide that leads through these steps and explains how to talk to it. Every step can be skipped and done later in the menu or the settings.

1. **Wi-Fi:** tap your network, type the password and tap **Join**. For a hidden network, tap **Other** and type its name first. Only WPA2/WPA3 and open networks are supported.
2. **Weather:** type your city, tap **Search** and pick it from the list.
3. **AI key:** get a key from [console.groq.com](https://console.groq.com/keys). It is about 56 characters long, so pasting it on a phone is easier than typing it:
   - **Use my phone:** scan the QR code with a phone on the same Wi-Fi as the robot, paste the key on the page that opens and tap **Send to the robot**.
   - **Type it here:** use the robot's keyboard. Upper and lower case matter.

   The robot checks the key with Groq before saving it.

The on-screen keys are small, so a stylus or fingernail works best. A wrong password or a rejected key never replaces one that already works.

**About the phone page:** the robot makes it itself, so it does not open over mobile data, and some guest networks block it. Its address is new every time and only the QR code shows it. The page closes when the key has been saved, when you leave the screen, or after 5 minutes. It is not encrypted, so the phone may call it "Not secure". Use it at home and not on a public Wi-Fi.

### 5. Weather & Clock Mode
The Classic theme has an animated full-screen clock with live weather.
- **Live Weather:** the robot gets the weather from the **OpenWeatherMap API** every 10 minutes.
- **Time-based Environments:** the background follows the time of day, with stars at night and clouds, sun or rain to match the weather.
- **Leaving the clock:** hold the middle of the screen for a second, or choose **Eyes** under **Display** in the menu.

### 6. Timer & Alarm
- **Timer:** in Classic, a green bar under the eyes fills up as time passes. In New, the time left is at the top of the screen. When it finishes, the robot rings like the alarm.
- **Alarm:** the robot plays a tone, vibrates and shows a ringing bell for up to a minute. Tap **Snooze 10 min** to be reminded again, or **Stop** or the touch sensor to end it. The tone follows the volume, so at 0% it only vibrates. The alarm follows the time shown on the robot's clock, so it needs Wi-Fi after a restart to know the time.

### 7. Factory Reset
Use **Erase all settings** under **System** in the menu or the settings. It asks first, then erases all settings, including Wi-Fi and the AI key. The robot then starts with the welcome guide, like a new one.

---

## PlatformIO Project Setup

This project uses **PlatformIO** inside VS Code for build compilation and dependency management, departing from the classic single-file Arduino IDE layout.

### 1. Dual-Framework Setup (ESP-IDF + Arduino)
To support the advanced audio hardware processing pipelines alongside Arduino libraries, the project is configured with a hybrid framework setup:
```ini
framework = espidf, arduino
```
This builds the core system using Espressif's native **ESP-IDF (v4.4.7)** while compiling the Arduino core as an ESP-IDF component. It permits access to low-level FreeRTOS tasks and ESP-IDF APIs directly inside an Arduino `.cpp` file.

### 2. PSRAM Configuration
For heavy calculations (such as audio inference and vector graphics rendering), the ESP32-S3's internal 320KB RAM is supplemented by its **8MB Octal PSRAM**:
- `board_build.arduino.memory_type = qio_opi`: Instructs the linker to use Quad SPI Flash and Octal SPI PSRAM (`opi`).
- `-D BOARD_HAS_PSRAM`: Passes the compiler define ensuring the Arduino allocator is aware of the external RAM.

---

## Keyword Detection

The robot listens for three phrases with **MultiNet7**, a speech model from Espressif's ESP-SR library. It is trained on general English, so the phrases are typed as text and need no recordings.

| Say | What happens |
| :--- | :--- |
| **"Hey two point one"** | Wakes the robot. With the touch sensor held or just touched, it starts a voice chat |
| **"Guard my desk"** | Starts guard mode |
| **"Go to sleep"** | Sends the robot to sleep |

Detection pauses while the robot records a question, thinks or speaks, so it does not react to its own voice.

### Installing the voice model
The model has its own flash partition (`voice` in `partitions.csv`), and so has the robot's own voice (`speech`). A new board needs both commands, in this order. After that, only the first one is needed for new firmware.

```
pio run -t upload
pio run -t upload_voice_model
```

Without the model, the robot works but shows "My voice model is missing, so I cannot hear keywords." Without its own voice, it speaks with Groq's, which has a small daily limit on the free plan.

### Adding a phrase
1. Get the phonemes with `tool/multinet_g2p.py` from ESP-SR (`managed_components/espressif__esp-sr` after a build).
2. Add a line to `PHRASES` in `src/MultiNet.cpp`, and handle its id in `onPhrase()`.

ESP-SR must stay at version 1.9.2. It is the last one for ESP-IDF 4.4, and `lib_fix/` contains fixes that only fit this version.

---

## The Robot's Voice

The voice runs on the ESP32-S3 itself. It is **sanoTTS nano**, a neural voice with about 295,000 parameters, together with a dictionary and spelling rules for English.

**If the robot says a word wrong:** add the word and its sounds to `EXTRA` in `scripts/make_speech_data.py`, make `speech.dat` again as described in [speech_data/README.md](speech_data/README.md), and run `pio run -t upload_voice_model`.

| Part | From | Licence |
| :--- | :--- | :--- |
| Voice and engine (`lib/NanoVoice`) | [sanoTTS](https://github.com/Ampixa/sanoTTS) by Ampixa | MIT |
| Dictionary (in `speech_data/speech.dat`) | [misaki](https://github.com/hexgrad/misaki) by hexgrad | Apache-2.0 |

---

## The Font of the New Theme

The New theme uses [Nunito](https://github.com/googlefonts/nunito), a font under the [SIL Open Font License](fonts/OFL.txt). `scripts/make_fonts.py` turns it, and the icons drawn in the script, into `src/nova/FontData.cpp`. To add an icon or a size, change the script and run it again. It needs Python with Pillow.

---

Kavishka Dulshan...