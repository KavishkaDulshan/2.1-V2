# ESP32-S3 Companion Robot (v2.1)

This project runs a companion robot control system on an **ESP32-S3-N16R8** development board. It features animated robot eyes on a touchscreen, voice conversations, motion sensing (MPU6050), physical/haptic feedback (vibration motor and touch sensor) and background I2S audio monitoring. Everything is set up on the robot's own touchscreen, so no phone or computer is needed after flashing.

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
│   ├── SettingsUI.cpp           # Settings menu on the touchscreen
│   ├── WifiSetupUI.cpp          # Wi-Fi setup (also CitySetupUI, ApiKeyUI)
│   ├── MultiNet.cpp             # Keyword detection
│   └── GroqClient.cpp           # Speech-to-text, chat and text-to-speech
├── lib_fix/                     # Fixes for Espressif's speech library
└── README.md                    # Project documentation
```

---

## Features & Capabilities

### 1. Dynamic Eye Physics & Emotion Engine
The core of the robot is an advanced physics-based eye rendering engine powered by **LovyanGFX**. The eyes exhibit fluid, spring-physics-based movements (`spring`, `damping`, `mass`) to simulate natural saccades and emotion. 
Supported states include: `NEUTRAL`, `HAPPY`, `SAD`, `ANGRY`, `SLEEPY`, `ASLEEP`, `DIZZY`, `PANIC`, and `INNOCENT`.

### 2. On-Device Settings
Swipe left from the right edge of the screen to open **Settings**. Settings are saved on the robot and survive a restart, except a running timer.

| Tile | What it does |
| :--- | :--- |
| **Display** | Switches between the robot eyes and the clock, and sets the clock colour |
| **Status Bar** | Shows or hides the small Wi-Fi and time indicators above the eyes |
| **Timer** | Starts or cancels a timer of 1 to 120 minutes |
| **Alarm** | Rings once at the time you set |
| **Weather** | Searches for your city, which also sets the clock's time zone |
| **Wi-Fi** | Connects the robot to a network |
| **AI Key** | Stores the Groq API key used for voice conversations |
| **Reset** | Erases every setting and restarts |

Volume and a restart button are in the **Control Center**: swipe right from the left edge.

#### First-time setup
1. **Wi-Fi:** tap your network, type the password and tap **Join**. For a hidden network, tap **Other** and type its name first. Only WPA2/WPA3 and open networks are supported.
2. **Weather:** type your city, tap **Search** and pick it from the list.
3. **AI Key:** type your key from [console.groq.com](https://console.groq.com). It is about 56 characters long and upper and lower case matter. The robot checks it with Groq before saving it.

The on-screen keys are small, so a stylus or fingernail works best. A wrong password or a rejected key never replaces one that already works.

### 3. Weather & Clock Mode
The robot has an animated full-screen clock with live weather.
- **Live Weather:** the robot gets the weather from the **OpenWeatherMap API** every 10 minutes.
- **Time-based Environments:** the background follows the time of day, with stars at night and clouds, sun or rain to match the weather.
- **Leaving the clock:** hold the middle of the screen for a second, or choose **Robot Eyes** in Settings.

### 4. Timer & Alarm
- **Timer:** a green bar under the eyes fills up as time passes. When it finishes, the robot rings like the alarm.
- **Alarm:** the robot plays a tone, vibrates and shows a ringing bell for up to a minute. Tap the screen or the touch sensor to stop it. The tone follows the volume, so at 0% it only vibrates. The alarm follows the time shown on the robot's clock, so it needs Wi-Fi after a restart to know the time.

### 5. Factory Reset
Use **Reset** in Settings. It asks first, then erases all settings, including Wi-Fi and the AI key.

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
| **"Hey two point one"** | Wakes the robot. While you hold the touch sensor, it starts a voice chat |
| **"Guard my desk"** | Starts guard mode |
| **"Go to sleep"** | Sends the robot to sleep |

Detection pauses while the robot records, thinks or speaks, so it does not react to its own voice.

### Installing the voice model
The model has its own flash partition (`voice` in `partitions.csv`). A new board needs both commands, in this order. After that, only the first one is needed for new firmware.

```
pio run -t upload
pio run -t upload_voice_model
```

Without the model, the robot works but shows "My voice model is missing, so I cannot hear keywords."

### Adding a phrase
1. Get the phonemes with `tool/multinet_g2p.py` from ESP-SR (`managed_components/espressif__esp-sr` after a build).
2. Add a line to `PHRASES` in `src/MultiNet.cpp`, and handle its id in `onPhrase()`.

ESP-SR must stay at version 1.9.2. It is the last one for ESP-IDF 4.4, and `lib_fix/` contains fixes that only fit this version.

---

Kavishka Dulshan...