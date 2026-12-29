Loopsie is a four-loop looper firmware for the **original Polyend Tracker** only. There's no build for the Tracker+ or the Mini.

**This is a test build.** It has been through the host tests, the simulator sessions and the device build. It has not been run on a real Tracker yet. The bootloader isn't touched, so the tracker firmware is always one flash away.

## New in build 40

- **Chance.** Shift + the encoder on a step page sets how often the lock under the cursor fires: every time, or 88, 75, 63, 50, 38, 25 or 13 % of the time. The note and each of the two effects roll separately.
- **Runs of patterns.** Hold Pattern and two pads in a loop's row: the loop steps through the patterns between them, one each time it comes round.
- **Bounce in one press.** On the Loops page, Shift + the first pad of an empty loop records the other loops into it, and closes the take after the longest of them has come round.

One thing moved: Shift + the encoder on the step pages used to step through patterns. Patterns are still Shift + a pad there, and Pattern + a pad anywhere.

## Install

1. Download `PolyendTracker_Loopsie.ptf` below. Don't rename it to something longer: the bootloader can't find a name of 32 characters or more.
2. Copy it into `/Firmware/` on the SD card.
3. On the Tracker, open **Config › Firmware › Firmware update**, pick the file and confirm.
4. To go back, press **Config** in Loopsie, pick the tracker firmware from the list and press **Flash** twice.

Guides: https://thoughtgrain.github.io/loopsie/
