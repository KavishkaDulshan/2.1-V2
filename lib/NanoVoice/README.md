# NanoVoice

The engine of the robot's own voice: **sanoTTS nano** (voice `en_us_e12nano`, 294,642 parameters, 24 kHz) by Ampixa, from [github.com/Ampixa/sanoTTS](https://github.com/Ampixa/sanoTTS). It turns phoneme numbers into sound. The phoneme numbers come from `src/Pronouncer.cpp`, and the weights from `speech_data/speech.dat`.

| File | Where it is from | Licence |
| :--- | :--- | :--- |
| `snt_nano.c`, `snt_nano.h`, `snt_port.h` | `esphome/components/sanotts/`, changes are marked with "for the 2.1 robot" | MIT |
| `nano_q8_meta.h` | `mcu/models/en_us_e12nano/` | MIT |
| `snt_matvec_esp32s3.c` | `esphome/components/sanotts/snt_matvec_esp32s3_asm.c`, only the comments changed | MIT |
| `snt_port_esp32s3.c` | Written for this robot | - |

The sanoTTS repository as a whole is GPL-3.0, because its text part contains espeak-ng. None of that is used here. Only take files with an MIT notice from it.

What is different from the original: the weights stay in PSRAM and the vector instructions read them there. The original copies them to internal RAM first and needs 72 KB of it, which the robot does not have to spare. The sound is identical, bit for bit. A new option, `skip_silence`, leaves out most of the silence at the start, so the first word comes sooner.

`-fno-gcse` in `library.json` is needed because GCC 8.4 crashes on `snt_nano.c` without it. `NANO_FRAME_CHUNK` is how much sound is made at a time (64 frames are 0.7 s): less gives a faster start, more is a little faster overall.
