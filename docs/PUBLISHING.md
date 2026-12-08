# Sharing Playground

Share source, not firmware. Every build contains manufacturer code, so a
generated `bento1.bin`, the SD-card files built against it, restore files or
install packages must not be uploaded, attached to issues or passed around.
Each person builds from their own original files.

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
