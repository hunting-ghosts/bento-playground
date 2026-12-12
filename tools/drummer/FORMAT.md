# Bento Drummer groove files (`.bdg`, version 1)

One file per style on the SD card, e.g. `/Drummer/01_Rock.bdg`. Little-endian. Made by `pack.py` from `curate.py`'s library.

## Header (40 bytes)
| Off | Type | Field |
|---|---|---|
| 0 | char[4] | magic `BDG1` |
| 4 | u16 | version (1) |
| 6 | u16 | reserved |
| 8 | char[24] | style name, NUL-padded |
| 32 | u16 | groove count G |
| 34 | u16 | fill bar count F |
| 36 | u32 | offset of the fill pool |

## Groove table (G × 40 bytes, right after the header)
| Off | Type | Field |
|---|---|---|
| 0 | char[24] | groove name (shown on the Groove encoder) |
| 24 | u16 | source tempo (BPM) |
| 26 | u8 | feel: 0 = 8ths, 1 = 16ths, 2 = shuffle (sets Grid; replaces the Grid encoder) |
| 27 | u8 | power hand: 0 hats, 1 open hat, 2 ride, 3 crash |
| 28 | u8 | flags: bit0 halftime |
| 29 | u8 | source drummer number (fills from the same drummer are preferred) |
| 30 | u16 | bar count |
| 32 | u32 | offset of the first bar |
| 36 | u32 | reserved (0) |

## Bar record (variable)
6-byte head, then N × 3-byte hits. Bars of a groove follow each other in performance order (Variation can follow the original order).
| Off | Type | Field |
|---|---|---|
| 0 | u8 | complexity rank inside the groove, 0 = simplest … 255 = busiest (Complex picks bars near this) |
| 1 | u8 | loudness (mean main-hit velocity × 2) |
| 2 | u8 | flags: bit0 fill-like bar, bit1 crash on the one |
| 3 | u8 | power hand of this bar (as above) |
| 4 | u8 | drummer number (fill pool only; 0 in grooves) |
| 5 | u8 | hit count N |

Hit (3 bytes): `step << 4 | role`, velocity 1–127, micro offset int8 in 1/24 of a 16th (−12…+12).
Roles: 0 kick, 1 snare, 2 rim, 3 closed hat, 4 open hat, 5 low tom, 6 mid tom, 7 high tom, 8 crash, 9 ride. Roles are mapped to pads by the automatic role detection.

## Fill pool
F bar records (fill recordings of this style) at the header's fill offset. Fill-only fields: complexity 255, drummer number set.

Credits: `CREDITS.txt` (CC BY 4.0, Google Magenta) must ship with the files.
