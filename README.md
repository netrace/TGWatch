<p align="center"><img src="docs/images/cover.png" alt="TGWatch â€” HamThings and BrandMeister" width="100%"></p>

# TGWatch

**Created by IU2VTP.**

**Your talkgroups at a glance.** A compact Wi-Fi activity monitor for the **Waveshare ESP32-C6-Touch-LCD-1.47**, featuring HamThings and BrandMeister, highlighted live calls, touch controls, and a web brightness slider.

**v0.10 Â· English edition Â· ESP32-C6 Â· Touch Â· 2.4 GHz Wi-Fi Â· All TGs by default**

[Installation](docs/INSTALLATION.md) Â· [Everyday use](#everyday-use) Â· [Building](docs/DEVELOPMENT.md) Â· [Troubleshooting](docs/INSTALLATION.md#troubleshooting)

## Features

- Monitors **HamThings** and **BrandMeister** Last Heard feeds simultaneously.
- Filters group calls using a configurable **Prefix** (empty by default: all talkgroups) or an exact **Favorites** list of up to 32 talkgroup IDs.
- Lists ongoing calls first, with a **highlighted row and TX indicator**.
- Keeps ended calls visible for **60 seconds after their latest activity**, without highlighting.
- Shows the **TG number and name** on the left, and **callsign and source node** on the right.
- Switches networks with a **horizontal swipe**. Four rows per page, automatic paging every six seconds, and a large page counter beside the title.
- Provides **Light 100%** and **Dark 15%** brightness presets, independently adjustable through the web interface.
- Saves Wi-Fi credentials, selected network, brightness profile, and custom levels on the device.

This is an activity monitor: it **does not receive or play conversation audio**. Interface text is English; talkgroup names and other feed-provided content retain their original language.

## Preview

| HamThings | BrandMeister |
|:---:|:---:|
| ![HamThings preview](docs/images/hamthings.png) | ![BrandMeister preview](docs/images/brandmeister.png) |

The LCD images are **reconstructed 320 Ã— 172 layouts**, using the firmware font and colors with demonstration data. They are not photographs or real radio activity. Physical backlight brightness is not simulated.

<p align="center"><img src="docs/images/admin-web.png" alt="English admin interface with Light and Dark profiles and brightness slider" width="720"></p>

*Browser screenshot of the English administration page served by the device.*

## Hardware

Requires a **Waveshare ESP32-C6-Touch-LCD-1.47**, with a **JD9853** display and **AXS5106L** touch controller, a USB data cable, and a 2.4 GHz Wi-Fi network with Internet access.

The **non-touch model** has different hardware. These binaries target the Touch version. The board has 8 MB of flash; this release uses a 4 MB layout with a 3 MB application partition.

[Waveshare board documentation](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47)

## Quick installation

Download or clone this repository and open a terminal in its root folder. Install esptool:

```sh
python -m pip install esptool==5.1.0
```

**First installation** â€” replace `COM17` with your board's serial port:

```sh
python scripts/flash.py --port COM17 --mode install
```

A full installation replaces the previous firmware and clears configuration within the written area. After rebooting, join **TGWatch-â€¦** using the password shown on the display, open **http://192.168.4.1/**, and enter your Wi-Fi details.

**Updating an existing TGWatch installation with the same partition layout**, preserving settings:

```sh
python scripts/flash.py --port COM17 --mode update
```

The script verifies SHA-256 hashes before flashing. See the [complete guide](docs/INSTALLATION.md) for manual offsets, bootloader mode, Linux/macOS, and recovery.

## Everyday use

| Action | Result |
|---|---|
| Swipe horizontally in either direction | Switch between HamThings and BrandMeister |
| Tap **Light / Dark** at the bottom right | Switch profiles; the label shows the current profile |
| Wait six seconds | Advance to the next page, when available |
| Open `http://DEVICE-IP/admin` | Set the selected profile's brightness from 1% to 100% |

Find the IP in your router's client list under `tgwatch`, or in the USB serial monitor at **115200 baud**. The slider applies after a short pause while dragging and saves after one second without changes. The touch button recalls those same custom levels.

The admin uses local HTTP without authentication. Use it on a trusted home network and do not expose the device's port to the Internet.

## Configure your talkgroups

Open **`http://DEVICE-IP/admin`**, find **Talkgroup filter**, and choose one of the two alternatives:

| Mode | Example | Matches |
|---|---|---|
| **Either mode** | Empty | All talkgroups |
| **Prefix** | `222` | 222, 2222, 22261, and other IDs beginning with 222 |
| **Favorites** | `222, 22261, 91` | Only these exact three talkgroup IDs |

Press **Save filter**. The setting applies to both networks and survives restarts. The lists are cleared and the feeds reconnect to populate the new selection. Allow approximately one minute for fresh activity; BrandMeister has no initial history request.

![Talkgroup filter in the web admin](docs/images/admin-filter.png)

Leave the field empty to accept all talkgroups, or enter one positive numeric prefix or up to 32 distinct, comma-separated favorite IDs. Spaces around commas are allowed; duplicates are merged. Values must be between 1 and 4294967295 without leading zeros. Invalid input leaves the previous filter unchanged. The LCD header shows the prefix or **Favorites**. The filter modes are alternatives, not combined rules.

## Reading the rows

**TX** means the feed reports a call in progress. When it ends, the row loses its highlight and stays in the list for one minute after its latest activity. Ongoing calls precede ended calls; each group is sorted newest first.

The `1/2` counter beside the title shows the current page and total pages. Sorting applies to the entire list: pages rotate automatically, so TX rows are not pinned on every page.

Missing fields appear as `Name unavailable`, `--`, or `via --`. The source field uses the repeater/node reported by the feed; if unavailable, it may show a link type such as OpenBridge.

## Feeds and limitations

- [HamThings Last Heard](https://www.hamthings.it/lastheard.html): Intermediate/Final events and call state.
- [BrandMeister Last Heard](https://brandmeister.network/): Session-Start, Session-Update, and Session-Stop events.
- BrandMeister populates from live events after connecting; history is partial during the first minute. HamThings also supplies initial records.
- Activity depends on events published by the services, not direct RF detection. If an end event is missing, TX expires after five minutes without updates. Disconnecting removes the highlight.
- Up to 128 talkgroups per network. Long names are shortened; the LCD font supports ASCII text.
- USB updates only; no OTA support in this release.

An independent, unofficial project, not affiliated with Waveshare, HamThings, or BrandMeister.

## Repository layout

```text
TGWatch/     Arduino sketch, feeds, touch, and activity logic
firmware/         Full image, application, and boot components
scripts/          Hash-checked flashing and Arduino CLI build helpers
tests/            Hardware-independent C++ tests
docs/             Installation, development, images, validation notes
SHA256SUMS.txt    Checksums of the distributed firmware binaries
```

The English binaries were rebuilt from the included sources and flashed on ESP32-C6 Touch hardware. See [validation notes](docs/VALIDATION.md).

## Publishing on GitHub

Create a repository and upload **the contents of this folder**, keeping `README.md` at its root. Relative image and documentation links will work automatically. Attach the ZIP to a `v0.10` release and use [CHANGELOG.md](CHANGELOG.md) for release notes.

No credentials, device memory dumps, or raw feed captures are included. The original TGWatch project code is licensed under the **MIT License**. Third-party components remain subject to their respective licenses and notices, listed in [THIRD_PARTY.md](THIRD_PARTY.md).

## Credits

Created by **IU2VTP**. Built with the open-source libraries listed in [THIRD_PARTY.md](THIRD_PARTY.md). HamThings and BrandMeister provide the activity feeds.

