# 2FA OTP Gadget

A pocket TOTP/HOTP token generator built on the **Waveshare ESP32-S3-Touch-LCD-1.47**
(172x320 touchscreen, ST7789 + AXS15231 touch, native USB). Tap a service name on
the touchscreen and the current one-time code is typed straight into whatever
computer the board is plugged into, as if from a USB keyboard.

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
- Connects to Wi-Fi only long enough to sync the clock over NTP (at boot and
  once per hour), then disconnects and turns the radio off - the device
  doesn't need to stay on the network to generate or type OTPs. The status
  bar shows Wi-Fi/clock in gray while intentionally idle, and in red only if
  a connect or sync attempt actually fails.
- Touch UI: paginated grid of buttons (one per OTP), each with a live
  countdown bar. Tapping a button generates the code and sends it as
  keystrokes over USB HID.

## Hardware

- Board: Waveshare ESP32-S3-Touch-LCD-1.47 (ESP32-S3, 172x320 ST7789 SPI
  display, AXS15231 capacitive touch, native USB-OTG, 16MB flash / 8MB PSRAM).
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

```sh
pio run                 # build
pio run -t upload       # flash over USB
pio device monitor      # serial log (over USB-CDC)
```

If the board doesn't enter download mode automatically, hold BOOT, plug in
USB, release BOOT (see Waveshare's FAQ).

## Notes / things to double-check on real hardware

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
