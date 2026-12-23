# Fixed MultiNet decoders

`ctc_decoder_fixed.o` and `rnnt_decoder_fixed.o` are two objects from `libmultinet.a` in Espressif's ESP-SR **1.9.2** (ESP32-S3). Only the names of their memory functions are changed, so that they use the private pool in `src/mn_pool.c`. `platformio.ini` links them in place of the originals. Licence: ESPRESSIF MIT, use on Espressif chips only.

Why: both decoders read a search path just after freeing it, which crashes the robot when another task takes that memory in between. The CTC decoder also leaks about 5 KB per minute of speech. See espressif/esp-sr issues 225 and 226.

They must match the library version. To make them again, run `make_lib_fix.ps1 <path to libmultinet.a>`.