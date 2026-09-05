# Installation

## 1. Check your board

This release requires the **Waveshare ESP32-C6-Touch-LCD-1.47**, with JD9853 LCD and AXS5106L touch. Connect a USB data cable and identify the serial port: for example `COM17` on Windows, `/dev/ttyACM0` on Linux, or `/dev/cu.usbmodem…` on macOS. COM17 in the examples is only a placeholder.

Close serial monitors and browser flashing tools before uploading.

## 2. Install the flashing tool

Install Python 3, then run:

```sh
python -m pip install esptool==5.1.0
```

Use `python3` instead of `python` where required. On Linux distributions that restrict global package installation, use a Python virtual environment.

## 3. Choose the correct image

| Situation | File | Offset | Settings |
|---|---|---|---|
| Factory firmware, another application, or unknown partitions | `firmware/TGWatch-esp32c6-full.bin` | **0x0** | Configuration in the written area is cleared |
| Existing TGWatch with the 4 MB Huge APP layout | `firmware/firmware.bin` | **0x10000** | Wi-Fi and preferences preserved |

**Do not flash `firmware.bin` at 0x0, or the full image at 0x10000.**

From the repository root:

```sh
# First installation
python scripts/flash.py --port COM17 --mode install

# Or update an existing compatible TGWatch installation
python scripts/flash.py --port COM17 --mode update
```

The script verifies binary hashes and invokes esptool. Esptool verifies the written data and resets the board.

Manual full installation:

```sh
python -m esptool --chip esp32c6 --port COM17 --baud 460800 write-flash 0x0 firmware/TGWatch-esp32c6-full.bin
```

Manual application-only update:

```sh
python -m esptool --chip esp32c6 --port COM17 --baud 460800 write-flash 0x10000 firmware/firmware.bin
```

If flashing cannot start, hold **BOOT**, press and release **RESET**, then release BOOT. Check whether the USB port changed and retry. Press RESET after flashing if the board remains in download mode.

## 4. Configure Internet access

1. On first boot, the display shows the **TGWatch-…** network and its generated password.
2. Join that network from your phone or computer. Keep the connection even if it reports no Internet access.
3. Open **http://192.168.4.1/**.
4. Enter your **2.4 GHz Wi-Fi** SSID and password, then select **Save Wi-Fi & restart**.
5. The board restarts. Reconnect your phone to your home Wi-Fi.

There is no universal AP password. Each device stores its own generated password. While the setup portal is active, sending `p` through the serial monitor at 115200 baud prints the AP name and password.

The network must allow NTP time synchronization and outbound TLS WebSocket connections on port 443. The current firmware does not require an API key.

## 5. Open the web control panel

The current IP address is shown on the TGWatch display. Open:

```text
http://tgwatch.local/
```

or, if mDNS is unavailable:

```text
http://DEVICE-IP/
```

The same control panel manages **Wi-Fi, Talkgroup filter, and Display brightness**. Select **Light** or **Dark** and move the slider; defaults are 100% and 15%, and each profile saves its own level across restarts.

During Wi-Fi setup mode, the same interface is available at:

```text
http://192.168.4.1/
```

## Troubleshooting

### Talkgroup selection

The web control panel also provides **Talkgroup filter**. Choose **Prefix** and enter, for example, `222`, or choose **Favorites** and enter exact IDs separated by commas, for example `222, 22261, 91`. Press **Save filter**. This replaces the active filter for both networks, clears the previous rows, reconnects the feeds, and saves the setting across restarts.

Up to 32 distinct favorites are supported. Invalid input is rejected without changing the saved filter. The default is empty and accepts all talkgroups. Clear the field and save to remove filtering in either mode.

| Symptom | Check |
|---|---|
| Black display after flashing | Confirm the **Touch** model, image, and offset; press RESET. Use the full image if the partition layout is unknown. |
| Port busy | Close all programs using the serial connection. |
| Board not detected | Try a USB data cable, another USB port, or BOOT/RESET. |
| `NO WI-FI` | Check SSID, password, coverage, and a 2.4 GHz network. |
| `NTP WAIT` | Wait for time synchronization and check NTP access. |
| `OFFLINE` | The feed is disconnected; check Internet access and service availability. |
| `DATA ERR` | A message could not be parsed; the service format may have changed. Keep anonymized logs for diagnosis. |
| No talkgroups | There may be no activity matching your filter in the last minute. Wait for initial events and try the other network. |
| Light/Dark button | Tap and release at the bottom right. Moving your finger may be treated as a swipe. |
| Web interface unavailable | Use the current IP and `http://` on the same network. Check router client isolation. |

The firmware attempts to open the setup portal after about 45 seconds without Wi-Fi during the first minute after startup. When the device is still reachable, Wi-Fi can be changed directly from the normal web control panel. Setup mode remains available as a recovery path.

The code also provides a three-second hold on the button configured at GPIO8. **Do not rely on the BOOT key for this application command on every board revision:** confirm its wiring first. The hardware BOOT/RESET sequence for download mode is a separate function.

## Recovery

Flash the full image at 0x0 and configure Wi-Fi again to start over. Previous device settings are not part of this package. To restore the factory demo, use the official Waveshare resources for the Touch model and follow their instructions.
