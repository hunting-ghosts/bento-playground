"""Launch rendering/layout checks using the native page and widget classes."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N # 1.6.8 port: version-dependent native offsets
from pathlib import Path
import struct
import sys
import unittest

from test_integration import IMAGE, K16_IMAGE, UU, Fixture
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_SP, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_PC, UC_ARM_REG_LR

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "research/display_emulator"))
import emu
import render

VIEW = 0xC0F00000
POINT = 0x24070000
COLUMN_STRIDE = 0x15C0
CELL_STRIDE = 0x28C
BASE = 0x08040000
LAUNCH_VT = 0x0819DCE0
CELL_VT = 0x081B2944
BG = 0xF1
TEXT = 0xF2
SELECTED = 0xA3
KEEP = []
MODEL = 0x30024B00
ROOT_HEADER = 0x30034D48
OUT = 0x24071000
EVENT = 0x24071200
ENGINE = 0xC1800000


class Launch:
    def __init__(self):
        KEEP.append(self)
        self.e = emu.Emu(IMAGE)
        render.boot_gfx(self.e)
        self.e.call(0x08149B84, VIEW, count=50_000_000)
        self.tick()
        self.runtime = {}
        self.e.w(0x3000F650, ENGINE)
        def status(u, address, size, data):
            track = u.reg_read(UC_ARM_REG_R1)
            pos, row, queued = self.runtime.get(track, (-1, -1, -1))
            self.e.w(u.reg_read(UC_ARM_REG_R2), row)
            self.e.w(u.reg_read(UC_ARM_REG_R3), queued)
            u.reg_write(UC_ARM_REG_R0, pos & 0xFFFFFFFF)
            u.reg_write(UC_ARM_REG_PC, u.reg_read(UC_ARM_REG_LR))
        self.status_hook = self.e.u.hook_add(UC_HOOK_CODE, status, begin=0x081322AC, end=0x081322AC)
        self.e.u.ctl_remove_cache(0x081322AC, 0x081322D2)
        for track in range(8):
            self.e.w(self.column(track) + 0x124, 100 + track)
        # exp17: Play starts a clip through the pads' own native launch (model, &track id, row, 0, start=1); the
        # fixture has no model behind it, so the call is recorded here instead of run.
        self.launched = []
        def launch(u, address, size, data):
            sp = u.reg_read(UC_ARM_REG_SP)
            self.launched.append((u.reg_read(UC_ARM_REG_R0), self.e.r(u.reg_read(UC_ARM_REG_R1)),
                                  u.reg_read(UC_ARM_REG_R2), u.reg_read(UC_ARM_REG_R3), self.e.r(sp) & 255))
            u.reg_write(UC_ARM_REG_PC, u.reg_read(UC_ARM_REG_LR))
        self.e.u.hook_add(UC_HOOK_CODE, launch, begin=0x08136928, end=0x08136928)
        self.e.u.ctl_remove_cache(0x08136928, 0x08136940)

    def tick(self):
        self.e.u.mem_write(render.CTX, struct.pack("<II", 1, render.SURF))
        self.e.call(self.e.r(LAUNCH_VT), VIEW, render.CTX, count=50_000_000)

    def column(self, track):
        return VIEW + 0x34 + track * COLUMN_STRIDE

    def cell(self, track, row):
        return self.column(track) + 0x12C + row * CELL_STRIDE

    def paint(self):
        self.e.u.mem_write(render.CTX, struct.pack("<II", 1, render.SURF))
        render.paint(self.e, VIEW)
        return render.ui(self.e)

    def point_hit(self, cell, x, screen_y):
        self.e.w(POINT, x)
        self.e.w(POINT + 4, 480 - screen_y)
        return self.e.call(0x0816FA5C, cell, POINT)

    def set_clip(self, track, row, name, status, selected=False):
        cell = self.cell(track, row)
        self.e.w(cell + 0x278, 0x20001000 + track * 0x100 + row * 4)
        self.e.u.mem_write(cell + 0xE5, name.encode() + b"\0")
        self.e.u.mem_write(cell + 0x68 + 0x31, name.encode() + b"\0")
        self.e.w(cell + 0x34 + 0xA8, status)
        self.e.u.mem_write(cell + 0x288, bytes([int(selected)]))

    def event(self, code, track=None, row=0):
        self.e.u.mem_write(EVENT, struct.pack("<5I", code, 0, row, 0, 0))
        widget = VIEW if track is None else self.column(track)
        return self.e.call(self.e.r(self.e.r(widget) + 12 * 4), widget, EVENT)

    def select(self, track, row):
        self.event(0x79, track, row)

    def played(self):
        for model, _, _, zero, start in self.launched:
            assert (model, zero, start) == (MODEL, 0, 1), (hex(model), zero, start)
        return [(track, row) for _, track, row, _, _ in self.launched]

    def queue(self):
        return [struct.unpack("<6I", self.e.u.mem_read(ENGINE + i * 24, 24))
                for i in range(self.e.r(ENGINE + 0x620))]


class Tests(unittest.TestCase):
    def test_native_launch_grid_geometry_and_hit_targets_match(self):
        p = Launch()
        for track in range(8):
            column = p.column(track)
            x = 6 + 159 * track
            rect = lambda w: tuple(p.e.r(w + o) for o in (4, 8, 12, 16))
            self.assertEqual(rect(column), (x, 49, 159, 358))
            self.assertEqual(rect(column + 0x34)[2:], (0, 0))
            self.assertEqual(rect(column + 0x78), (x, 339, 159, 68))
            self.assertEqual(rect(column + 0xE8), (x, 339, 159, 68))
            for row in range(8):
                cell = p.cell(track, row)
                screen_top = 142 + row * 36
                self.assertEqual(rect(cell), (x, 480 - screen_top - 36, 159, 36))
                self.assertEqual(p.point_hit(cell, x + 74, screen_top + 10), 1)
                self.assertEqual(p.point_hit(cell, x + 160, screen_top + 10), 0)

    def test_relayout_of_single_column_is_corrected_next_tick(self):
        p = Launch()
        column = p.column(5)
        p.e.w(column + 8, 50)
        p.e.w(p.cell(5, 3) + 8, 219)
        p.tick()
        self.assertEqual(p.e.r(column + 8), 49)
        self.assertEqual(p.e.r(p.cell(5, 3) + 8), 480 - (142 + 3 * 36) - 36)

    def test_launch_cells_draw_native_names_selection_and_playback_state(self):
        # exp10 (design/exp10_mockups/launch.png): no triangles, left bars or progress line. Playing = faint
        # track-colour fill + white name, queued = 1 px track-colour outline + white name, stopped = grey name,
        # empty = blank; the cursor (initially track 1, row 1) = white 2 px frame.
        p = Launch()
        p.set_clip(0, 0, "Kick", 0xFFFFFF9C, selected=True)
        p.set_clip(1, 2, "Queued", 0x44C)
        p.set_clip(2, 3, "Running", 750)
        p.set_clip(4, 1, "Stopped", 0xFFFFFF9C)
        p.e.u.mem_write(p.column(0) + 0x78 + 0x31, b"Atmosphere\0")
        p.e.u.mem_write(p.cell(6, 6) + 0x288, b"\x01")   # exp13: native selection flag on an EMPTY cell
        pixels = p.paint()
        self.assertEqual(int(pixels[142 + 6 * 36 + 18, 6 + 6 * 159 + 40]), BG)   # empty stays blank (photo: grey ground)
        self.assertEqual(int(pixels[150, 14]), SELECTED)             # native clip selection ground (stopped clip)
        self.assertEqual(int(pixels[150, 171]), BG)
        self.assertEqual([int(pixels[152, x]) for x in (9, 10)], [TEXT, TEXT])   # cursor frame, 2 px
        self.assertEqual(int(pixels[152, 11]), SELECTED)
        running_top, running_x = 142 + 3 * 36, 6 + 2 * 159
        tint = (p.e.call(0x08140EBC, 2) & 15) | 0x60   # exp13: alpha 6 (alpha 2 was barely visible on the device)
        self.assertEqual(int(pixels[running_top + 32, running_x + 20]), tint)
        self.assertEqual(int(pixels[running_top + 32, running_x + 140]), tint)
        self.assertGreater(int((pixels[running_top:running_top + 36, running_x:running_x + 159] == TEXT).sum()), 20)
        self.assertEqual(int((pixels[running_top + 31:running_top + 35, running_x + 9:running_x + 150] == TEXT).sum()), 0)  # no progress line
        queued_top, queued_x = 142 + 2 * 36, 6 + 159
        queued_colour = p.e.call(0x08140EBC, 1)
        self.assertEqual(int(pixels[queued_top + 1, queued_x + 40]), queued_colour)   # outline top
        self.assertEqual(int(pixels[queued_top + 34, queued_x + 40]), queued_colour)  # outline bottom
        self.assertEqual(int(pixels[queued_top + 17, queued_x + 3]), queued_colour)   # outline left
        self.assertEqual(int(pixels[queued_top + 17, queued_x + 12]), BG)            # no triangle, no bar
        self.assertGreater(int((pixels[queued_top:queued_top + 36, queued_x:queued_x + 159] == TEXT).sum()), 20)
        stopped_top, stopped_x = 142 + 36, 6 + 4 * 159
        cell = pixels[stopped_top + 1:stopped_top + 35, stopped_x + 6:stopped_x + 153]   # (row 2 carries the pad window line)
        self.assertEqual(int((cell == TEXT).sum()), 0)
        self.assertGreater(int((cell == 0x62).sum()), 20)                             # grey name
        name_region = pixels[142:178, 6:165]
        self.assertGreater(int((name_region == TEXT).sum()), 20)
        header_region = pixels[73:141, 6:165]
        self.assertGreater(int((header_region == TEXT).sum()), 20)
        self.assertEqual(int(pixels[73, 30]), p.e.call(0x08140EBC, 0))

    def arrow(self, p, index):
        return p.e.call(UU["pg_launch_arrow"], 0xAF, index), p.e.call(UU["pg_launch_arrow"], 0xB0, index)

    def cursor_cells(self, pixels):
        # (track, row) of every cell whose left frame column x+3..x+4 is white over the cell's middle rows
        return [(t, r) for t in range(8) for r in range(8)
                if all(int(pixels[142 + r * 36 + 18, 6 + 159 * t + x]) == TEXT for x in (3, 4))]

    def test_exp10_arrows_move_the_cursor_and_the_pad_window_follows(self):
        p = Launch()
        p.e.u.mem_write(MODEL + 0x12C, b"\x1e")
        p.paint()
        self.assertEqual(self.cursor_cells(p.paint()), [(0, 0)])
        self.assertEqual(self.arrow(p, 0), (1, 1))                      # Left at track 1: consumed, stays
        for index in (9, 9, 8, 8, 8):                                   # Right, Right, Down x3
            self.arrow(p, index)
        p.tick()
        pixels = p.paint()
        self.assertEqual(self.cursor_cells(pixels), [(2, 3)])
        if N.FW168:
            # exp26: the window moves through the native scroll event (the model's handler stores MODEL+2540 and
            # property 71; whole-device test test_device168 Exp26LaunchWindow); here: the view's own scroll row +E434
            self.assertEqual(p.e.r(VIEW + 0xE434), 2)                   # window rows 3-4 holds the cursor row 4
            def step(i):                                                # the model handler's store, stood in for
                self.arrow(p, i); p.e.u.mem_write(MODEL + 0x2540, struct.pack('<I', p.e.r(VIEW + 0xE434)))
            p.e.u.mem_write(MODEL + 0x2540, struct.pack('<I', 2))
            for _ in range(7):
                step(8)
            self.assertEqual(p.e.r(VIEW + 0xE434), 6)                   # last row: window rows 7-8
            for _ in range(9):
                step(1)
            self.assertEqual(p.e.r(VIEW + 0xE434), 0)
        for _ in range(9):
            self.arrow(p, 9)
        p.tick()
        self.assertEqual(self.cursor_cells(p.paint()), [(7, 0)])
        p.e.u.mem_write(MODEL + 0x12C, b"\x02")                        # another page: arrows stay native
        self.assertEqual(self.arrow(p, 9), (0, 0))

    def test_exp10_play_and_stop_act_on_the_cursor_clip_without_a_group(self):
        p = Launch()
        p.e.u.mem_write(MODEL + 0x12C, b"\x1e")
        p.set_clip(2, 3, "C", 0xFFFFFF9C)
        p.paint()
        p.event(0x107B)                                                 # cursor on an empty cell: nothing
        self.assertEqual(p.queue(), [])
        for index in (9, 9, 8, 8, 8):
            self.arrow(p, index)
        p.event(0x107B)
        # (the arrows' pad-window rebind posts its own native pad messages; no clip start goes to the engine)
        self.assertEqual(p.played(), [(102, 3)]); self.assertEqual([e for e in p.queue() if e[3] in (0x63, 0x64)], [])
        p.runtime = {2: (40, 3, -1)}
        p.event(0x107C)
        self.assertEqual([(e[2], e[3], e[4]) for e in p.queue()][-1], (102, 0x64, 0))
        # with a Select group, Play/Stop act on the group, not on the cursor
        p.event(0x107A)
        p.set_clip(5, 1, "G", 0xFFFFFF9C)
        p.select(5, 1)
        p.event(0x107B)
        self.assertEqual(p.played()[1:], [(105, 1)])

    def test_exp10_footer_title_names_the_cursor_track_and_clip(self):
        p = Launch()
        p.e.u.mem_write(MODEL + 0x12C, b"\x1e")
        p.e.u.mem_write(p.column(3) + 0x78 + 0x31, b"Bell\0")
        p.set_clip(3, 1, "Bell B", 0xFFFFFF9C)
        p.paint()
        for index in (9, 9, 9, 8):
            self.arrow(p, index)
        p.e.u.mem_write(OUT, bytes(64))
        p.e.call(UU["pg_launch_toolbar"], MODEL, OUT)
        self.assertEqual(p.e.text(OUT), "Bell: Bell B")
        self.arrow(p, 8)                                                # empty cell: the track name alone
        p.e.call(UU["pg_launch_toolbar"], MODEL, OUT)
        self.assertEqual(p.e.text(OUT), "Bell")

    def test_only_justified_launcher_event_slots_are_hooked(self):
        original = Path(K16_IMAGE).read_bytes()
        candidate = IMAGE

        def word(image, address):
            return struct.unpack_from("<I", image, address - BASE)[0]

        self.assertNotEqual(word(candidate, LAUNCH_VT), word(original, LAUNCH_VT))
        self.assertEqual(word(candidate, LAUNCH_VT + 13 * 4),
                         word(original, LAUNCH_VT + 13 * 4))
        self.assertEqual(word(candidate, LAUNCH_VT + 12 * 4), UU["pg_launch_event"] | 1)
        self.assertEqual(word(candidate, 0x081B298C + 12 * 4), UU["pg_launch_column_event"] | 1)
        for slot in list(range(3, 14)):
            self.assertEqual(word(candidate, CELL_VT + slot * 4),
                             word(original, CELL_VT + slot * 4))
        table = 0x0819D418 - BASE
        self.assertEqual(candidate[table:table + 32],
                         original[table:table + 32])

    def test_select_does_not_launch_and_replaces_same_track_selection(self):
        p = Launch()
        p.set_clip(0, 0, "A", 0xFFFFFF9C)
        p.set_clip(0, 2, "B", 0xFFFFFF9C)
        p.set_clip(3, 5, "C", 0xFFFFFF9C)
        p.event(0x107A)
        p.select(0, 0)
        p.select(3, 5)
        p.select(0, 2)
        p.event(0x7B, 0, 2)
        self.assertEqual(p.queue(), [])
        pixels = p.paint()
        self.assertEqual(int(pixels[150, 12]), BG)
        # exp22: a Select mark is the same white 2 px frame as the cursor, on every marked clip; no fill
        self.assertEqual([int(pixels[152 + 2 * 36, x]) for x in (9, 10, 12)], [TEXT, TEXT, BG])
        self.assertEqual([int(pixels[152 + 5 * 36, x + 159 * 3]) for x in (9, 10, 12)], [TEXT, TEXT, BG])
        p.event(0x107B)
        self.assertEqual(p.played(), [(100, 2), (103, 5)])
        # exp22: tapping a marked clip again removes its mark
        p.select(3, 5)
        pixels = p.paint()
        self.assertNotEqual(int(pixels[152 + 5 * 36, 10 + 159 * 3]), TEXT)
        p.event(0x107B)
        self.assertEqual(p.played(), [(100, 2), (103, 5), (100, 2)])

    def test_group_stop_uses_native_queue_and_skips_stopped_tracks(self):
        p = Launch()
        p.event(0x107A)
        for track in range(8):
            p.set_clip(track, track, str(track), 0xFFFFFF9C)
            p.select(track, track)
        p.runtime = {0: (40, 0, -1), 2: (-1, -1, 2), 5: (60, 3, 5)}
        p.event(0x107C)
        self.assertEqual([(e[2], e[3], e[4]) for e in p.queue()],
                         [(100, 0x64, 0), (102, 0x64, 0), (105, 0x64, 0)])
        self.assertEqual(p.runtime[0], (40, 0, -1))

    def test_group_play_does_not_restart_playing_or_already_queued_selection(self):
        p = Launch()
        p.event(0x107A)
        for track in range(4):
            p.set_clip(track, track, "Clip", 0)
            p.select(track, track)
        p.runtime = {0: (40, 0, -1), 1: (-1, -1, 1), 2: (60, 0, -1),
                     3: (90, 3, 5)}
        p.event(0x107B)
        self.assertEqual(p.played(), [(102, 2), (103, 3)])

    def test_empty_replaced_and_other_project_clips_cannot_be_launched(self):
        p = Launch()
        p.set_clip(0, 0, "A", 0)
        # exp10: without a group Play acts on the cursor clip; keep the cursor on an empty cell here
        p.e.u.mem_write(MODEL + 0x12C, b"\x1e")
        p.paint()
        p.e.call(UU["pg_launch_arrow"], 0xAF, 9)
        p.event(0x107A)
        p.select(0, 0)
        p.select(0, 4)
        p.e.w(p.cell(0, 0) + 0x278, 0x20002000)
        p.event(0x107B)
        self.assertEqual(p.queue(), [])
        p.select(0, 0)
        p.e.w(MODEL, 0x20004000)
        p.e.call(UU["pg_launch_arrow"], 0xAF, 9)   # the other project starts with the cursor on track 1: move it off the clip
        p.event(0x107B)
        self.assertEqual(p.queue(), [])

    @unittest.skipUnless(N.FW168, "native pad rows exist in 1.6.8 only (08136AD6)")
    def test_exp3_the_two_clip_rows_the_pads_launch_are_outlined_in_white(self):
        # P168 exp3 (bring back the white square that shows which area the pads cover).
        # Native 1.6.8 lights pads 1-8 from clip row MODEL+2540 and pads 9-16 from the row below
        # (08136AFE..08136B10; the offset is checked against that native code by
        # tools/port/offset_evidence.py in CI). The page is painted through the native widget walk.
        p = Launch()
        row = lambda r: 142 + r * 36
        def outline(top_row):
            p.e.w(MODEL + 0x2540, top_row); p.tick(); px = p.paint()
            xs = (6 + 20, 6 + 159 * 3 + 80, 6 + 159 * 7 + 140)
            return ([int(px[row(r), x]) == TEXT for r in range(9) for x in xs],
                    [int(px[row(r) + 18, 6]) == TEXT for r in range(8)],
                    [int(px[row(r) + 18, 6 + 159 * 8 - 1]) == TEXT for r in range(8)],
                    [int(px[row(r + 1) - 1, x]) == TEXT for r in range(8) for x in xs])
        top, left, right, bottom = outline(3)
        self.assertEqual(top, [r == 3 for r in range(9) for _ in range(3)])          # top edge on row 4 only
        self.assertEqual(bottom, [r == 4 for r in range(8) for _ in range(3)])       # bottom edge under row 5
        # run 21 (decision, exp8b): thin white lines above and below, open sides (no left/right edges)
        self.assertEqual(left, [False] * 8); self.assertEqual(right, left)
        top, left, right, bottom = outline(0)                                        # the rows moved: old outline gone
        self.assertEqual(top, [r == 0 for r in range(9) for _ in range(3)])
        self.assertEqual(bottom, [r == 1 for r in range(8) for _ in range(3)])
        self.assertEqual(left, [False] * 8); self.assertEqual(right, left)

    def test_exp3_footer_play_and_stop_are_taken_at_the_model_event_entry(self):
        # P168 exp3 (the Launch footer Play/Stop do nothing on 1.6.8). Header actions enter at
        # the native model event entry 081403EC; the three Launch actions must be taken there, once,
        # and must not go on into the native handler (body after the replayed prologue: 081403F0).
        p = Launch(); p.paint(); p.e.u.mem_write(MODEL + 0x12C, b"\x1e")
        native = []
        def body(u, address, size, data):
            native.append(struct.unpack("<H", u.mem_read(u.reg_read(UC_ARM_REG_R1), 2))[0])
            sp = u.reg_read(UC_ARM_REG_SP)  # unwind push {r4,r5,r6,lr}; sub sp,#0x68
            u.reg_write(UC_ARM_REG_R0, 0); u.reg_write(UC_ARM_REG_PC, struct.unpack("<I", u.mem_read(sp + 0x68 + 12, 4))[0])
            from unicorn.arm_const import UC_ARM_REG_SP as SP
            u.reg_write(SP, sp + 0x68 + 16)
        p.e.u.hook_add(UC_HOOK_CODE, body, begin=0x081403F0, end=0x081403F0)
        def action(code):
            p.e.u.mem_write(EVENT, struct.pack("<5I", code, 0, 0, 0, 0))
            return p.e.call(0x081403EC, MODEL, EVENT)
        action(0x107A)                                   # Select
        for track in (0, 3):
            p.set_clip(track, track + 2, "Clip", 0xFFFFFF9C); p.select(track, track + 2)
        action(0x107B)                                   # Play
        self.assertEqual(p.played(), [(100, 2), (103, 5)])
        p.runtime = {0: (40, 2, -1), 3: (10, 5, -1)}; p.e.w(ENGINE + 0x620, 0)
        action(0x107C)                                   # Stop
        self.assertEqual([(e[2], e[3], e[4]) for e in p.queue()], [(100, 0x64, 0), (103, 0x64, 0)])
        self.assertEqual(native, [])
        action(0x79); self.assertEqual(native, [0x79])   # everything else still reaches the native handler
        p.e.u.mem_write(MODEL + 0x12C, b"\x02"); action(0x107B); self.assertEqual(native, [0x79, 0x107B])  # and off the Launch page

    def test_real_native_header_places_actions_immediately_left_of_song(self):
        p = Launch()
        p.e.call(0x08180198, ROOT_HEADER)
        p.e.u.mem_write(MODEL + 0x12C, b"\x1e")
        template = 0x08199008 - BASE + 23 * N.HDR_SIZE
        p.e.u.mem_write(OUT, IMAGE[template:template + N.HDR_SIZE])
        p.e.call(UU["device_header_prepare"], OUT)
        p.e.call(0x0817FAF8, ROOT_HEADER, OUT)
        for slot, code, label in [(2, 0x107A, "Select"), (3, 0x107B, "Play"),
                                  (4, 0x107C, "Stop"), (5, 0x56, "Song")]:
            button = ROOT_HEADER + N.ROOT_SLOTS + slot * 0xD0
            self.assertEqual(p.e.r(button + 0x14), code)
            self.assertEqual(p.e.text(button + 0x6D), label)
            self.assertEqual(bytes(p.e.u.mem_read(button + 0x30, 1)), b"\0")
        p.e.w(ROOT_HEADER + 0x2C, VIEW)
        p.e.u.mem_write(EVENT, struct.pack("<5I", 0x7A, 0, 0x107A, 0, 0))
        p.e.call(0x0817FE70, ROOT_HEADER, EVENT)
        self.assertEqual(bytes(p.e.u.mem_read(MODEL + 0x14D, 1)), b"\1")
        p.e.call(UU["device_header_prepare"], OUT)
        p.e.call(0x0817FAF8, ROOT_HEADER, OUT)
        self.assertEqual(bytes(p.e.u.mem_read(ROOT_HEADER + N.ROOT_SLOTS + 2 * 0xD0 + 0xAC, 1)), b"\1")
        p.set_clip(2, 4, "Group", 0xFFFFFF9C)
        p.select(2, 4)
        p.e.u.mem_write(EVENT, struct.pack("<5I", 0x7A, 0, 0x107B, 0, 0))
        p.e.call(0x0817FE70, ROOT_HEADER, EVENT)
        p.runtime[2] = (100, 4, -1)
        p.e.u.mem_write(EVENT, struct.pack("<5I", 0x7A, 0, 0x107C, 0, 0))
        p.e.call(0x0817FE70, ROOT_HEADER, EVENT)
        self.assertEqual(p.played(), [(102, 4)])
        self.assertEqual([(e[2], e[3], e[4]) for e in p.queue()], [(102, 0x64, 0)])

    def test_native_column_events_are_unchanged_outside_select_mode(self):
        p = Launch()
        calls = []
        def original(u, address, size, data):
            calls.append(u.reg_read(UC_ARM_REG_R0))
            u.reg_write(UC_ARM_REG_R0, 17)
            u.reg_write(UC_ARM_REG_PC, u.reg_read(UC_ARM_REG_LR))
        hook = p.e.u.hook_add(UC_HOOK_CODE, original, begin=0x08172A08, end=0x08172A08)
        self.assertEqual(p.event(0x79, 3, 2), 17)
        p.event(0x107A)
        self.assertEqual(p.event(0x79, 3, 0x48), 17)
        p.e.w(VIEW, 0x08190000)
        self.assertEqual(p.event(0x79, 3, 2), 17)
        self.assertEqual(calls, [p.column(3)] * 3)
        p.e.u.hook_del(hook)

    def test_scene_header_retains_its_native_actions(self):
        p = Launch()
        p.e.call(0x08180198, ROOT_HEADER)
        p.e.u.mem_write(MODEL + 0x12C, b"\x21")
        template = 0x08199008 - BASE + 26 * N.HDR_SIZE
        native = IMAGE[template:template + N.HDR_SIZE]
        p.e.u.mem_write(OUT, native)
        p.e.call(UU["device_header_prepare"], OUT)
        self.assertEqual(bytes(p.e.u.mem_read(OUT + N.HDR(0x74), 6 * 48)),
                         native[N.HDR(0x74):N.HDR(0x74) + 6 * 48])

    def test_native_audio_launch_quantizer_keeps_playing_clip_until_deadline(self):
        p = Fixture()
        KEEP.append(p)
        track, clock = 0xC0000000, 0xC0010000
        playing, next_clip = track + 0x240, track + 0xA88
        p.w(track + 0x86C0, playing)
        p.w(track + 0x86C4, playing)
        p.w(playing + 4, 1)
        p.u.mem_write(track + 0x20, b"\1")
        p.u.mem_write(next_clip + 0x28, b"\1\0")
        p.f(clock + 0x18, 1.0)
        p.w(clock + 0x30, 100)
        p.w(playing + 0x20, 50)
        # Native property 63 dispatch at 0806259C enters this quantizer.
        p.call(0x0805FA40, track, clock, 1)
        self.assertEqual(p.r(track + 0x86C0), playing)
        self.assertEqual(p.r(track + 0x86C4), next_clip)
        self.assertGreater(p.r(track + 0x86C8), p.r(clock + 0x30))

    def test_exp10_queued_outline_is_steady_and_the_play_position_repaints_nothing(self):
        p = Launch()
        p.set_clip(0, 0, "Play", 500)
        p.set_clip(1, 0, "Queue", 0xFFFFFF38)
        p.runtime[1] = (-1, -1, 0)
        p.e.w(0x3001FE2C, 0)
        p.tick()                                   # the first tick adopts the project (as on the device)
        pixels = p.paint()
        colour = p.e.call(0x08140EBC, 1)
        self.assertEqual(int(pixels[143, 6 + 159 + 40]), colour)
        self.assertEqual(int(pixels[158, 6 + 159 + 12]), BG)
        painted = []
        hook = p.e.u.hook_add(UC_HOOK_CODE, lambda *a: painted.append(1), begin=0x08166EF6, end=0x08166EF6)
        try:
            for tick, position in ((250, 600), (500, 700), (750, 990)):
                p.e.w(0x3001FE2C, tick)
                p.e.w(p.cell(0, 0) + 0x34 + 0xA8, position)
                p.e.u.mem_write(render.CTX, struct.pack("<II", 0, render.SURF))
                p.e.call(p.e.r(LAUNCH_VT), VIEW, render.CTX)   # (the native tick may ask for a pass; the cells must not draw)
                p.e.u.mem_write(render.CTX, struct.pack("<II", 0x100, render.SURF))
                for cell in (p.cell(0, 0), p.cell(1, 0)):
                    p.e.call(p.e.r(CELL_VT + 4), cell, render.CTX)
            self.assertEqual(painted, [])
        finally:
            p.e.u.hook_del(hook)


if __name__ == "__main__":
    unittest.main(verbosity=2)
