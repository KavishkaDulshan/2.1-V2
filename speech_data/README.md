# The robot's own voice

`speech.dat` holds everything `src/RobotVoice.cpp` needs to speak without the internet. `pio run -t upload_voice_model` writes it to the `speech` partition. It is in the repository, so nothing here has to be made again unless the voice or the pronunciation of a word changes.

| Part | Made from | Licence |
| :--- | :--- | :--- |
| Dictionary and spelling rules | `misaki/data/us_gold.json` from [github.com/hexgrad/misaki](https://github.com/hexgrad/misaki), commit `e820629b96334db28227df37f280e4836d46fadb` | Apache-2.0, see `LICENSE.Apache-2.0` |
| Weights of the voice | `front_q8.bin` and `model_q8.bin` from `mcu/test/fixtures/en_us_e12nano/` in [github.com/Ampixa/sanoTTS](https://github.com/Ampixa/sanoTTS), commit `9d25bf9` | MIT, see `lib/NanoVoice/LICENSE.MIT` |

**Changes to the dictionary:** it is packed into a smaller format, words that the robot needs were added (the `EXTRA` list in `scripts/make_speech_data.py`), and rules that turn spelling into sounds were learned from it. The rules are used for words it does not have. The weights are unchanged.

## Making it again

```
python scripts/make_speech_data.py us_gold.json front_q8.bin model_q8.bin speech_data/speech.dat
```

It needs only Python and takes about a minute. To correct a word, add it to `EXTRA` in the script. The inputs used for this file have these SHA-256 sums:

```
dc414872a49a28ae6c141463d502fd945f3b2fde040484fdc47d00cc4612686f  us_gold.json
ec5538b3bb079dcff880ed2dcbd94f2a7587669cf05ad44844dcca50dcb4273b  front_q8.bin
5d7fef542537263392cac522daf10b0e5039309d7985ef4e74bdced06a583c97  model_q8.bin
```
