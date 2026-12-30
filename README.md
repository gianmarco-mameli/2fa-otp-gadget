# 2FA OTP Gadget

A pocket TOTP/HOTP token generator for the **Waveshare ESP32-S3-Touch-LCD-1.47**
and **ESP32-S3-Touch-ePaper-1.54 V2**. Tap a service to type its code through
USB or, optionally, a paired Bluetooth LE keyboard connection.

<table>
  <tr>
    <td><img src="images/otps.jpeg" alt="OTP screen"></td>
    <td><img src="images/clock.jpeg" alt="Clock screen"></td>
  </tr>
</table>


## Features

- Store any number of OTP seeds, each with its own digit count (6 or 8...) and
  refresh period (30s, 1800s, ...), so you can mix a classic 30s/6-digit TOTP
  and a 30-minute/6-digit or 8-digit/30s code on the same device.
- Also supports static PINs (`STATIC_PIN_ENTRIES` in secrets.h) shown as
  buttons alongside the OTPs, for fixed codes (door/alarm codes, passwords,
  etc.) that just get typed as-is, with no time-based generation.
- Seeds and Wi-Fi passwords live in `include/secrets.h`, which is **git-ignored**.
  Only `include/secrets.h.example` (a template with no real data) is committed.
- Connects to Wi-Fi only long enough to sync the clock over NTP, then
  disconnects and turns the radio off. The LCD syncs at boot and hourly.
  The e-paper V2 restores its battery-backed RTC when valid and skips Wi-Fi;
  otherwise it syncs over NTP and saves UTC to the RTC. Failed syncs are
  retried hourly. The status
  bar shows Wi-Fi/clock in gray while intentionally idle, and in red only if
  a connect or sync attempt actually fails.
- Touch UI: paginated grid of buttons (one per OTP), each with a live
  countdown bar. Tapping a button generates the code and sends it as
  keystrokes over USB HID.

## Hardware

- Board: Waveshare ESP32-S3-Touch-LCD-1.47 (ESP32-S3, 172x320 ST7789 SPI
  display, AXS15231 capacitive touch, native USB-OTG, 16MB flash / 8MB PSRAM).
