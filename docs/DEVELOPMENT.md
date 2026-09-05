# Building and development

## Dependencies

| Component | Version used |
|---|---|
| Espressif Arduino ESP32 core | 3.3.1 |
| ArduinoJson | 7.4.2 |
| WebSockets (Links2004) | 2.7.1 |
| Adafruit ST7735 and ST7789 Library | 1.11.0 |
| Adafruit GFX Library | 1.12.6 |
| Adafruit BusIO | 1.17.4 |
| esptool | 5.1.0 |

WiFi, Network, NetworkClientSecure, WebServer, DNSServer, Preferences, SPI, and Wire are included in the ESP32 core.

## Arduino IDE

Open `TGWatch/TGWatch.ino` and install the dependencies above. Select **ESP32C6 Dev Module**, CPU **160 MHz**, USB CDC On Boot **Enabled**, Flash Size **4MB**, Partition Scheme **Huge APP (3MB No OTA/1MB SPIFFS)**, Flash Mode **QIO**, and Flash Frequency **80MHz**. The core uses a DIO image header and QIO bootloader for this option.

## Arduino CLI

Install Arduino CLI and add it to PATH:

```sh
python scripts/build.py --setup
# Subsequent builds:
python scripts/build.py
```

Output goes to `build/` without replacing release binaries. The setup command downloads the pinned core and library versions listed above. The CLI workflow is supplied for reproduction but was not run end-to-end in the preparation environment. Release binaries were built directly with official Espressif GCC and core 3.3.1 flags. Byte-for-byte reproducibility is not claimed.

## Hardware-independent tests

Use a C++17 compiler and the ArduinoJson `src` directory:

```sh
g++ -std=c++17 -I TGWatch -I /path/to/ArduinoJson/src tests/test_activity.cpp -o test_activity
./test_activity
g++ -std=c++17 -I TGWatch tests/test_swipe.cpp -o test_swipe
./test_swipe
```

Windows executables use `.exe`. The activity test also accepts JSON frame captures for replay; real feed captures are not distributed here.

## GPIO map

| Function | GPIO |
|---|---|
| LCD SCLK / MOSI | 1 / 2 |
| LCD CS / DC / RESET | 14 / 15 / 22 |
| Backlight PWM | 23 |
| Touch SDA / SCL | 18 / 19 |
| Touch IRQ / RESET | 21 / 20 |
| microSD CS, held inactive | 4 |
| Application button | 8 |

Landscape LCD at 320 × 172, SPI at 20 MHz, backlight PWM at 5 kHz/8 bits. The panel is JD9853; the ST7789 library supplies compatible DCS drawing commands, combined with a JD9853 initialization sequence derived from the Waveshare Touch example.

Touch coordinates match the Adafruit rotation: for `ROTATION=1`, `x=319-rawY`, `y=171-rawX`. This was corrected using recorded hardware coordinates. Do not substitute the Arduino_GFX example's transform without checking orientation.

## Code layout

- `ActivityStore.h`: filtering, expiry, bounded storage, TX-first sorting.
- `TalkgroupFilter.h`: numeric prefix or exact favorites matching; atomic validation and a 32-ID limit.
- `FeedParser.h`: converts both feed schemas and distinguishes live from ended calls.
- `SwipeDetector.h`: one network change per gesture.
- `TrustAnchors.h`: public CA certificates for TLS connections.
- `.ino`: hardware, unified web UI, Wi-Fi setup, mDNS, and network connections.

NVS keys `dayLevel`, `nightLevel`, and `night` retain their historical names for compatibility; the UI calls the profiles **Light** and **Dark**. `/brightness` still uses `mode=day` or `mode=night`, with `percent=1..100` in POST requests. GET returns the current profile and percentage.

`/wifi` GET returns the saved SSID, current IP address, setup-mode state, and hostname without exposing the saved Wi-Fi password. POST accepts a new SSID and password, or an explicitly open network, saves the credentials in NVS, and restarts the device.

`/filter` GET returns `mode` and `value`. POST accepts URL-encoded `mode=prefix&value=222` or `mode=favorites&value=222,22261,91`. Invalid data returns HTTP 400 without modifying the filter. NVS stores `filterMode` and `filterValue`. Successful changes clear both activity stores and reconnect their feeds.

Run `tests/test_filter.cpp` with the same includes as `test_activity.cpp` to verify prefix matching, exact favorites, deduplication, invalid values, integer overflow, the 32-entry limit, and both feed parsers.

The NVS namespace remains `tg222` for compatibility with earlier releases. Renaming the project does not reset saved settings.

An empty or whitespace-only filter value disables filtering in either mode. Missing NVS configuration defaults to an empty prefix. Explicit saved filters remain active after firmware updates. Zero is only the internal sentinel for no prefix; entering the text `0` is rejected.
