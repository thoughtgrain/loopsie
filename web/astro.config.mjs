// @ts-check
import { defineConfig } from "astro/config";
import rehypeRepoLinks from "./src/lib/rehype-repo-links.mjs";
import rehypeEmojiIcons from "./src/lib/rehype-emoji-icons.mjs";
import { iconDataUrl } from "./src/lib/phosphor.mjs";
import { starlightIconsVitePlugin } from "./src/lib/starlight-icons.mjs";
import starlight from "@astrojs/starlight";

// On GitHub Pages the workflow passes the site's URL and base path (a project site lives under
// /<repo>/). Locally both default so `npm run dev` just works.
const base = process.env.BASE_PATH || "/";
const repo = process.env.RELEASE_REPO || "thoughtgrain/loopsie";
const repoUrl = `https://github.com/${repo}`;

// The site is Loopsie's: the looper firmware's own guides (src/content/docs/guide). The
// first-song pages are in the order of the keys on the panel.
const looperSidebar = {
  label: "Loopsie",
  items: [
    { label: "What Loopsie is", slug: "guide" },
    {
      label: "Your first song",
      items: [
        "guide/first-song",
        "guide/first-song/load",
        "guide/first-song/play",
        "guide/first-song/record",
        "guide/first-song/steps",
        "guide/first-song/strip",
        "guide/first-song/effects",
        "guide/first-song/modulators",
        "guide/first-song/shared",
        "guide/first-song/scenes",
        "guide/first-song/song",
        "guide/first-song/perform",
        "guide/first-song/layers",
        "guide/first-song/save",
      ],
    },
    { label: "Import a tracker project", slug: "guide/import" },
    { label: "Every button", slug: "guide/buttons" },
  ],
};

export default defineConfig({
  site: process.env.SITE_URL || "https://thoughtgrain.github.io",
  base,
  trailingSlash: "ignore",
  markdown: {
    // The docs are written for GitHub: their relative links point at .md files and source files,
    // and they use emoji, which the site shows as Phosphor icons instead.
    rehypePlugins: [[rehypeRepoLinks, { base, repoUrl }], rehypeEmojiIcons],
  },
  vite: { plugins: [starlightIconsVitePlugin()] },
  integrations: [
    starlight({
      title: "Loopsie Docs",
      description: "Guides for Loopsie, a four-loop looper firmware for the original Polyend Tracker.",
      logo: { src: "./src/assets/mark.svg" },
      favicon: "/favicon.svg",
      social: [{ icon: "github", label: "Source on GitHub", href: repoUrl }],
      sidebar: looperSidebar.items,
      // The code-block copy button is drawn by Expressive Code, not Starlight's icon table.
      expressiveCode: { styleOverrides: { frames: { copyIcon: iconDataUrl("copy") } } },
      // Heading anchors get their icon from Starlight's Markdown step, which the Vite plugin
      // can't reach, so draw Phosphor's link icon over them with a mask instead.
      head: [
        {
          tag: "style",
          content: `.sl-anchor-icon svg{background-color:currentColor;-webkit-mask:${iconDataUrl("link-simple")} center/contain no-repeat;mask:${iconDataUrl("link-simple")} center/contain no-repeat}.sl-anchor-icon svg>*{display:none}`,
        },
      ],
      customCss: [
        "@fontsource/bebas-neue/400.css",
        "@fontsource-variable/albert-sans/wght.css",
        "@fontsource/jetbrains-mono/500.css",
        "./src/styles/starlight.css",
      ],
      // The landing page is dark only, so the docs are too.
      components: {
        ThemeProvider: "./src/components/starlight/ThemeProvider.astro",
        ThemeSelect: "./src/components/starlight/ThemeSelect.astro",
      },
    }),
  ],
});
