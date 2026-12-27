# Plan: a new look for the robot

27 December 2026. Stages 1 to 3 are finished and stage 4 is ready to try, see section 9.

**Try it first:** open [ui_preview/index.html](ui_preview/index.html) in a browser. It shows the new eyes, reactions and screens, with as many dots as the robot's real screen.

## 1. The goal

1. The look the robot has today stays exactly as it is, as the theme **Classic**.
2. A second theme, **New**, is built from scratch: new eyes, new animations, new reactions, new screens and a new way to control the robot.
3. You switch between them in the settings, at any time.

Everything that is not the look stays shared by both themes: voice chat, keywords, the robot's voice, Wi-Fi, timer, alarm and saved settings.

## 2. The idea in one sentence

**The robot never leaves the screen.** Today the eyes disappear when a menu or the clock opens. In the new theme the eyes move aside and become smaller, but they stay alive on every screen and look at what you touch.

![New screens](ui_preview/screens.png)

## 3. What the research says

| Finding | What it means for the plan |
| :--- | :--- |
| Cozmo, a well-known desk robot, describes each eye with 19 numbers: position, size, angle, four corners, and an upper and a lower eyelid with height, slope and bend ([PyCozmo](https://github.com/zayfod/pycozmo/blob/master/pycozmo/procedural_face.py)). | Your reference picture fits this description. The new eyes work the same way, with 13 numbers per eye. A new expression is then one line in a table, not new drawing code. |
| In a study of robot faces on screens, faces **without pupils** and **without a mouth** were rated less friendly, less trustworthy and less likeable. People called the one without pupils "creepy" and "soulless" ([Kalegina and others, 2018](https://hcrlab.cs.washington.edu/assets/pdfs/2018/kalegina2018hri.pdf)). | This is the main risk of the reference look, which has neither. The study used still pictures, and one of its authors says that [blinking softens a stare](https://spectrum.ieee.org/what-people-see-in-157-robot-faces). So: the bright centre moves with the gaze like a pupil, the lower eyelid smiles, and the eyes are never completely still while awake. If they still feel cold on the robot, adding a pupil is a small change. |
| People found blinks most natural when they took 0.23 to 0.3 s, closed completely, and closed faster than they opened ([Disney Research](https://la.disneyresearch.com/wp-content/uploads/Modeling-and-Animating-Eye-Blinks-Paper.pdf)). | Blinks take 0.28 s: 0.08 s down, 0.03 s closed, 0.17 s up. Today a blink opens as fast as it closes. |
| Quick darts of the eyes look like quick thoughts, slow ones like pondering ([Vector design guide](https://randym32.github.io/Anki.Vector.Documentation/guides/Vector%20character%20design%20guide.html)). | The eyes jump to a point and rest there. They no longer glide. How often they jump depends on the mood. |
| Vector, Cozmo's successor, has petting reactions in four levels, each with its own ending ([list of its animations](https://randym32.github.io/Anki.Vector.Documentation/software-design/Animation%20triggers.html)). | Petting builds up the longer you do it, and the robot reacts when you stop. |
| Google asks for one main thing per small screen, readable in about 7 seconds, with touch areas of at least 48 dp, about 7.6 mm ([Wear OS](https://developer.android.com/design/ui/wear/guides/surfaces/tiles/bestpractices)). | Every touch area is at least 7 mm high. One main action per screen. |

**Ready-made eye libraries** ([RoboEyes](https://github.com/FluxGarage/RoboEyes), [esp32-eyes](https://github.com/playfultechnology/esp32-eyes), [Procedural Expression Library](https://github.com/ggldnl/Procedural-Expression-Library)) are all under the GPL-3.0 licence, and two of them are made for small one-colour displays. Your project would have to follow that licence, so we write our own.

**LVGL**, a popular library for menus, was considered too. It [recommends](https://lvgl.io/docs/open/introduction/requirements) 180 KB of flash and 48 KB of memory for menus with many elements. The eyes would still need their own drawing code, and Classic keeps using today's library. So the new theme also uses today's library, LovyanGFX, which already has smooth shapes and smooth fonts.

## 4. The new eyes

![New expressions](ui_preview/expressions.png)

Shapes, cyan, red, pink and background are measured from your picture. "Angry", "On guard", "Furious" and "Asleep" are its last four faces.

| Expression | Used for | Emotion it replaces today |
| :--- | :--- | :--- |
| Calm | Normal state | `NEUTRAL` |
| Happy | Touch, good answers | `HAPPY` |
| Love | Long petting | `LOVE` |
| Excited | Three taps, alarm | `EXCITED`, `INNOCENT`, `ALARM_RINGING` |
| Curious | New sounds, being picked up | new |
| Confused | Did not understand | `CONFUSED` |
| Sad | Errors, sad answers | `SAD` |
| Angry | Shaken, poked | `ANGRY` |
| Furious | Disturbed in guard mode | `WARNING_ANIM` |
| On guard | Guard mode | `GUARDING` |
| Scared | Loud noise, falling | `PANIC` |
| Dizzy | Shaken or turned | `DIZZY` |
| Sleepy, Asleep | Nobody there | `SLEEPY`, `ASLEEP`, `WAKEUP` |
| Listening, Thinking, Speaking | Voice chat | icons in front of the eyes |
| Wink | A short tap | new |

Rules for movement:

- **Nothing switches, everything moves.** Each number is pulled to its new value by a spring with a little bounce.
- **Layers.** Expression, gaze, blink, breathing, tilt of the robot and short reactions are added together. A blink works in every expression, and a reaction never freezes the gaze.
- **Speaking.** The eyes move with the loudness of the robot's own voice.
- **Colours.** Five eye colours to choose from. Furious, Love and Sad always have their own colour.

## 5. The new reactions

Today one event always gives the same face for about 2 seconds. In the new theme each event has 2 to 4 short scenes. The robot never plays the same one twice in a row.

| What happens | Today | New |
| :--- | :--- | :--- |
| Tap the sensor | Happy face | Wink, a glance and a smile, or a small hop |
| Three taps | Playful face | Giggles, then winks |
| Hold the sensor silently | Happy face and purring | Builds up: smile, then eyes closed and purring, then hearts. When you stop, it looks after your hand |
| Tap an eye on the screen | That eye closes, angry after three | The eye squeezes shut and the other one looks at it. After three it turns away, annoyed |
| Stroke across the face on the screen | Nothing | Tickled |
| Pick it up | Eyes slide | Startled, looks down, then curious |
| Shake it | Dizzy or angry | Dizzy for as long as you shake, blinks it off, grumbles |
| Loud noise | Only in guard mode | Startled, looks both ways, calms down |
| Somebody speaks nearby | Nothing | Looks up for a moment, but only once in a while |
| "Hey two point one" | Playful face | Eyes wide open at once: "yes?" |
| Question, thinking, answer | Icon in front of dark eyes | The eyes themselves listen, think and speak |
| Nobody is there | Looks around, sleeps after 2 minutes | Looks around, peeks at the clock, yawns, sighs. Sleeps sooner at night |
| Wake it up | Surprised, then happy | One eye first, a stretch, then a smile. Slower at night |
| Guard mode | Siren and warning sign | Narrow eyes that scan. If disturbed, furious |
| Wi-Fi lost | Yellow icon | Yellow icon, and it looks puzzled once |

**Mood.** Two hidden values, energy and affection, change slowly. Petting raises affection, shaking lowers it, the late evening lowers energy. The mood decides which scene is chosen and how lively the robot is. It is never bad for long, and it does not nag.

**Who wins** when several things happen: ringing, then voice chat, then guard mode, touch, movement, sounds, and last the idle scenes.

**What stays:** the touch rule you agreed to (hold and speak is a chat, hold silently is petting, nothing is sent while petting), and no motor while the robot listens or sleeps.

A setting called **Liveliness** has three steps: Calm (only answers to you), Normal and Playful (more idle scenes).

## 6. The new screens and controls

**From the face** there are only three things to learn:

1. Tap the bar at the bottom, or swipe up: the **quick panel**.
2. Tap or hold the sensor: play or talk.
3. Tap the back arrow, or swipe right: one step back.

Every swipe also has a button, because swipes are less reliable on this type of touch screen. The middle of the face belongs to the robot, so stroking it never opens a menu.

| Screen | What is on it |
| :--- | :--- |
| **Face** | Large eyes, the time, and icons only when they matter: alarm, timer, no Wi-Fi |
| **Chat** | Your question small, the answer large. The words turn bright as the robot says them. Drag to see older messages |
| **Quick panel** | Volume, timer, alarm, clock, last chat, quiet mode, settings |
| **Clock** | Large digits, date and weather. Tap the weather for details |
| **Weather** | Temperature, feels like, humidity, wind. The eyes react to it |
| **Timer** | A ring that empties, "+1 min" and "Stop" |
| **Ringing** | Two wide buttons: Snooze and Stop |
| **Settings** | Five groups on one page, no scrolling |

**Taps needed**, counted from the face:

| | Today | New |
| :--- | ---: | ---: |
| Change the volume | 2 and a slide | 1 and a slide |
| Show the clock | 3 | 2 |
| Open the timer or alarm | 2 | 2 |
| Mute the robot for the night | 3 and a slide, and the alarm is then silent too | 2, the alarm still rings |

**Where every setting goes.** Nothing is lost:

| Group | Contains |
| :--- | :--- |
| Connection | Wi-Fi, AI key (by phone or typed) |
| Face | Theme, eye colour, liveliness |
| Sound, touch | Volume, vibration, quiet mode (now, or every night between two times) |
| Clock, weather | City, clock colour, 12 or 24 hours, Celsius or Fahrenheit, time on the face |
| System | Welcome guide, restart, erase all settings |

Quiet mode means dark eyes, no vibration and no sound except the alarm.

**Easier to read and touch:** main text is at least as large as today (capitals about 2 mm), and only short labels next to an icon are slightly smaller. All text and background pairs in the preview reach a contrast of 5 or more. The setup keyboard gets the new colours, but its keys cannot grow on this screen.

## 7. How Classic stays exactly as it is

- `RobotEyes`, `ChatUI`, `ClockUI`, `Animations` and `WarningAnimation` are not edited at all.
- Its reactions stay in `loop()`, where they are. The first plan was to move them into a file of their own. Stage 2 leaves them alone instead: the new reactions only watch the robot's state and never change it, so they cannot change Classic.
- The one visible change is a **Theme** button on Classic's Display page. Without it there would be no way back to the new theme.
- **Proof:** the robot's own screen code already runs on the PC. After every stage, 60 Classic screens are drawn with the old and the new code and compared dot by dot. On the robot, the touch and keyword tests from the earlier work are repeated with Classic switched on.

## 8. For whoever builds it

**Files**

| File | Job |
| :--- | :--- |
| `main.cpp` | Still has the logic of both themes: chat, guard mode, sleep, ringing |
| `nova/Face.cpp` | The 13 numbers per eye, springs, gaze, blinks. No drawing |
| `nova/FaceRenderer.cpp` | Draws the eyes and sends only what changed |
| `nova/Expressions.h` | The table of expressions |
| `nova/Behaviour.cpp` | Watches the robot, and decides expression, scene, gaze and vibration. Also mood and priorities |
| `nova/Scenes.h` | The table of scenes, two or more for each event |
| `nova/Views.cpp` | The screens: face, chat, panel, clock, weather, timer, alarm, ringing |
| `nova/NovaUI.cpp` | Which screen is shown, and what a touch means |
| `nova/Stage.cpp` | Puts screen and eyes together and sends only what changed. Moves the eyes and slides the screens |
| `nova/Painter.cpp`, `Controls.cpp` | Cards, texts, icons, the timer ring, the wheels |
| `scripts/make_fonts.py` | Makes `nova/FontData.cpp` from the font and draws the icons |

- `eyes` stays the shared state for emotion, time and weather, because `llmTask`, `weatherTask` and `GroqClient` write to it. The new theme only reads it, under `eyes.mutex`. The 11 emotion tags in the prompt stay the same.
- `loop()` gives `Behaviour` what the robot senses (`Senses`), and `Behaviour` finds the events in it: taps, petting, being picked up or shaken. `loop()` reports noise, the robot's name, touches of the screen and a lost Wi-Fi directly.
- Recording, ringing, timer, alarm, Wi-Fi and page jobs stay in `loop()`, shared by both themes. `chatActive` keeps its meaning.
- The setup pages (`WifiSetupUI`, `CitySetupUI`, `ApiKeyUI`, `WelcomeUI`, `KeyboardPage`) keep their logic. Their colours and fonts move from constants in `TouchPage.h` into a style that each theme supplies. With Classic's style the pictures must be identical.
- New NVS entries: `theme`, `eye_col`, `lively`, `quiet`, `quiet_nights`, `quiet_from`, `quiet_to`, `h12`, `unit_f`, `face_time`.
- `weatherTask` also has to keep `feels_like`, `humidity` and `wind.speed`.

**Speed.** The display bus really runs at 40 MHz, so a full screen takes 31 ms and today's face area 12 ms. In the preview, the changed area of the new eyes was measured at 50 pictures a second, with one box per eye:

| Expression | Average | Largest |
| :--- | ---: | ---: |
| Calm | 2.8 ms | 5.5 ms |
| Happy | 3.3 ms | 5.0 ms |
| Excited | 6.0 ms | 6.6 ms |
| Asleep | 0.3 ms | 4.5 ms |
| Small eyes in the settings | 0.1 ms | 0.4 ms |

Goal: 50 pictures a second for the eyes (Classic about 43), 25 or more while a panel slides, and nothing sent while nothing moves.

**Measured in stage 1:** 58 to 62 pictures a second in every expression, 46 while dizzy. The program aims at 60. The first version made only 26 to 45. Three things made it fast:

- Every shape is a formula for the distance to its edge, so the drawing jumps from edge to edge and calculates only the pixels there. A test on the PC compares this with drawing pixel by pixel.
- One small buffer is sent while the next rows are being calculated, so sending costs almost no time. Later screens should do the same.
- Divisions, `sqrtf()` and everything with `double` (also Arduino's `PI`) run in software on this chip. They must stay out of the loops.

**Measured in stage 3:** 53 to 62 pictures a second on every screen, and 26 to 41 while a screen slides in, the slowest during a chat. Afterwards the display was read back: on every screen it showed exactly the intended picture.

**Measured in stage 4:** 55 to 62 pictures a second on every settings page, and 25 to 39 while a page slides in. The setup pages (Wi-Fi, city, AI key, welcome guide) are the same code in both themes. The eyes stay on them, and look worried when something fails.

**Memory**

| | Free now | New theme needs |
| :--- | ---: | :--- |
| Program storage | 880 KB | 146 KB for the screens and fonts of stage 3, 62 KB for the settings of stage 4. 630 KB are left |
| Slow memory (PSRAM) | several MB | about 300 KB for the two layers. 3.3 MB are left |
| Fast memory | 36 KB at the lowest point | 4 KB for two line buffers (built in stage 1) |

Fast memory is the tight one. In stage 1 it never fell below 45 KB, also during a spoken chat, in stage 3 not below 38 KB, and in stage 4 not below 35 KB.

**Fonts:** Nunito (OFL licence) as smooth VLW fonts in 17, 19 and 22 px, and digits only in 40, 54 and 78 px.

## 9. The stages

Each stage is built on its own git branch, tested on the robot by me, and then tried by you. The next one starts only when you are happy.

| Stage | What you get | How it is checked |
| :--- | :--- | :--- |
| **1. Eyes** (finished) | Theme switch, the new eyes with all expressions, blinks and gaze. Chat and menus still look like Classic | Pictures a second, memory, 60 Classic screens identical |
| **2. Reactions** (finished) | All reactions, mood, liveliness, listening, thinking and speaking eyes | Each event triggered by software, then by hand. No petting that turns into a chat |
| **3. Daily screens** (finished) | Quick panel, chat, clock, weather, timer, ringing, quiet mode | Simulated touches on every button, alarm and timer over an open screen |
| **4. Settings** (ready to try) | New settings and new colours for Wi-Fi, city, AI key, keyboard and welcome guide | The same tests as when those pages were built |
| **5. Finish** | Fine-tuning, long test, updated guides, New becomes the normal theme | Several hours without a restart or lost memory |

Classic works at every stage, so there is always a way back.

## 10. Risks

| Risk | What we do |
| :--- | :--- |
| Eyes without pupils feel cold | You tried them after stage 1 and liked them, with a slightly lighter centre |
| Drawing smooth eyes is too slow | Solved in stage 1, see section 8 |
| Dark blue looks grey on this display, because its light is always fully on | Compare with black in stage 1 |
| Too little fast memory for chat and TLS | Measured in every stage during a real chat |
| Classic breaks while New is built | Its logic stays where it is, and the comparison in section 7 runs after every stage |
| Too many reactions become annoying | Liveliness setting, pauses between scenes, no sounds without a touch |

## 11. Your decisions

1. **Do the eyes in the preview feel right?** Too large, too bouncy, too calm?
2. **Which eye colour** should be the normal one? The plan uses cyan, as in your picture.
3. **Small robot sounds** such as chirps are not in the plan. They could come later, with a switch.
