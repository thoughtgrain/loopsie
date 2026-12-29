# Working in this repo (rules for AI coding agents and the people using them)

This is Loopsie: a four-loop looper firmware for the **original Polyend Tracker** (the MK66 one) and nothing else. A bug here isn't a red test. It's a click in someone's set, a project that won't load, or an update that leaves a Tracker needing its recovery pinhole. So I care more about a change being shown safe than about how much it does.

`README.md` is the manual and the design notes. Read the part about what you're changing first.

## 1. Where things are

| Folder | What | Rule |
| :--- | :--- | :--- |
| `source/engine/` | Tracks, clock, record, effects. Runs in the audio interrupt. | Section 2 applies to every line |
| `source/ui/` | Pages, pads, projects, card access. Main loop. | Talks to the engine through `Engine::post` and the `TrackView` atomics only |
| `source/app/` | The entry points the platform calls | |
| `host/` | The simulator build | Never part of the firmware |
| `tests/` | Host tests and simulator scripts | |
| `third_party/mutable/` | Clouds and stmlib, as they came | Don't reformat. Changes are listed in its README |
| `web/` | The site and the guides | Has its own `web/AGENTS.md`. A change to what a key does needs its guide changed too |
| `tracker-ce/` | Polyend's Tracker CE code Loopsie builds on | **Don't edit.** See `tracker-ce/README.md` |

## 2. The audio interrupt (these cause audible bugs)

`Engine::render` and everything it calls runs in the audio interrupt. So do the MIDI handlers. In there:

- **No SD card access.** It pre-empts the main loop's own card access mid-operation. Post a command or set a flag, and do the work in the main loop.
- **No heap.** No `new`, `delete`, `malloc`, `std::vector::push_back`, `std::string`.
- **No blocking, no UI calls.**
- **No `double`.** The MK66's FPU is single precision. An unsuffixed `0.5` becomes a slow library call. The device build has `-Wdouble-promotion -Werror` to catch it; the host build doesn't, so build for the device before calling something done.

The UI and the engine share nothing but the command queue (`Engine::post`, single producer, single consumer) and atomics.

## 3. Compatibility (these break people's projects)

- **Append only**: `Engine::Command`, `kParams[]`, `kGlobals[]`, the `StepFx` types. Projects store the numbers.
- **Old projects must keep loading and sounding the same.** A new field in a saved word or file has to read as "what it did before" when it's zero or missing.

## 4. Hardware facts

- **RAM is the tight one**: about 82 % of 256 KB used. Read the `Memory region` lines of every device build.
- **The image name must stay under 32 characters** and start with `PolyendTracker`. The makefile says why.
- **The display has a per-frame budget**; a control past it is silently not drawn.

## 5. Checks, cheapest first

| Check | Proves | How |
| :--- | :--- | :--- |
| Host tests | Engine logic, bit-exact audio | `make test` (AddressSanitizer, UBSan, `-Werror`) |
| Simulator suite | Pages, save and load, long loops | `tests/sim/run.sh` |
| Device build | It builds and fits | `make device` with GNU Arm `10.3-2021.10` |
| Hardware | It works | Flash the `.ptf` on an original Tracker |

**Never claim a check that wasn't run.** "Not tried on a Tracker" is fine to write, and expected. An engine change gets a host test as part of the change.

## 6. Editing and commits

- Format only the lines you changed, with `.clang-format`. Never whole files, never `third_party/` or `tracker-ce/`.
- Comments say why: the constraint, or the bug it prevents.
- One concern per change. No drive-by fixes.
- **No AI `Co-authored-by:` trailers, and no tool attribution or session links in commits or PRs.** Commit authors are people.
- On screen it's "loop" and "effect", never "track"; "pattern" is a set of eight steps.
- Third-party code needs an entry in `NOTICE.md`.