- Alternatively, Waveshare ESP32-S3-Touch-ePaper-1.54 **V2** (200x200
  black-and-white display, FT6336 touch, 8MB flash / 8MB PSRAM).
  See the [Waveshare documentation](https://docs.waveshare.com/ESP32-S3-ePaper-1.54).
  This environment has not yet been validated on physical hardware.
- Schematic (verify pin numbers in `include/config.h` against this before
  relying on the device):
  https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.47/ESP32-S3-Touch-LCD-1.47-Schematic.pdf
- Wiki: https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.47

## One-time setup

### 1. Get the touch driver library

The AXS15231 touch driver isn't published to a package registry, so it has to
be copied from Waveshare's demo package:

1. Download: https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.47/ESP32-S3-Touch-LCD-1.47-Demo.zip
2. Copy `ESP32-S3-Touch-LCD-1.47-Demo/Arduino/libraries/esp_lcd_touch_axs5106l/`
   into `lib/esp_lcd_touch_axs5106l/` in this project (replacing the
   placeholder README there).

### 2. Create your defaults file

```sh
cp include/secrets.h.example include/secrets.h
```

Edit `include/secrets.h` to provide the settings written to the device each
time a new firmware build is flashed. Changes made in between are done through
the configuration portal.

- `WIFI_CREDENTIALS`: one entry per Wi-Fi network to try, in priority order.
- `NTP_SERVERS`: NTP servers to sync time from, tried in order.
- `TZ_POSIX`: a [POSIX TZ string](https://raw.githubusercontent.com/nayarsystems/posix_tz_db/master/zones.csv)
  encoding both the UTC offset and DST start/end rules, so the on-screen clock
  adjusts for daylight saving automatically forever (e.g. Rome:
  `"CET-1CEST,M3.5.0,M10.5.0/3"`). This never affects OTP correctness — codes
  are always computed from raw UTC time regardless of this setting.
- `OTP_ENTRIES`: one entry per OTP, e.g.:

  ```cpp
  {"GitHub", "JBSWY3DPEHPK3PXP", 6, 30},          // 6-digit code, refreshed every 30s
  {"Bank",   "NB2W45DFOIZA",     8, 30},           // 8-digit code, refreshed every 30s
  {"Vault",  "KRSXG5CTMVRXEZLU", 6, 1800},         // 6-digit code, refreshed every 30 min
  ```

  The Base32 secret is the same string encoded in the `otpauth://` QR code the
  service shows you when enabling 2FA — most services also let you display it
  as plain text instead of a QR code. The HMAC algorithm (SHA1/SHA256/SHA512)
  is auto-detected from the decoded secret's byte length (20/32/64 bytes
  respectively, per the RFC 4226/6238 recommended key sizes almost every
  issuer follows) so it normally doesn't need to be specified. If a code
  still doesn't match, pass an explicit override as a 5th argument, e.g.
  `{"Service", "SECRET...", 6, 30, OTP_ALG_SHA256}` (check the `algorithm=`
  parameter in the otpauth:// URI if you have it).
- `STATIC_PIN_ENTRIES`: one entry per static PIN, e.g.:

  ```cpp
  {"Door Code", "482913"},
  ```

  Shown as a button alongside the OTPs; tapping it types `value` exactly as
  given, with no time-based code generation. Useful for door/alarm codes,
  fixed passwords, or anything else that's just a constant string.

`include/secrets.h` is listed in `.gitignore` and will never be committed.

### 3. Create your config portal credentials

```sh
cp include/config_portal.h.example include/config_portal.h
```

Edit `include/config_portal.h` and set `CONFIG_AP_PASSWORD` to your own WPA2
password (8+ characters). `include/config_portal.h` is also listed in
`.gitignore` and will never be committed.

### Configuration portal

To change the device after it has been flashed, start it normally and hold the
**BOOT** button during the first 1.5 seconds of startup. Connect to the WPA2
access point configured in `include/config_portal.h`, then open
`http://2fagadget.local` or `http://192.168.4.1`.

The portal saves OTPs, static PINs, Wi-Fi networks, lock PIN, display
brightness/rotation, time settings, and serial-debug preference in NVS so they
survive reboots. It can also download and restore a complete JSON backup.

Flashing a new firmware build discards the portal settings and restores the
values from `include/secrets.h` and `include/config.h`. To keep portal changes,
download a backup before flashing and restore it afterwards.

Do not hold BOOT through power-on or reset: GPIO0 is an ESP32-S3 boot strap and
the ROM will enter download mode before this firmware can start.

### 4. Build and flash

Choose the environment for your board:

```sh
pio run -e esp32-s3-touch-lcd-1_47
pio run -e esp32-s3-touch-lcd-1_47 -t upload

pio run -e esp32-s3-touch-epaper-1_54-v2
pio run -e esp32-s3-touch-epaper-1_54-v2 -t upload
```

If the board doesn't enter download mode automatically, hold BOOT, plug in
USB, release BOOT (see Waveshare's FAQ).

### Bluetooth and battery

Both features are compile-time options in `platformio.ini`. The e-paper
environment enables them by default; the LCD environment disables them by
default. Add `-D ENABLE_BLUETOOTH=1` and/or `-D ENABLE_BATTERY=1` to an
environment's `build_flags` to enable them, or set the corresponding existing
flag to `0` to disable it. Rebuild and flash after changing a flag.

After unlocking and time synchronization, pair **2FA Gadget** from the host's
Bluetooth settings and enter the six-digit passkey shown on the gadget.
Pairing requires LE Secure Connections with authenticated bonding; hosts that
cannot support it will not pair. `BT+` indicates an authenticated connection
with keyboard notifications enabled; `BT?` means connected but the host has
not enabled keyboard notifications, and `BT-` means no authenticated connection.
Keyboard notification settings are retained per paired host for reconnects.
If an existing Windows pairing shows `BT?`, delete the pairing on both the
gadget and Windows and pair again so Windows enables keyboard notifications.
Focus a text field when testing; `BT+` alone cannot guarantee that the host
application received keystrokes. The gadget prefers Bluetooth
when connected; otherwise it uses USB if a USB host is connected. If the
selected connection fails while sending, it stops rather than switching hosts.
The host keyboard layout must match the gadget's US keyboard mapping.
Focus a text field on the host, then short-tap an entry to type its current
OTP (on either display). Long-pressing only opens the preview; it does not type.

After unlocking, double-press BOOT within 700 ms to open the Bluetooth menu
(double-press again to close it). **Pair new device** enables Bluetooth,
disconnects the current host, and blocks that host for 60 seconds so another
host can pair. Bluetooth private addresses can change, so the former host may
need to have Bluetooth temporarily disabled if it reconnects. **Turn Bluetooth
off/on** disconnects Bluetooth and disables/enables advertising and keyboard
input; when off, OTP typing uses USB if a USB host is connected. The choice
persists across restarts. The Bluetooth stack remains initialized when off,
so this is not a radio-power-saving switch. The menu is available on either
board when Bluetooth is compiled in; the startup BOOT portal is unchanged.

Both displays use larger status text: battery, Wi-Fi and time at the top,
Bluetooth status and the connected host's name at the bottom. The e-paper
clock shows hours/minutes to fit its narrower screen. Host-name discovery
attempts to read the host's standard GAP Device Name asynchronously after
authentication. Hosts that do not expose it (which can include macOS) show
`Unknown`; this does not prevent keyboard output. Long names are truncated.
Page navigation occupies the first row of the lower status bar.
Buttons have white backgrounds, black borders and larger dark labels;
a successful tap briefly inverts the button. Long labels wrap and truncate
to fit rather than overlap neighbouring buttons.
Startup/synchronization messages and the passcode heading also use larger
text. Status messages wrap on narrow screens; the LCD passcode heading
uses two lines to stay clear of the keypad.

The screensaver clock updates once per minute and chooses a new random
on-screen position on both boards, including while locked.

The configuration page lists bonded Bluetooth devices by address and cached
host name (`Unknown` if no name has been discovered). **Set default** records
a preferred-device marker; it does not block other paired hosts or force a
host to connect. **Clear default** removes the marker. **Delete** removes the
actual Bluetooth bond, its cached name, and its default marker if selected.
These actions save immediately, independently of Save settings.
After deletion, also forget **2FA Gadget** on the host before pairing again.
Pair new hosts in normal gadget mode; the portal initializes Bluetooth only
to manage existing bonds, without advertising or accepting new pairings.
Pairings, cached names and the preferred-device marker survive firmware
updates, but are not included in configuration JSON backups.

`B:--` means a battery sample is unavailable. Otherwise `B:nn%` is a rough
voltage-based estimate, not a fuel gauge; load, charging and cell chemistry
affect its accuracy. A battery disconnected while USB power is present may not
be detectable. The LCD uses its onboard GPIO12 divider, and the e-paper V2
uses GPIO4; samples are taken with Wi-Fi off. If a valid sample is available
when Bluetooth starts, the estimate is also reported to the host.
The e-paper V2 charging-status signal is wired to the onboard charger LED,
not an ESP32 input, so the battery display cannot reliably indicate charging.

On the e-paper board:
- The green onboard LED stays on while the gadget is running and turns off
  during shutdown. It uses GPIO3, which is also exposed on the header.
- Hold PWR for 1.5 seconds to turn it on, then release. Short wake presses
  return to the off state.
- While on, hold PWR for 1.5 seconds to shut down. The screen receives a full
  white refresh and the panel hibernates before battery power is cut.
  Release PWR to complete shutdown. If USB supplies power, the MCU stays in
  deep sleep instead of resuming; a long PWR press wakes it.
- Short-press PWR to lock immediately and show the screensaver. Touch wakes
  the passcode screen, not the OTP list. Configure a lock PIN in the portal
  first; otherwise the gadget displays `Configure lock PIN`.
- The onboard RTC is supplied by the battery while the main power is off.
  The first successful NTP sync initializes it; a stopped oscillator, invalid
  date, or lost power causes a fresh Wi-Fi sync. RTC time can drift: because
  valid retained time skips automatic NTP resync, TOTP codes may eventually
  stop matching. Removing all power resets the clock and forces a resync.

This PWR behavior is independent of optional battery monitoring. The LCD
board has no equivalent power-latch/PWR hardware and retains its existing
behavior.
The e-paper UI refreshes less frequently, with periodic full refreshes to limit
ghosting. It stays awake while running; no battery-life estimate is implied.
E-paper retains its last image without power: a displayed OTP or static PIN
may remain visible after unexpected power loss, and ghosting can persist.

## Notes / things to double-check on real hardware

- Confirm the e-paper RTC retention, touch orientation, refresh, battery reading, power
  button and Bluetooth pairing on the actual V2 board before relying on it.
- If the e-paper keypad does not respond, restart after flashing the updated
  firmware. `Touch init failed (I2C 0x38)` means the FT6336 did not respond
  after its reset sequence. Connect that board over USB and run
  `pio device monitor -e esp32-s3-touch-epaper-1_54-v2` to check `[Touch]`
  diagnostics (enable serial debug in the configuration portal if disabled).
  Hold BOOT during startup to access the portal even if touch initialization
  fails.
  I2C read failures are reported separately from a normal finger release.
- Verify the battery connector polarity against the board documentation before
  connecting a cell; matching connector shapes alone do not guarantee polarity.
- `include/config.h` centralizes all pin numbers, Wi-Fi/NTP timing, and touch
  calibration flags (`TOUCH_SWAP_XY`, `TOUCH_INVERT_X/Y`) — adjust these if
  taps don't land where expected.
- `board_build.partitions = default_16MB.csv` in `platformio.ini` assumes the
  standard 16MB partition table shipped with the ESP32 Arduino core; change it
  if your PlatformIO espressif32 version names it differently.
- USB HID keyboard emulation requires the board's USB-C port to be connected
  to the computer that should receive the keystrokes (it also carries
  power/serial). The native USB peripheral is used, not the UART bridge.
- OTP codes are only as secure as the device itself: anyone with physical
  access to the flashed board (or `include/secrets.h`) can extract the seeds.
  Treat the device like a physical security key.
