# Installation and restore

The easiest way is the [patcher](https://hunting-ghosts.github.io/bento-playground/patcher/). It runs in
your browser and builds Playground from your own copy of the official **1.7.1** firmware (from the bento
firmware channel of the 1010music Discord). Drop the official ZIP on the page, save `Bento_Playground.zip`
and copy its contents to the root of the SD card. Nothing is uploaded. If you'd rather build it yourself
from this source, see the [developer guide](DEVELOPER_GUIDE.md).

Back up your projects (copy the whole SD card) before installing anything.

## Install a build

The patcher (or your own build) gives you a patched `bento1.bin` and the Playground files for the
SD card. Install `bento1.bin` together with the **unchanged** `bento2.bin`
from your original 1.7.1 download, using Bento's normal SD-card update
procedure. Never mix files from different versions. Nothing here connects to
the device or installs anything for you, and no bootloader is included or
changed.

Copy the Playground files into a folder named **Playground** in the root of
the card:

- `ext.bin`, `ext_ovl.bin`, `m7core.bin`: Playground code that is loaded from
  the card. They must come from the same build as `bento1.bin`. Without them
  many Playground features are missing; without `m7core.bin` the audio side
  plays as on the official firmware.
- `Drummer/`: the groove library, if you made one (see the developer guide).
- `Init/Wavetable.wav`: the init wavetable new Wavetable tracks start with
  (made by `tools/wavetable/make_init_wavetable.py`).
- `fonts/`: the extra fonts for Settings → Font, if you made them.

On its first start, Bento Playground creates a `Drum Synths` folder on the SD card
with small silent marker files. They select the drum synths; they aren't
samples. Leave them where they are.

The first start after installing new firmware can take a little longer, and
the Bento may **restart once or twice** on its own before it settles. If it
keeps restarting after the third start, go back to the official firmware as
described below and please [report it](https://github.com/hunting-ghosts/bento-playground/issues/new?template=bug_report.md).

## Which firmware is installed

Press **PROJ** until you reach **Settings**. The firmware name is shown at the
bottom left, the label you chose for your own build. Please quote that name in
every bug report.

## Back to official 1.7.1

Install **both** original files of your 1.7.1 download (`bento1.bin` and
`bento2.bin`) with the same normal update procedure. Because the bootloader is
never touched, the usual route always works. The **Playground** folder can
stay on the card; the official firmware ignores it.

Projects saved with Bento Playground should open on the official firmware,
but this hasn't been tested in depth. Playground-only settings don't carry
over. Notes using 1ST/!1ST/PRE/!PRE play on every pass there and show a wrong
condition name, as A:B conditions always have. Keep backups of anything
important.

Don't share your build: it contains manufacturer firmware.
