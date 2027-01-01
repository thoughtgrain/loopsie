Loopsie is a four-loop looper firmware for the **original Polyend Tracker** only. There's no build for the Tracker+ or the Mini.

**This is a test build.** It has been through the host tests, the simulator sessions and the device build. The bootloader isn't touched, so the tracker firmware is always one flash away.

## New in build 43

- **Generate, one voice at a time.** Press Right on the Generate page for a second page of keys. Each of the four voices can be turned to another take while the other three stay as they were, or left out. So a good kick pattern doesn't go down with a bad melody.
- **Swing and triplets in Generate.** Swing moves the late sixteenth of each pair, from straight to 75%. Grid switches between sixteenths and triplets.
- **Keep never writes over a file.** The same idea kept again, with another kit or another take, is saved beside the first as `Idea NNNN 2.wav`.
- **Print.** Shift + the first pad of a loop that's playing records that loop alone, with its effects, into the first empty loop, and stops it. It's the quick answer when the load meter goes red: the loop marked **!** is the heavy one, and its print costs nothing. The same press on the print clears the original.
- **Chains.** A loop's two effects, all their knobs and its Source under one name, eight of them, for every project. On FX 1 or FX 2 press key 7, Chains: the screen lists the eight and the pads on the right of each row are them. An empty one takes that row's loop as it is, a named one puts that chain on it.

## Install

1. Download `PolyendTracker_Loopsie.ptf` below. Don't rename it to something longer: the bootloader can't find a name of 32 characters or more.
2. Copy it into `/Firmware/` on the SD card.
3. On the Tracker, open **Config › Firmware › Firmware update**, pick the file and confirm.
4. To go back, press **Config** in Loopsie, pick the tracker firmware from the list and press **Flash** twice.

Guides: https://thoughtgrain.github.io/loopsie/
