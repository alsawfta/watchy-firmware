# Third-party notices

## Code and data in this source release

| Component | Terms | Use |
| --- | --- | --- |
| [SQFMI Watchy 1.4.15](https://github.com/sqfmi/Watchy/tree/v1.4.15) | [SQFMI MIT notice](licenses/Watchy-MIT.txt) | Arduino watch library. The release includes a patch against this version. |
| [GxEPD2](https://github.com/ZinggJM/GxEPD2) by Jean-Marc Zingg | [GPLv3](LICENSE) | Watchy's display driver is derived from GxEPD2. The display changes in the patch retain these terms. |
| [ArduinoJson 7.4.3](https://github.com/bblanchon/ArduinoJson/tree/v7.4.3) by Benoit Blanchon | [MIT](licenses/ArduinoJson-MIT.txt) | Amalgamated JSON parser in `LorenzWatchy/ArduinoJson.h`. |
| [SunCalc 1.9.0](https://github.com/mourner/suncalc/tree/v1.9.0) by Vladimir Agafonkin | [BSD-2-Clause](LorenzWatchy/SunCalc-LICENSE.txt) | Solar geometry and lunar illumination calculations in `Calculations.h` and `FaceMath.h`. |
| [POSIX Timezone Database](https://github.com/nayarsystems/posix_tz_db) | [Upstream MIT notice](LorenzWatchy/Timezone-LICENSE.txt) | IANA name to POSIX rule mapping in `Timezones.h`. |

## Watchy patch

`patches/watchy-1.4.15.patch` contains the library changes through October 29, 2026. It applies to the published Watchy 1.4.15 Arduino archive. The archive's SHA-256 is `3a70604397669499ef07f9a2f06b07c7445cdf50a4c83faa256622ff0d1dc812`. The preparation script verifies this checksum before applying the patch. [Upstream archive](https://downloads.arduino.cc/libraries/github.com/sqfmi/Watchy-1.4.15.zip)

| Patched files | Changes |
| --- | --- |
| `src/Display.cpp`, `src/Display.h` | Update both e-paper image buffers after refresh, retain panel state across frames, and expose display sleep and resume diagnostics. |
| `src/Watchy.cpp`, `src/Watchy.h` | Apply the selected timezone, keep network time in UTC, adapt the base weather reader for Open-Meteo and allow the sketch to override display and sleep behavior. |
| `src/Watchy32KRTC.cpp` | Handle empty or invalid clock input and let the selected timezone determine daylight-saving time. |

## Dependencies installed for a build

The board core and libraries are fetched separately. Their pinned versions are in the [build instructions](README.md#build). Keep their notices with redistributions as their respective terms require.

| Dependency | Upstream terms |
| --- | --- |
| Arduino-ESP32 and ESP-IDF components | [Core license and component notices](https://github.com/espressif/arduino-esp32/tree/3.3.12) |
| Adafruit GFX and Adafruit BusIO | [GFX BSD license](https://github.com/adafruit/Adafruit-GFX-Library/blob/master/license.txt) and [BusIO MIT license](https://github.com/adafruit/Adafruit_BusIO/blob/master/LICENSE) |
| Arduino_JSON | [LGPL-2.1-or-later](https://github.com/arduino-libraries/Arduino_JSON) |
| DS3232RTC and Rtc_Pcf8563 | [DS3232RTC GPLv3](https://github.com/JChristensen/DS3232RTC) and [Rtc_Pcf8563 LGPL-3.0-or-later](https://github.com/orbitalair/Rtc_Pcf8563) |
| Time and NTPClient | [Time LGPL-2.1-or-later](https://github.com/PaulStoffregen/Time/blob/v1.6.1/Time.cpp) and [NTPClient MIT notice](https://github.com/arduino-libraries/NTPClient/blob/master/NTPClient.cpp) |
| WiFiManager | [MIT](https://github.com/tzapu/WiFiManager/blob/master/LICENSE) |
| Fonts used by the libraries | [GNU FreeFont](https://www.gnu.org/software/freefont/) and [DSEG SIL Open Font License 1.1](https://www.keshikan.net/fonts-e.html) |

The upstream Watchy package also contains Bosch's BMA4/BMA423 sensor drivers. Their file headers carry separate terms concerning use with Bosch hardware. Before redistributing a compiled image or a complete copy of the upstream library, review those driver terms and the corresponding-source requirements of the GPL components. [Bosch notices from Watchy 1.4.15](licenses/Bosch-sensor-notices.txt) · [GPLv3, section 6](https://www.gnu.org/licenses/gpl-3.0.html#section6)
