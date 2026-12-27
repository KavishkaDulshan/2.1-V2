# To do later

Things that are decided but wait until the new look ([UI_REVAMP_PLAN.md](UI_REVAMP_PLAN.md)) is finished.

## 1. New voice commands

The robot recognises them itself (MultiNet7), so they need no recordings, no training and no Groq requests. They work like "go to sleep": without holding the sensor.

| Phrase | What the robot does |
| :--- | :--- |
| "Set a timer for five minutes" (also one, ten and thirty) | Starts the timer |
| "Cancel the timer" | Stops the timer |
| "Show the clock" / "Show your face" | Switches the screen |
| "What time is it" | Says the time |
| "How is the weather" | Says the weather for the chosen city |
| "Volume up" / "Volume down" | Changes the volume |
| "Stop the alarm" | Stops the ringing |

To know before starting:

- Only fixed phrases work. "Seven minutes" needs its own line.
- More phrases mean more chances for a false trigger. Test them against hours of normal speech, as was done for the first three, and drop the ones that cause trouble.
- "Stop the alarm" has to be heard over the robot's own ringing. That may not work.
- Each phrase is a line in the `PHRASES` table in `src/MultiNet.cpp`, plus the action in `src/main.cpp`.

## 2. Small fixes

- [ ] **Weather key:** it is visible in `src/main.cpp` on GitHub. Create a new key on the OpenWeather website, because the old one stays in the git history. Then keep the new one out of git and use HTTPS.
- [ ] **Sleep:** a robot that stands tilted by more than about 12 degrees counts as "moved" all the time, so it never falls asleep and stays angry in guard mode. React to changes in tilt, not to the tilt itself.
- [ ] **Start:** the screen stays blank for 3 seconds. Show a start picture at once.

## 3. Left over from the improvement plan

Details are in [ROBOT_IMPROVEMENT_PLAN.md](ROBOT_IMPROVEMENT_PLAN.md), under the same numbers.

- [ ] Volume: check by ear whether 100% distorts, then set a clean maximum (23h).
- [ ] Motion sensor: read it 20 times a second, not in every loop (28).
- [ ] Lost Wi-Fi: wait longer after each failed try (31).
- [ ] Sending a question to Groq sometimes stops for 2 seconds. The cause is unknown (24).

The new look covers 12-hour time and Fahrenheit (23g). The Classic theme stays as it is, so items 25, 26 and 29, which would mean editing its files, are dropped.
