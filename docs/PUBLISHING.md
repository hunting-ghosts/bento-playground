# Sharing Playground

Share source and the patcher, not firmware. A patched `bento1.bin` contains
manufacturer code, so it and complete install packages (the patcher's
`Bento_Playground.zip` included) must not be uploaded, attached to issues or
passed around. Everyone builds their own from their own copy of the official
firmware.

The [patcher](https://hunting-ghosts.github.io/bento-playground/patcher/)
follows that rule: `playground.patch` holds only the bytes Playground changes
in `bento1.bin` (made by `tools/release/make_patch.py` in the development
repository), and the Playground files next to it (`ext.bin`, `ext_ovl.bin`,
`m7core.bin`, fonts, Drummer library, init wavetable) are Playground's own and
contain no 1010music code. The patcher accepts only the exact official 1.7.1
files and checks every result by hash.

Source snapshots contain current source and guides, not development archives,
test logs or old tester packages. Code is copied unchanged; comments are
cleaned of private notes, and local default paths in tools are made relative.
User-facing docs live separately. `SOURCE_MANIFEST.json` records the file
hashes and the date of the snapshot.

Before sharing another snapshot, preserve the licenses and review the outgoing
files for firmware, personal data and private notes. Software checks and
hardware results need to stay separate.

Our additions are GPL-3.0-or-later. DaisySP retains its MIT/LGPL-2.1 notices
and provenance. None of that grants rights to redistribute 1010music's code.
