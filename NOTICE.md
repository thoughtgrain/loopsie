# Third-party notices

Loopsie is built from three kinds of code. This says whose each is.

## 1. Loopsie itself

Everything outside `tracker-ce/` and `third_party/`. Written for this project; under this repository's [`LICENSE`](LICENSE).

## 2. Polyend Tracker Community Edition
* **Location**: `tracker-ce/`
* **What**: the original Tracker's hardware layer, the host simulator's stand-in hardware, and a few files of the firmware's `core/`. `tracker-ce/README.md` lists them and the commit they came from.
* **License**: the Polyend Tracker Community Edition License (MIT with a wholesale commercial clone restriction), in `tracker-ce/LICENSE`.
* **Copyright**: Copyright (c) 2020-2026 Polyend Sp. z o.o. and Polyend Tracker Community Edition Contributors.
* **Its own third parties**: `tracker-ce/NOTICE.md`. The entries that reach a Loopsie build are the ones for `platforms/mk66/` (the Teensy core, the NXP SDK and SD stack, FatFs, the FTDI FT812 driver, CMSIS-DSP) and, in the simulator only, `platforms/host/3rdparty/` (stb).

## 3. Mutable Instruments Clouds and stmlib
* **Location**: `third_party/mutable/` (`clouds/dsp/`, `clouds/resources.*`, `stmlib/`)
* **License**: MIT License
* **Copyright**: Copyright 2012-2015 Emilie Gillet.
* **Notes**: the granular mode of Clouds, used by Loopsie's Mod send. One table has a guard entry added; `third_party/mutable/README.md` says which and why.
