# What's in this folder

Loopsie doesn't have its own drivers. It runs on Polyend's code for the original Tracker's board, the same code the Tracker Community Edition firmware is built on, and it started life as a folder in my fork of that. This folder is the part of the fork Loopsie needs to build, copied as it is.

**Where it came from:** [thoughtgrain/tracker-ce](https://github.com/thoughtgrain/tracker-ce) at commit `bfacb5fc1bb813597572fca0329ec760b62cc6a1`, which follows Polyend's CE 1.1.0.

**The paths are kept.** `tracker-ce/platforms/mk66/…` here is `platforms/mk66/…` there. That's on purpose: a fix upstream is one file copied over, and anything written about the CE tree (its `docs/`, its `AGENTS.md`) still points at the right place.

| Folder | What it is | Who uses it |
| :--- | :--- | :--- |
| `platforms/mk66/` | The original Tracker's hardware layer: drivers, start-up code, linker script, and the makefile that links the image and packs the `.ptf`. All of it. | `make device` |
| `platforms/host/` | The simulator's stand-in hardware: the FT812 display model, a FAT card in a file, scripted input, audio to WAV. All of it. | `make sim`, `tests/sim/run.sh` |
| `platforms/imx/` | Only the files the simulator borrows: the file system and config wrappers, FatFs, the SD classes and the FT812 driver. | the simulator |
| `core/` | Only what Loopsie compiles or includes: the `Platform` interface, the fonts and their decompressor, the card-path helpers, the Perform engine's modules (Loopsie's Mod is one of them) and the WAV decoder. | everything |
| `version.mk` | The platform makefile includes it. Loopsie passes its own version on top. | `make device` |

Two things to know before touching anything here:

- **I don't edit these files.** If Loopsie needs something changed in them, the change goes to the CE fork first and gets copied back, so the two never drift apart silently. Loopsie's own code is everything outside this folder.
- **Not everything here builds on its own.** `platforms/host/makefile` builds the CE firmware's simulator and wants the whole CE tree; it's here because the folder is copied whole. Loopsie's simulator is `host/makefile` at the top of the repo.

`LICENSE` and `NOTICE.md` are the CE repo's own, and cover this folder.

## Bringing in a newer copy

From a checkout of the CE fork, with this repo next to it:

```sh
cd tracker-ce-checkout
git archive <commit> $(cd ../loopsie/tracker-ce && git ls-files . | grep -v '^README.md$') | tar -x -C ../loopsie/tracker-ce
```

Then change the commit above, and run `make test`, `tests/sim/run.sh` and `make device` before committing. If a build then asks for a file that isn't here, copy that one too: the list was made from what the compilers read, so a new `#include` upstream can add to it.
