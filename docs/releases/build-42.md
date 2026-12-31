Loopsie is a four-loop looper firmware for the **original Polyend Tracker** only. There's no build for the Tracker+ or the Mini.

**This is a test build.** It has been through the host tests, the simulator sessions and the device build. The bootloader isn't touched, so the tracker firmware is always one flash away.

## New in build 42

- **Generate.** Press Sample Load twice and the Tracker makes up a short loop of bleeps and blips to start from, and plays it while you turn the dials: Lean (from all drums up to all synth), Density, Kit (drums in the manner of the 808, 909, 606 or CR-78, or Modular), Synth (Modular, Bass, Analog or Bell), Scale, Root and Length (1, 2 or 4 bars). Don't like it? Press Idea for another, or turn back to one that went past. Keep saves it to `/Loopsie/Generated` and loads it into the loop you choose. The sample browser has a line pointing to it.
- **Stutter and Tape stop in time.** A modulator on Hold now switches it from a depth of +50, and with any shape, where it took a Square at exactly +100. The effects guide has the steps.

## Install

1. Download `PolyendTracker_Loopsie.ptf` below. Don't rename it to something longer: the bootloader can't find a name of 32 characters or more.
2. Copy it into `/Firmware/` on the SD card.
3. On the Tracker, open **Config › Firmware › Firmware update**, pick the file and confirm.
4. To go back, press **Config** in Loopsie, pick the tracker firmware from the list and press **Flash** twice.

Guides: https://thoughtgrain.github.io/loopsie/
