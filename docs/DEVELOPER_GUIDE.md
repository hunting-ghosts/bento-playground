# Building and checking Bento Playground

Most of Bento stays stock. These sources patch one exact application image,
add code for the extra instruments, sequencing and UI, and build three files
that Playground loads from the SD card. The controller stays unchanged; there
is no bootloader patch or automatic flashing.

Playground's source is written against **1.6.1**. Builds for later versions
are generated from it: tools find every native address Playground uses in your
own copy of the newer firmware and write a translated copy of the source,
which is then built. **1.7.1** is the current target and still in development
(see [STATUS.md](STATUS.md)); the **1.6.8** build is still in the source. You
need your own original downloads of every version involved (1.6.1, 1.6.8 and
1.7.1); none of them is in this repository.

The folder names come from development and are kept because the build uses
them. They aren't a menu of firmware versions.

| Folder | What's there |
|---|---|
| `eu4_work/integration` | Sequencer, UI, macros, ratchets, Motion, arpeggiator and audio adapters |
| `eu4_work/drums`, `eu4_work/track_fx` | Instruments and track processors |
| `k16_work`, `k16_overlay`, `tf2_work` | Sources still used by the build underneath |
| `chord_work` | Chord/progression code and checks |
| `tools/ext/port` | The SD-card code: `ext.bin` and its overlays (`ext_ovl.bin`) – Stepper, Drummer, Arranger, Chord view, melodic Steps and Euclid views, Multisample page, fonts and more |
| `tools/drummer` | Groove library format and tools, and the Drummer engine |
| `tools/port`, `bento_mods/profiles` | 1.6.1 → 1.6.8 address matching, translation and the reviewed version patches |
| `tools/port171` | The 1.7.1 port: address profile, builder, audio core (`m7core`), emulator tests |
| `research/display_emulator` | Emulator used by the tests (runs the real firmware code) |
| `tools` | Builders, tests and helpers |

## Safety and the bootloader

The bootloader is the recovery path: while it is untouched, any broken build can be undone by reinstalling the
official firmware. Everything below exists to keep it that way.

**Where code may go (main chip, `bento1.bin`)**
- `08000000..0803FFFF` – bootloader: never modified, never included.
- `08040000..081E0000` – application: the only area we patch; the image must end at or below `081E0000`.
- `080E0000..080FFFFF` – separate disk-mode program: left alone, except its unused zero tail
  `080F8A00..080FFFFC`, which the build checks is empty before using it. A build that wrote into the program itself
  boot-looped.
- `bento2.bin` (second chip) stays unchanged.
- The SD-card files (`ext.bin`, `ext_ovl.bin`, `m7core.bin`) are loaded into RAM, never into flash. Each one carries a
  checksum and the identity of the build it belongs to; a file that doesn't match is not used.

**What the build enforces**
- Input files must match known hashes.
- Every patch has declared bounds, is four-byte aligned and reverses byte-for-byte to the original.
- New code only goes into regions proven unused (zero) in the original, or freed by a documented cut (on 1.7.1, the
  plugin system), with guards.
- Vector table, stack and memory-protection settings are left as they are; heap changes are explicit and guarded.
- No automatic flashing.

**Rules for contributors**
- Never write to flash at runtime.
- Never use a new flash region without proving it unused and adding a build guard.
- Never commit firmware files, original or generated.
- Test on hardware with a backup of the official firmware and your SD card. Include the SD-card diagnostics file and
  the firmware label from Settings in bug reports.

## Build for 1.7.1

Use Python 3.10+, the packages in `requirements.txt` (in a virtual environment) and clang as your C/C++ compiler.
The 1.7.1 build is still a chain of development tools, not one command. Each tool explains its arguments in its
docstring. In order:

1. **Address profile.** Build Playground for 1.6.1 (`tools/build_g3.py`), run the port analysis of `tools/port`
   (`inventory.py`, `match_report.py`, `offsets_check.py`, `keys.py`, `make_profile.py`) from 1.6.1 to 1.6.8 and from
   1.6.1 to 1.7.1, then combine both routes with `tools/port171/compose_profile.py`. Places where the two routes
   disagree are marked for review; `bento_mods/profiles/bento-1.7.1.overrides.json` holds the reviewed answers.
