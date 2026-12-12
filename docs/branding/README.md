# Branding

Original artwork made for Soulbringer Modern. It contains no artwork from the game: the night sky, the gold pipe frame with its blue orbs, the pentacle emblem, the sword and the jetty are drawn from scratch, in the spirit of the game's look.

| File | What it is |
|---|---|
| `../banner.png` | README banner, 2560 × 640 (shown at 1280 × 320) |
| `../launcher_banner.png` | Launcher banner, 1800 × 192 (shown at 900 × 96 at 100 % scaling) |
| `launcher_banner.svg` | Launcher banner source, 900 × 96 (chosen 2026-12-12): the banner's night sky, snow and pentacle, the title on one line ("Soulbringer" in Soulbringer Uncial with "MODERN" after it), no frame, sword or tagline |
| `launcher_icon.svg` | The launcher's icon: the banner's pentacle emblem, rendered on a transparent background to `src/launcher/sbm_launcher.ico` (256, 48, 32, 24, 16 px) |
| `banner.svg` | Banner source, 1280 × 320. The lettering uses the project's own bundled fonts (SIL Open Font License, `dist/fonts`): **Soulbringer Uncial** for the title and **Soulbringer Text** for the tagline |

To change the banner, edit `banner.svg`, then run `python tools/render_branding.py` from the repository folder (Windows, with Microsoft Edge and Pillow): it renders the SVG with headless Edge, loading the two fonts from `dist/fonts` (no internet connection needed), and writes `docs/banner.png`, `docs/launcher_banner.png` and `src/launcher/sbm_launcher.ico`. Check the result before committing it.

The README shows the PNG rather than the SVG because GitHub does not load custom fonts in SVG images: the title would fall back to a default font.
