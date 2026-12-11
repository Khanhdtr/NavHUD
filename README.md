# NavHUD

A compact smart navigation display that brings real-time turn-by-turn directions, distance, and travel information to a dedicated screen.

<p align="center">
  <img src="docs/images/hero.gif" width="528" alt="NavHUD display following a live Google Maps route">
</p>
<p align="center"><sub>The display firmware running in the simulator, fed by a real phone navigating with Google Maps.</sub></p>

NavHUD is a small Bluetooth LE display for a motorbike or car. An Android app reads the turn-by-turn notification that Google Maps already posts while navigating and forwards it to an nRF51822 module, which draws the next turn, the distance, the road name and the trip figures on a 1.3 inch OLED. The phone stays in your pocket.

## Status

| Part | State |
| --- | --- |
| Android app reading Google Maps directions | Working on a real phone (Samsung, Android 12) |
| Phone to display protocol, display logic, OLED driver | Working, 536 unit checks and 18 simulator scenarios pass |
| Phone and simulator end to end | Working, 15 minute live run with Google Maps, 0 errors |
| nRF51822 firmware | Builds and links (25.7 KB flash, 7.9 KB RAM), **not yet run on real hardware** |
| App over real Bluetooth LE | Written, **not yet tested against the real board** |

Everything shown on this page comes from the simulator, which compiles the same display code that goes into the chip and emulates the OLED controller pixel for pixel.

## What it shows

<table>
  <tr>
    <td><img src="docs/images/screen_nav.png" width="396" alt="Navigation screen"><br><sub>Next turn, distance, time left and arrival time, road name</sub></td>
    <td><img src="docs/images/screen_nav_page2.png" width="396" alt="Navigation screen, second info page"><br><sub>The info row alternates with remaining distance and speed</sub></td>
  </tr>
  <tr>
    <td><img src="docs/images/screen_long_road.png" width="396" alt="Long road name scrolling"><br><sub>Road names wider than the screen scroll</sub></td>
    <td><img src="docs/images/screen_arrow.png" width="396" alt="Another manoeuvre arrow"><br><sub>Arrows are the 48x48 icons Google Maps provides, sent once and cached</sub></td>
  </tr>
</table>

The app shows the same data in a banner, so the two can be compared side by side:

<p align="center">
  <img src="docs/images/app_vs_oled.png" width="360" alt="Android app banner above the simulated OLED showing the same turn">
</p>
<p align="center"><sub>Top: version 1 of the Android app with its debug log. Bottom: what the OLED shows at the same moment.</sub></p>

Built-in display tests, started from the app, check the panel for stuck pixels, image retention, alignment, Vietnamese glyphs and refresh rate:

<table>
  <tr>
    <td><img src="docs/images/test_retention.png" width="264" alt="Retention test"><br><sub>Retention</sub></td>
    <td><img src="docs/images/test_frame.png" width="264" alt="Frame test"><br><sub>Alignment</sub></td>
    <td><img src="docs/images/test_font.png" width="264" alt="Font test"><br><sub>Fonts</sub></td>
  </tr>
</table>

## How it works

```mermaid
flowchart LR
    M[Google Maps<br>navigation notification] --> A[Android app<br>NotificationListenerService]
    A -- "BLE, Nordic UART Service<br>20 byte packets, CRC16" --> F[nRF51822<br>SoftDevice S130]
    F -- "I2C 400 kHz" --> O[1.3 inch OLED<br>SH1106 128x64]
    A -. "TCP over adb<br>(development)" .-> S[hudsim<br>simulator on the PC]
```

- The app never touches the Google Maps API. It reads the ongoing navigation notification (distance, instruction, road name, ETA, arrow bitmap) with a notification listener.
- Messages are split into 20 byte packets with a sequence number and a CRC16. The app resends the full state every 5 seconds, so a lost packet or a display reset heals itself.
- Arrow bitmaps are sent once, identified by a hash, and cached on the display. The display asks for any it does not have.
- The firmware core is plain portable C behind a small platform interface. The same code is built for the chip and for the PC simulator.
- Long-run protection: watchdog, I2C bus recovery, periodic OLED reconfiguration, pixel shifting and dimming against burn-in.

## Hardware

| Item | Choice |
| --- | --- |
| MCU | nRF51822, 256 KB flash, 16 KB RAM or more |
| BLE stack | Nordic SoftDevice S130 v2.0.1, nRF5 SDK 12.3 |
| Display | 1.3 inch 128x64 OLED, SH1106, I2C at address 0x3C |
| Programmer | Any SWD probe supported by pyOCD |

Pins, display controller, rotation and clock source are set in [firmware/port/nrf51/board_config.h](firmware/port/nrf51/board_config.h).

## Repository layout

| Path | Contents |
| --- | --- |
| [firmware/core](firmware/core) | Portable firmware: protocol, data model, OLED driver, UI, application state machine |
| [firmware/port/nrf51](firmware/port/nrf51) | nRF51822 port: BLE, I2C, watchdog, linker script, build and flash |
| [firmware/port/host](firmware/port/host) | `hudsim`, the PC simulator with an emulated OLED |
| [firmware/sim](firmware/sim) | Python test scenarios, screenshot generator, phone to simulator bridge |
| [firmware/tests](firmware/tests) | Unit tests for the protocol and data model |
| [firmware/fonts](firmware/fonts) | Font sources and the generator script |
| [android-logger](android-logger) | Android app: Google Maps notification reader and background link to the display |
| [logs-sample](logs-sample) | A recorded Google Maps session used by the tests |
| [scripts](scripts) | Tool setup |

## Getting started

Requirements: macOS or Linux, `git`, `curl`, `make`, a C compiler and Python 3. The Android app needs Android Studio or a JDK 17 with the Android SDK.

Fetch the toolchain, the Nordic SDK and u8g2 into `tools/` (about 1.5 GB, not kept in git):

    ./scripts/setup_tools.sh

Run the tests and build the firmware:

    cd firmware
    make check       # unit tests, simulator scenarios, nRF51822 build
    make screens     # write the screens above to build/screens/

Drive the simulator from a real phone over USB:

    adb reverse tcp:47800 tcp:47800
    ../tools/venv/bin/python sim/bridge.py

then, with the debug build of the app installed, point it at the simulator and start navigating in Google Maps:

    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a start --es transport tcp

The current screen is written to `firmware/build/live.png`.

Flash a board:

    cd firmware/port/nrf51
    make info        # read chip variant and memory size through the probe
    make flash       # erase, then program SoftDevice and firmware

More detail, in Vietnamese: [firmware/README.md](firmware/README.md) for the firmware, protocol and bring-up steps, and [android-logger/README.md](android-logger/README.md) for the app.

## Third-party components

- [u8g2](https://github.com/olikraus/u8g2) drawing routines and font format (BSD 2-Clause), fetched by the setup script.
- Nordic nRF5 SDK 12.3.0 and SoftDevice S130, fetched by the setup script and subject to Nordic Semiconductor's licence. They are not redistributed here.
- [Nordic Android BLE Library](https://github.com/NordicSemiconductor/Android-BLE-Library) (BSD 3-Clause).
- Fonts generated from the X11 `6x13` font (public domain), UW ttyp0 (MIT-style licence) and Adobe Helvetica Bold 18 from the X11 distribution. The licence notices are kept in the BDF files under [firmware/fonts/bdf](firmware/fonts/bdf).

Google Maps is a trademark of Google LLC. This project is not affiliated with or endorsed by Google.