2. **Translated tree.** Commit your changes first (the tool copies `git archive HEAD`, not your working files), then
   `tools/port171/make_tree171.py --profile <profile> --out <tree> --patch bento_mods/profiles/bento-1.7.1.patch
   --layout tools/port171/tree_layout171.json`.
3. **Image.** `tools/port171/build171.py --stage ui --tree <tree> --work <scratch> --out <dir> --controller
   <your 1.7.1 bento2.bin> --chord-editor 1 --label "my build"`. This applies the Playground look and name, switches
   off the plugin system, adds the audio-core loader and the UI layers, and checks every write against stock 1.7.1.
4. **Audio core.** In `tools/port171/m7core`: `build_m7core.py --image <dir>/bento1.bin --out <dir>/m7core.bin
   --tree <tree>` with one `--module` per part (filters, tf2, seqfx, live, arp, ratchet, mellock, melsend, steplock,
   k16glue, kick, plock, conditions, sites).
5. **SD-card code.** Inside the tree: `tools/ext/port/build_ext.py --build <folder> --out <dir>/ext.bin` with
   `EXT_DEFINES="M7X_CORE EXT_FW171"`, where the folder holds the finished image and the build workspace of step 3
   (see the docstring); it writes `ext_ovl.bin` next to it.
6. **Check.** `tools/port171/build171.py --verify-refs <dir>` checks the image and the three SD-card files together.

The Drummer's groove library is made with `tools/drummer` from the
[Groove MIDI Dataset](https://magenta.tensorflow.org/datasets/groove) (CC BY 4.0, keep its credits with the files);
the extra fonts with `tools/fonts/make_fonts.py` from the font files. Neither is in this repository. The init
wavetable (`Playground/Init/Wavetable.wav`) is generated by `tools/wavetable/make_init_wavetable.py`.

Generated firmware, the SD-card files, restore files and analysis output (which contains excerpts of the original
firmware) stay out of Git.

On macOS, some Keystone installs need their bundled library configured before the ARM builders can load it.

## Checks

The test suites run the real firmware code in an emulator, against the original firmware as the reference. The
1.7.1 suites are `tools/port171/test_*.py` (and `tools/port171/testmodus`). They read the stock image from `STOCK171`
and a finished build from `BENTO_FULL171`; `TREE171` points at the translated tree. The emulator covers the UI chip
and, for the audio-core tests, single functions of the audio chip. It doesn't render audio.

During development, run the suites that cover what you changed; run everything before you share a change.

### 1.6.8

The 1.6.8 build path is still in the source, but new work goes into the 1.7.1 port first and the 1.6.8 build isn't
checked for every change: `tools/build_playground_168.py --stock-161 <1.6.1 bento1.bin> --stock-168
<folder with the 1.6.8 pair> --label "my build" --out build/playground`. Its checks run inside the translated tree it
writes (`build/playground/work/tree-1.6.8`) with `tools/validate_p30.py`.

### GitHub Actions

The original firmware can't be put in a public repository, so no workflow is part of this export. In your own fork
you can run the build and the suites on GitHub Actions with your original files in a **private** location that the
workflow downloads (for example a private repository read with a token stored as a secret), and read only the text
results. Never commit the firmware or publish it, and don't let generated images leave the runner.

## Porting to another firmware version

Moving to a new version is done with a method, not by hand: list every place where Playground touches or calls the
original code (the hook inventory), find each one in the new version from its surrounding instructions (the hook
finder), compare the result with a second matcher, and review the few places where the two disagree. The method is
written up in the community lab's
[porting notes](https://github.com/hunting-ghosts/bento-community-lab/tree/main/research/porting). For 1.7.1 the
profile was built along two routes (directly from 1.6.1 and through the 1.6.8 port), and the audio-chip code moved
out of the image into `m7core.bin`, because 1.7.1 left too little free flash.

## Build identity

`--label` is the name the device shows in Settings. Use your own name for your builds so bug reports stay clear.
Changed source gives a different image and hash.

Please keep changes small, preserve the native behaviour around them, and include a test or a clear way to check a
fix. Third-party license texts and provenance stay with their sources. See [publishing notes](PUBLISHING.md):
generated firmware never goes online.
