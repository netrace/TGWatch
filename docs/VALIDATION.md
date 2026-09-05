# Validation — v0.11

- v0.11 compiled and uploaded successfully to Waveshare ESP32-C6-Touch-LCD-1.47 Touch hardware from macOS using Arduino CLI.
- Unified local web interface verified for Wi-Fi configuration, talkgroup filtering, and Light/Dark brightness control.
- `tgwatch.local` mDNS access verified on the local network.
- Current local IPv4 address display verified on the LCD.
- Wi-Fi credentials remain stored in device preferences and are not returned by the web API.
- Release binaries are regenerated from the tested build and verified against `SHA256SUMS.txt`.

# Validation — v0.10 English edition

- English firmware rebuilt with official Espressif tools and Arduino core 3.3.1.
- English v0.10 flashed on ESP32-C6 Touch hardware with esptool hash verification.
- Simultaneous HamThings and BrandMeister reception was observed over serial during development.
- C++ tests pass for prefix filtering, 59/60-second expiry, deduplication, sorting, capacity, both schemas, callsign/source separation, live/history state, call end, long calls, out-of-order ends, timeout, and disconnect.
- Swipe tests cover both directions, debounce, taps, vertical movement, timeout, and timer wrap.
- Filter tests passed for prefix matching, exact favorites, duplicate removal, invalid input, integer overflow, the 32-entry limit, and both feed parsers.
- The live `/filter` API was tested with prefix 91, a favorites list, duplicate IDs, and rejected invalid input. The filter was then cleared to accept all talkgroups.
- Development replay tests passed with 219 HamThings and 290 BrandMeister records. Captures are not included.
- The admin was observed in a browser; HTTP 200, reading, changing, and restoring brightness were checked on the device. The English admin screenshot was captured from the device.
- The touch orientation correction was checked against five recorded taps. Final physical click confirmation remains a manual hardware check.
- The flashing script was checked with `--verify-only`; it was not used for an additional hardware flash during packaging.
- The documented Arduino CLI build was not validated end-to-end in this environment. See DEVELOPMENT.md.

LCD previews are reconstructed with demonstration data. The admin image is a browser screenshot of the English firmware served by the device.
