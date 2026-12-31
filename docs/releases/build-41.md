Loopsie is a four-loop looper firmware for the **original Polyend Tracker** only. There's no build for the Tracker+ or the Mini.

**This is a test build.** It has been through the host tests, the simulator sessions and the device build. It has not been run on a real Tracker yet. The bootloader isn't touched, so the tracker firmware is always one flash away.

## New in build 41

- **Delay** for a loop's two slots: Time (1/16 to 1 bar), Feedback, Tone, Mix. It's mono and deliberately simple, so every loop can have its own. The shared Echo send is still there.
- **Six small effects**: Band (keep the lows, mids or highs), Gate (or, keyed from another loop, a duck), Ring mod, Stutter (Hold repeats the slice just heard; lock it to a step), Phaser and Width. The effect list scrolls now.
- **Seven odd ones**: F shift (every pitch moved by the same number of Hz), Comb (rings at a note), Vinyl, Auto-pan, Bit flip, Octave and Tape stop.
- **A load meter** in the top bar, left of the tempo: grey, amber from 65 % of a block, red from 85 %. Choosing an effect while it's amber says what you're adding, and when the load guard starts thinning things out the top bar says how to get out of it.
- **A bounce now stops the loops it recorded**, so you hear it alone and their effects stop costing anything. Shift + Rec on the bounce again clears them.
- **Effect lanes.** The Tape page's Source knob can now name one loop (Loop 1 to Loop 4), so an empty lane plays that loop through its own effects, level, pan and sends. On the Loops page, Shift + a row's Play pad sets it in one press. A lane can follow another effect lane too, which puts them in a row: loop 1 into lane 2 into lane 3.
- **An effect lane shows what it's doing**: what goes in, in grey, behind what comes out, in amber, with its two effects named on the lane.

The delay lines and slices take about 6 s of the 3 min 10 s of audio held in memory (the **mem** figure in the top bar). Loops longer than memory still go to the card, so this doesn't shorten what you can record.

## Install

1. Download `PolyendTracker_Loopsie.ptf` below. Don't rename it to something longer: the bootloader can't find a name of 32 characters or more.
2. Copy it into `/Firmware/` on the SD card.
3. On the Tracker, open **Config › Firmware › Firmware update**, pick the file and confirm.
4. To go back, press **Config** in Loopsie, pick the tracker firmware from the list and press **Flash** twice.

Guides: https://thoughtgrain.github.io/loopsie/
