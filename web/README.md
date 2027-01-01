# The Loopsie website

This is the site at <https://thoughtgrain.github.io/loopsie/>: a landing page and the guides. It's built with [Astro](https://astro.build), with [Starlight](https://starlight.astro.build) for the guides, and published to GitHub Pages. It lives in `web/` so it's nowhere near the firmware's sources.

## What's where

| Path | What |
| :--- | :--- |
| `src/pages/index.astro` | The landing page: the hero, the feature cards, the install steps |
| `src/content/docs/guide/` | The guides, written by hand as Markdown and MDX. `first-song/` is the walk from an empty Tracker to a saved song; `buttons.md` is every control in one table |
| `src/assets/looper/` | Every screenshot. They come from the simulator, not from a camera |
| `src/config.ts` | The links a maintainer might want to change: the repository, Polyend's pages |
| `astro.config.mjs` | Starlight's setup and the guide's sidebar |
| `src/styles/` | `global.css` for the landing page, `starlight.css` mapping the same colours and fonts onto Starlight. Both are dark only, which is why `src/components/starlight/` replaces Starlight's theme picker |
| `src/lib/` | Two small rehype plugins (relative links, emoji to icons) and the icon set |

## Working on it

```
npm install
npm run dev      # the site at localhost, base path /
npm run build    # what CI runs; the output is dist/
```

Locally the base path is `/`. On GitHub Pages it's `/loopsie/`, which the deploy workflow sets, so write links with the helpers the pages already use and not as bare `/something` paths.

## The rule that matters

**A change to what a key does needs its guide changed in the same commit.** The guides are the manual people have open next to the Tracker, and a guide that's one build behind is worse than none. The same goes for screenshots: if a page looks different, retake the picture.

Screenshots are taken with the simulator (`host/`), driven by a script, so they're the firmware's own pixels. `tests/sim/run.sh` leaves a set in `build-test/sim/` every time it runs; most of the pictures in the guides are copies of those.

## How it's published

`.github/workflows/web.yml` builds and deploys on every push to `main` that touches `web/`. Nothing else is needed: there's no release list to refresh, because the download buttons link to the repository's releases page and not to one build.
