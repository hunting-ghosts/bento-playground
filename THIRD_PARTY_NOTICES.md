# Licensing

Bento Playground's own code and documentation are licensed under the
**GNU General Public License v3.0 or later** (see [LICENSE](LICENSE)).

Bundled third-party code keeps its original license. Each copy sits in a
`vendor/` folder next to its license file:

| Component | Where | License |
| --- | --- | --- |
| DaisySP (Electrosmith) — drum voices, oscillator, filter and utility helpers | `*/vendor/daisysp/` | MIT, see the `LICENSE` file in that folder |
| DaisySP-LGPL (Electrosmith) — compressor and biquad | `*/vendor/DaisySP-LGPL/` | LGPL-2.1, see the `LICENSE` file in that folder |
| KnowYourSynth (Sunrise Contributors) — control mappings and six-mode topology adapted in the Metal drum synth (`syncussion*.h`) | `eu4_work/drums/` | MIT, see `eu4_work/drums/syncussion.LICENSE` |

The exact upstream commits and every local change to vendored files are
recorded in the `UPSTREAM.json` file beside each vendor folder; the
KnowYourSynth source commit is named in its license file.

Generated data: `tools/port171/testmodus/gd_font.h` (the banner font of the
emulator/device test mode) holds 1-bit bitmaps rendered from **Rajdhani
SemiBold** (Copyright (c) 2014 Indian Type Foundry), licensed under the **SIL
Open Font License 1.1**; `make_gdfont.py` makes it from the font file, which is
not in this repository. The fonts for Settings → Font are made locally with
`tools/fonts/make_fonts.py` and are not included either.

The Drummer tools in `tools/drummer` convert the **Groove MIDI Dataset**
(Google Magenta, CC BY 4.0). The dataset and the groove files made from it are
not in this repository; when you make them, keep the credits that `pack.py`
writes with the files.

## Work by other Bento projects

- **romanjeff/bento_enhanced** (https://github.com/romanjeff/bento_enhanced,
  GPL-3.0), used as a reference only, no code copied:
  - trigger conditions: the semantics of 1ST, !1ST, PRE and !PRE
    (`eu4_work/integration/ratchet_audio.cpp`);
  - crash log: the crash-history idea and the stock crash record / file entry
    points (`eu4_work/integration/blackbox_ui.c`).
  Earlier Playground versions on 1.6.8 had an Analog oscillator following its
  design; Playground 1.0 on 1.7.1 no longer includes it.

## What this repository does not contain

No 1010music firmware is included, and none should ever be added. The build
tools read *your own* original Bento 1.6.1, 1.6.8 and 1.7.1 files and patch
them locally.
Firmware images you build contain 1010music's code as well as ours: keep them
for your own device and do not redistribute them.

Bento is a product and trademark of 1010music. This is an unofficial community
project and is not affiliated with or endorsed by 1010music.
