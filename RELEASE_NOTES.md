## TGWatch v0.10

First public release of TGWatch, a compact Wi-Fi talkgroup activity monitor for the **Waveshare ESP32-C6-Touch-LCD-1.47**.

### Highlights

- Monitors **HamThings** and **BrandMeister** Last Heard feeds simultaneously.
- Empty talkgroup filter by default: all group-call talkgroups are accepted.
- Configurable numeric prefix or exact favorites list of up to 32 talkgroup IDs.
- Clearing either filter mode disables filtering.
- User-entered prefixes and favorites persist across restarts.
- Ongoing calls are highlighted with a **TX** indicator and sorted before ended calls.
- Horizontal swipe switches between HamThings and BrandMeister.
- Light and Dark brightness profiles with web-based adjustment.
- Wi-Fi, filter, selected network, and brightness settings are stored persistently.

### Installation

For a first installation, use `TGWatch-esp32c6-full.bin` or the included flashing script.

For updates from an existing TGWatch installation using the same partition layout, `firmware.bin` can be flashed while preserving settings.

See `docs/INSTALLATION.md` for complete installation and recovery instructions.

### Hardware

These binaries are intended for the **Waveshare ESP32-C6-Touch-LCD-1.47 Touch version**.

They are not intended for the non-touch model.

### Verification

SHA-256 checksums for the distributed firmware binaries are included in `SHA256SUMS.txt`.

TGWatch original project code is released under the **MIT License**. Third-party components remain subject to their respective licenses and notices.
