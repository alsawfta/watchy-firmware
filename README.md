# Lorenz Watchy

Arduino/C++ firmware for **SQFMI Watchy v3** (ESP32-S3, 8 MB flash). The watch has 11 selectable faces, including an animated Lorenz attractor, plus views for weather, battery, prayer times, lunar phase and connectivity. Up and Down change views. Menu opens Settings. [Watch face guide](LorenzWatchy/WATCH_FACES.md)

## Choose your city

A fresh watch starts in UTC with an empty city and automatic location off. The clock works offline. Local weather, prayer times, sunrise and sunset use the city you choose.

1. Press **Menu**, highlight **Choose city (phone)** and press **Menu** again. On a fresh watch this row is already highlighted.
2. If the watch needs Wi-Fi, join its temporary **Lorenz Watchy** network with the password on the display. Open `http://192.168.4.1/`, select your Wi-Fi network and save it.
3. The watch opens the city setup page on a new temporary network. Rejoin **Lorenz Watchy** with the **new password on the display**. Open `http://192.168.4.1/` and sign in as `watchy` with that same password.
4. Enter your city or postal code and two-letter country code. You can narrow the search with a full state or region name. Tap **Search**, then tap the matching place. The watch saves that city and its timezone before fetching weather and prayer times.

Use **Choose city (phone)** again to move. **Sync saved city** retries the data download. **Find city by IP** performs a one-time approximate location lookup. Turning on **Auto location** also allows lookups when the connected network changes. Choosing a city manually switches automatic location off. Updating a watch with valid saved settings preserves its existing city and Wi-Fi profiles.

City search and weather use Open-Meteo. Prayer calendars use AlAdhan. The IP-location options use ipwho.is. Wi-Fi profiles live on the watch. City search sends the search terms to the geocoder, and data sync sends the selected coordinates to the weather and prayer services.

## Build

Install Git, Python 3.9 or newer, and Arduino CLI. These commands use Arduino CLI 1.5.1 and ESP32 core 3.3.12. Run them from the directory containing this README. On systems where Python is named `python3` or `py -3`, use that command for the preparation step. [Arduino CLI installation](https://arduino.github.io/arduino-cli/latest/installation/) · [Espressif board package](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)

Install the board core and pinned libraries. The project includes its own ArduinoJson 7 header. The separately installed `Arduino_JSON` library is required by Watchy.

```sh
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib update-index
arduino-cli lib install --no-deps "Adafruit BusIO@1.17.4" "Adafruit GFX Library@1.12.6" "Arduino_JSON@0.2.2" "DS3232RTC@3.1.2" "GxEPD2@1.6.9" "NTPClient@3.2.1" "Rtc_Pcf8563@1.0.3" "Time@1.6.1" "WiFiManager@2.0.17"
```

Prepare and compile the patched library.

```sh
python tools/prepare_watchy.py
arduino-cli compile --fqbn "esp32:esp32:esp32s3:FlashSize=8M,PartitionScheme=default_8MB,FlashMode=dio,USBMode=hwcdc,CDCOnBoot=cdc" --library .deps/Watchy --output-dir build LorenzWatchy
```

The preparation step verifies the Arduino Library Manager archive for Watchy 1.4.15 and applies the included patch to a project-local copy in `.deps/Watchy`. To use a previously downloaded archive, run `python tools/prepare_watchy.py --archive /path/to/Watchy-1.4.15.zip`. The compiled application is `build/LorenzWatchy.ino.bin`. Build products may contain your local build paths and are ignored by Git. [Driver patch](patches/watchy-1.4.15.patch)

### Upload to a Watchy v3

Connect the watch over USB and run `arduino-cli board list`. Replace `YOUR_PORT` with the port for your watch. This command writes the built firmware to the connected watch.

```sh
arduino-cli upload --port YOUR_PORT --fqbn "esp32:esp32:esp32s3:FlashSize=8M,PartitionScheme=default_8MB,FlashMode=dio,USBMode=hwcdc,CDCOnBoot=cdc" --input-dir build LorenzWatchy
```

### City setup checks

The host-side checks exercise first-run defaults, same-named places, malformed geocoding results and cache invalidation after a city change. With a C++17 compiler, run these commands after building.

```sh
c++ -std=c++17 tests/city_setup.cpp -o build/city_setup_test
./build/city_setup_test
```

## License

The original firmware, tooling and patch contributions are licensed under GPL-3.0-only. Third-party code and data retain their own terms. [GPLv3](LICENSE) · [Third-party notices and patch details](THIRD_PARTY.md)
