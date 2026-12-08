/* Port 1.7.1 (session 9, package 5): the chord progression editor (chord_work/device.c editor + native_insert.c) as part of
 * the Chord overlay OVL_CHD, so it no longer needs firmware flash (about 14 KB). The code is the firmware's own source,
 * compiled here with the firmware build's translated headers (build_ext.py PAGES, like trackfx.c / drumsyn.c);
 * BENTO_CHORD_OVL_PART renames its entry points to ced_* and drops the parts the image keeps (chord_project_scale,
 * chord_diatonic). The image calls it through hook 8 (ext_pg ops 64..79 -> ovl.c pages -> ced_o) behind its own cheap
 * gates (device.c CHORD_FORWARD); its state stays in the heap block of chord_state_slot (resident). ext.ld puts only this
 * object's code into the overlay: its constant data (labels, names - pointers the native registry and header records keep
 * after the call) stays resident in SRAM4. GPL-3.0-or-later. */
#define BENTO_CHORD_OVL_PART 1
#include "native_insert.c"
#include "device.c"
