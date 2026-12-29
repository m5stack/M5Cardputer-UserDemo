# Cardputer ADV User Demo

User demo source code of [Cardputer ADV](https://docs.m5stack.com/en/products/sku/K132-Adv).

## LoRaChat

Connect the correct Cap and its approved antenna before opening LoRaChat.
The radio stays off until you select a region and press **Enter**. Select
again each time you open the app. **Tab** returns to region selection and
**Home** exits. Both stop GPS broadcasts.

| Selection | Radio settings | Hardware and use |
| --- | --- | --- |
| **1** Japan | 922.0–923.4 MHz in 200 kHz steps, BW 125 kHz, SF7, CR 4/5, 9 dBm setting | [Cap LoRa-1262 (U214)](https://docs.m5stack.com/en/cap/Cap_LoRa-1262), including the Cardputer Mesh Kit. Use **Left/Right** (comma or slash) to choose the same channel on both devices. |
| **2** Other | 868.0 MHz, BW 500 kHz, SF7, CR 4/5, 10 dBm setting | For compatibility with earlier UserDemo versions. Use only outside Japan where the complete profile is permitted. |

Press **Enter** to send a message. A blocked or failed send keeps the draft.
To broadcast your location in plain text, enter `gps`. Press **Enter** again
to stop. Broadcasts require a fix less than five seconds old and run at most
once every five seconds in Japan or once per second on the legacy profile.
The separate GPS app only starts the GPS receiver.

### Japan profile

The U214 profile follows certificate **211-251216**. The displayed power is
the SX1262 setting. At BW 125 kHz the rated antenna-port output is 5 mW.
See the [test configuration](https://fccid.io/m/fd3989e3dec98a22984dc0d4f746ea04f12f27911f49d443a6bf930857ac3b6d.pdf#page=5)
and [measured power](https://fccid.io/m/fd3989e3dec98a22984dc0d4f746ea04f12f27911f49d443a6bf930857ac3b6d.pdf#page=23).
Verify the supplied antenna, conducted power and carrier sensing on production
hardware before release. The app checks the U214 expander and P0 antenna switch.
It cannot identify the antenna or measure its gain.

Chat and GPS share the same transmit checks. Each JP frame includes a
random 32-bit ID for the current boot. The radio listens for at least 5 ms
before each send and blocks on RSSI at or above −80 dBm. Packet airtime
including a 1 ms margin must stay below 400 ms. A 50 ms pause follows each
send. A shared airtime budget limits all eight channels together to under
360 seconds in any hour, even across app restarts.

Run the policy tests on a host with a C++17 compiler.

```bash
c++ -std=c++17 -Wall -Wextra -Werror -I main tests/lora_policy_test.cpp -o /tmp/lora_policy_test
/tmp/lora_policy_test
```

## Build

### Fetch Dependencies

```bash
python3 ./fetch_repos.py
```

### Tool Chains

[ESP-IDF v5.4.2](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32s3/index.html)

### Build

```bash
idf.py build
```

### Flash

```bash
idf.py flash
```

## License

The [MIT License](LICENSE) covers M5Stack's code and artwork in the Cardputer ADV
factory firmware, including the `ADV-V0.3` release. The artwork includes the boot
logos (`logo.h` and `logo_adv.h`), launcher icons, status bar graphics, and other
UI images.

Third-party code and dependencies retain their respective licenses.

## Acknowledgments

This project references the following open-source libraries and resources:

- https://github.com/adafruit/Adafruit_TCA8418
- https://github.com/m5stack/M5Unified.git
- https://github.com/pikasTech/PikaPython
- https://github.com/jgromes/RadioLib
- https://github.com/raysan5/raylib
- https://github.com/mikalhart/TinyGPSPlus
- https://github.com/m5stack/M5GFX.git
- https://github.com/Forairaaaaa/mooncake_log
- https://github.com/hhuysqt/esp32s3-keyboard
- https://github.com/78/xiaozhi-esp32
- https://github.com/Forairaaaaa/mooncake
- https://github.com/Forairaaaaa/smooth_ui_toolkit
