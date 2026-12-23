# Treadmill Buddy Pro

Native C++ firmware for the **Pimoroni Presto** (RP2350B, 480×480 touchscreen). It controls a walking-pad treadmill by replaying its 433 MHz remote. This is a touch-first redesign of [MaverickUK/TreadmillBuddy](https://github.com/MaverickUK/TreadmillBuddy) and has these features:

- **Programmes:** six patterns: Wander, Rolling Hills, Pyramid, Intervals, Steady and Ramp Up. You can also save your own programmes.
- **Editor:** set the duration, block length and speed range, or shuffle. Tap any bar to change that segment, and open the sheet to split, duplicate, delete or resize it.
- **Walking:** a large speed readout, a "next change" card with a countdown, an optional chime (off by default), and a profile strip.
  - Use −/+ to nudge the speed.
  - To change a later segment without stopping, tap its bar on the profile strip (or tap the "next change" card), then use −/+. Tap the card or the current bar when you're done; the choice also lets go after 8 s.
  - When you pause, the belt stops. When you resume, it ramps back to your speed.
  - While paused you can edit the rest of the plan.
- **History:** every walk of 30 s or longer is logged to flash. You can view it as a week, month (heatmap) or year, with a daily distance goal (8 km by default, about 5 miles) and a streak.
- **Home:** the goal ring fills blue, turns green at 100%, and then each extra goal's worth laps over it in gold, then orange.
- **Settings:** speed step, start speed, start delay, RF repeats and tap gap, chime, tap sound, rear-LED mode, goal, weight (for kcal), brightness, idle dimming and screen off.
  - **Tap sound:** a short click when you press a control (on by default).
  - **Off when idle:** the backlight switches fully off after this long without a touch (15 min by default), but only when no walk is in progress. A paused walk only dims. The touch that wakes the screen doesn't press anything.
- **Clock:** times are shown in 12-hour format.
- **Power cuts:** a checkpoint is written to flash every minute. If power is lost mid-walk, the session is still saved.

Speed is **open-loop**: the remote has no feedback, so the firmware tracks speed by counting presses, as the original does. If the treadmill and the screen disagree, press Pause and then Resume, which re-syncs from a stop.

## Wiring the 433 MHz transmitter (Qw/ST port)

| STX882 (or similar OOK module) | Presto Qw/ST |
|---|---|
| DATA | **SDA** (blue, GP40) |
| VCC | 3V3 (red) |
| GND | GND (black) |
| ANT | 17 cm wire (¼ wave) |

- **SCL (GP41)** is not used.
- **Range:** at 3.3 V the transmitter's range is lower than at 5 V. It is fine when the Presto is near the treadmill. If the treadmill misses presses, raise **Settings → Treadmill → RF repeats**.
- **Boot:** SDA has the port's I²C pull-up. For the moment between power-on and firmware start, DATA is pulled high, so the transmitter sends a plain carrier. That carrier is not a valid code. After start-up the firmware holds DATA low.

The remote codes in [src/hw/rf_codes.h](src/hw/rf_codes.h) are for the **JTX MoveLight**, copied from the original project. For another treadmill:
1. Capture its remote with an RTL-SDR (`rtl_433 -A`) or with a 433 MHz receiver on a logic analyser.
2. Replace the mark/space arrays in that file.

To test without walking, use **Settings → Treadmill**, which has Start, Stop and ± test buttons.

## Building (Windows, Git Bash)

You need the following in `%USERPROFILE%\.pico-sdk` (the VS Code Pico extension's layout):
- Pico SDK 2.2.0
- ARM GCC 14.2
- picotool 2.2.0
- pioasm

You also need CMake, Ninja and Python 3 with `pyserial` and `pillow` on PATH.

```sh
./build.sh              # clones external/ on first run, builds build/treadmill_buddy_pro.uf2
python tools/presto.py flash
```

`build.sh` clones these into `external/`, pinned to tested commits:
- [pimoroni/presto](https://github.com/pimoroni/presto), for the ST7701 display driver;
- [pimoroni/pimoroni-pico](https://github.com/pimoroni/pimoroni-pico).

`presto.py flash` reboots the Presto into its UF2 bootloader, copies the firmware across, and waits for the console. It works when the Presto is running this firmware or MicroPython. If neither works, hold **BOOT** while you tap **RESET**, then run it again.

To go back to MicroPython, flash Pimoroni's Presto `.uf2` the same way. Your old MicroPython files are in `device-backup/`. **That folder includes `secrets.py` (Wi-Fi credentials), so don't commit or share it.** `.gitignore` already leaves it out.

### Simulator

`sh tools/sim/build_and_run.sh` builds the UI with the host compiler, steps through a scripted session, and writes every screen as a PNG to `build-sim/shots/`. It also writes a contact sheet. Use it to check layout changes without flashing.

The simulator exits non-zero if a time zone check fails or a screen overflows the display list.

### CI

GitHub Actions (`.github/workflows/ci.yml`) runs on every push and pull request:
- **Firmware:** builds with Pico SDK 2.2.0 and Arm GCC 14.2, the same as `build.sh` locally. The run keeps `treadmill_buddy_pro.uf2` as a download.
- **Simulator:** runs the checks above. The run keeps the screenshots as a download.

## USB console

The firmware shows up as a USB serial port. `tools/presto.py` wraps these commands:

| Command | Does |
|---|---|
| `python tools/presto.py shot out.png` | Saves a screenshot from the framebuffer |
| `python tools/presto.py tap X Y` | Simulates a tap |
| `python tools/presto.py settime` | Sets the clock from this PC (sent as UTC) |
| `python tools/presto.py cmd stat` | Shows screen, fps, render time, belt/target speed and press count |
| `python tools/presto.py cmd rf start\|stop\|up\|down` | Sends one remote press |
| `python tools/presto.py wifi SSID` | Saves Wi-Fi details on the Presto and syncs the clock now. It asks for the password and saves nothing on the PC |
| `python tools/presto.py net` | Shows Wi-Fi and clock-sync status, never the password |
| `python tools/presto.py cmd boot` | Shows boot-guard state, PSRAM size and core-0 stack high-water mark |
| `python tools/presto.py cmd psram` | Runs the PSRAM pattern test, including across a flash write |
| `python tools/presto.py cmd reboot` / `bootsel` | Restarts the Presto, or restarts it into the UF2 bootloader |

## Clock and Wi-Fi

The RP2350's always-on timer keeps **UTC**, and the app converts it to local time using a time-zone setting.
- **Time zone:** Settings → Clock → Zone. The default is UK (GMT/BST), and summer time is applied automatically.
- **Logging:** walks are logged in local time, so a day in History is the day as you lived it.
- **Resets:** the timer keeps running through resets and firmware updates, but not through a power loss.

**With a Wi-Fi network saved, the clock sets itself:**
- **At power-up:** the Presto joins the network, gets the time by NTP (pool.ntp.org or time.google.com), then leaves the network. While it waits, the Set-clock screen shows "Setting the clock", then moves to Home on its own.
- **Without the network:** if it can't connect, the screen shows why and you can set the time by hand. It retries every 2 minutes.
- **While left on:** it re-syncs once a day, but never during a walk.
- **Adding a network:** use Settings → Clock → Wi-Fi, which shows a scan list and an on-screen keyboard. You can also run `presto.py wifi SSID` from the PC.
- **Storage:** the details are kept only in the Presto's own flash, alongside the other settings. **Forget** on the Wi-Fi screen erases them.
- **Data sent:** Wi-Fi is used only for DHCP, DNS and NTP. Nothing else is sent.

**Memory:** the 480×480 framebuffer takes almost all of the SRAM, so the Wi-Fi stack's heap, pools and packet buffers live in the Presto's 8 MB PSRAM.
- [src/hw/psram.cpp](src/hw/psram.cpp) brings the PSRAM up, adapted from MicroPython's rp2 port.
- The CYW43 driver copies packets into its own SRAM buffer before any DMA, so no DMA touches PSRAM.
- The SDK's flash routines preserve PSRAM across flash writes.

## Boot guard

The watchdog runs from the first instruction.
- **Hang during start-up:** if the firmware hangs in its first 20 s, the watchdog resets it. The next boot is **safe mode**, without PSRAM and Wi-Fi.
- **Repeated hangs:** if that boot hangs too, the Presto restarts into its UF2 bootloader. `presto.py flash` can then replace the firmware without anyone pressing BOOT/RESET.
- **Checking:** `presto.py cmd boot` reports whether the last boot was a safe-mode boot.

## Layout

```
src/app/    programmes, session, treadmill press queue, flash store, history, screens
src/gfx/    anti-aliased strip renderer (renders only when the screen changes), fonts
src/ui/     touch input, buttons, icons
src/hw/     Presto HAL: display (core 1), touch, RF PIO+DMA, LEDs, buzzer, flash, clock,
            PSRAM, Wi-Fi (CYW43 + lwIP + SNTP)
src/config/ lwipopts.h
tools/      font generator, simulator, presto.py
```

Flash: the top 512 KB holds settings (A/B copies), a checkpoint ring and a session-log ring of about 15,000 walks.
