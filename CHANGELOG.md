# Changelog

## v0.11

- Unified the normal web interface and Wi-Fi setup portal into a single control panel.
- Wi-Fi, talkgroup filter, and brightness settings are now available from the same page.
- Added Wi-Fi network changes from the normal web interface with automatic restart.
- Added `tgwatch.local` mDNS discovery.
- Added the current local IP address to the LCD status header.
- Removed the separate `/admin` page.
- Improved Arduino CLI build compatibility by pinning the verified Adafruit GFX version.

## v0.10

- Empty filter by default: accept all group-call talkgroups.
- Clearing either filter mode disables filtering.
- User-entered prefixes and favorites persist just like Wi-Fi settings.

## v0.9

- Renamed to TGWatch.
- New startup screen and web credits: Created by IU2VTP.
- Wi-Fi setup AP renamed TGWatch-…; hostname tgwatch.
- Existing Wi-Fi, filter, and brightness settings remain compatible.

## v0.8 — English edition

- Configurable numeric prefix or exact favorites list from the web admin.
- Shared persistent filter for both networks, validation, and up to 32 favorite IDs.

- English firmware interface, Wi-Fi setup, admin page, documentation, scripts, and preview images.
- Light 100% and Dark 15% profiles controlled by touch.
- Web admin slider with independently saved profile levels.
- Larger brightness button and corrected touch orientation.

## v0.6

- Ongoing calls sorted before ended calls.
- Large current/total page counter beside the title.

## v0.5

- Channel name below the TG number; callsign and source on the right.
- Highlighted live calls with TX indicator.

## v0.4

- Last Heard activity window reduced to 60 seconds.

## v0.3

- Horizontal swipe switches networks.

## v0.2

- JD9853 Touch board support and simultaneous reception from both networks.
