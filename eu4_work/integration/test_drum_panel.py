"""DaisyDrums panels through native constructors, encoders and finger dispatch."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N # 1.6.8 port: version-dependent native offsets
import struct
import unittest

from test_syncussion_ui import Panel, VIEW, POINT, render, UC_HOOK_CODE
from test_integration import CANDIDATE, UU
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_LR, UC_ARM_REG_PC

NAMES = ("Kick", "Snare", "HiHat", "Clap", "Tom")
KEYS = (N.NKEY(0x1a0), N.NKEY(0x1a1), N.NKEY(0x1a2), N.NKEY(0x1a4), N.NKEY(0x1a5), N.NKEY(0x1a6), N.NKEY(0x1a9))
MIX_KEYS = (2, 3, 4, 0xe5, 0x36, 0x37, 0x32, 0x33)


class Drums(Panel):
    def __init__(self, engine=0):
        super().__init__(self.engine_path(engine))
        self.assigned = []
        self.hooks.append(self.u.hook_add(UC_HOOK_CODE, self.assign,
                                         begin=UU["drum_assign"], end=UU["drum_assign"]))

    @staticmethod
    def engine_path(engine):
        return ("\\Drum Synths\\"+NAMES[engine]+".wav\0").encode()

    def assign(self, u, address, size, data):
        pad, cell, engine = [u.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)]
        self.assigned.append((pad, self.e.r(cell), engine))
        self.path = self.engine_path(engine)
        u.reg_write(UC_ARM_REG_R0, 1)
        u.reg_write(UC_ARM_REG_PC, u.reg_read(UC_ARM_REG_LR))

    def engine_point(self, index):
        return 6+10+index*159+78, 8+30+20  # R6.4: footer toggle size (157, pitch 159)

    def pointer(self, index):
        x, top = self.engine_point(index)
        self.e.w(POINT, x)
        self.e.w(POINT+4, 480-top)

    def values(self):
        return bytes(self.u.mem_read(0x24043528, 7)), bytes(self.u.mem_read(0x24043d80, 1))

    def set_track(self, track):
        # Execute the real property getter; leave the unrelated +131 byte zero.
        self.e.w(0x30024b0c, 0x20018000)
        self.e.w(0x30024b10, 1)
        self.u.mem_write(0x20018000, struct.pack("<IHBB", track, 0x131, 1, 0))


class Tests(unittest.TestCase):
    def test_engine_picker_has_five_drums_and_syncussion_but_not_subtractive(self):
        p = Panel()
        descriptor = p.e.r(0x30031484)+N.NKEY(0x1ad)*32
        choices = p.e.r(descriptor+8)
        self.assertEqual(p.e.r(descriptor+12), 6)
        self.assertEqual([p.e.text(p.e.r(choices+4*i)) for i in range(6)],
                         ["Kick", "Snare", "HiHat", "Clap", "Tom", "Metal"])
        self.assertEqual(p.call("drum_assign", 0, 0x2003f000, 6), 0)

    def test_all_five_engines_render_with_exact_encoder_keys(self):
        out = CANDIDATE/"screens"
        out.mkdir(exist_ok=True)
        for engine, name in enumerate(NAMES):
            with self.subTest(engine=name):
                p = Drums(engine)
                expected = KEYS+(N.NKEY(0x1b0),) if engine == 0 else KEYS+(0,) if engine == 4 else KEYS[:5]+(0,)*3
                self.assertEqual(struct.unpack("<8H", p.u.mem_read(VIEW+0x703c, 16)), expected)
                # Engine row: E1 is the engine selector, E2..E8 stay unbound.
                self.assertEqual(struct.unpack("<8H", p.u.mem_read(VIEW+0x703c+0xa0, 16)), (N.NKEY(0x1ad),)+(0,)*7)
                self.assertEqual(p.e.text(render.ROOT+0x34), "")
                self.assertEqual(p.e.text(VIEW+0x80b4+0x31), name+" / Pad 1")
                p.paint()
                p.save(out/("daisydrums-"+name.lower()+".png"))

    def test_exp10_no_engine_row_and_top_touches_never_switch_the_engine(self):
        # exp10: the engine icon row and the waveform preview are gone; the top of the page is the Mix
        # header (native touches); no touch there switches the engine.
        p = Drums()
        self.assertEqual(p.u.mem_read(VIEW+0x4828+0x30, 1), b"\1")
        self.assertEqual(p.u.mem_read(VIEW+0x2430+0x30, 1), b"\0")
        for engine in (1, 2, 3, 4, 5, 0):
            p.pointer(engine)
            self.assertEqual(p.call("drum_panel_point", VIEW+0x4828, POINT, POINT+16), 0)
            p.finger(*p.engine_point(engine), True)
            p.finger(*p.engine_point(engine), False)
        self.assertEqual(p.assigned, [])
        self.assertEqual(p.e.text(VIEW+0x80b4+0x31), "Kick / Pad 1")

    def test_lower_third_touch_keeps_the_focus_box_on_the_faders(self):
        # R6.5 (full-width rectangle above the footer).
        p = Drums()
        p.paint()
        box = p.e.r(VIEW+0x38+0x2c)+0x208
        p.finger(600, 420, True)
        p.finger(600, 420, False)
        p.paint(False)
        self.assertEqual([p.e.r(box+o) for o in (4, 8, 12, 16)], [6, 49, 1268, 333])

    def test_drag_pad_engine_and_view_changes_cancel_pending_engine_taps(self):
        for change in ("drag", "pad", "engine", "view", "finger"):
            with self.subTest(change=change):
                p = Drums()
                bar = VIEW+0x4828
                p.pointer(2)
                p.call("macro_bar_down", bar, POINT, 1)
                if change == "drag":
                    p.e.w(POINT, p.e.r(POINT)+60)  # R6.3: 40 px tap tolerance
                    p.call("macro_bar_move", bar, POINT, 1)
                elif change == "pad":
                    p.e.w(VIEW+0x87bc, 0x222)
                elif change == "engine":
                    p.path = p.engine_path(1)
                    p.call("kick_ui_before", VIEW)
                    p.call("kick_ui_after", VIEW)
                elif change == "view":
                    p.select_view(True)
                    p.select_view(False)
                p.pointer(2)
                p.call("macro_bar_up", bar, POINT, 2 if change == "finger" else 1)
                self.assertEqual(p.assigned, [])

    def test_exp10_up_down_choose_header_or_body_and_footer_is_title_plus_motion(self):
        p = Drums()
        before = p.values()
        group = p.e.r(VIEW+0x38+0x2c)
        for mix in (True, False, True, False):
            p.select_view(mix)
            p.call("kick_ui_after", VIEW)
            self.assertEqual(struct.unpack("<8H", p.u.mem_read(VIEW+0x703c+0x50, 16)), MIX_KEYS)
            for offset, hidden in ((0x38, False), (0x2430, False), (0x4828, True)):
                self.assertEqual(p.u.mem_read(VIEW+offset+0x30, 1), bytes([hidden]))
            self.assertEqual(p.e.r(group+0x39c), int(mix))
            self.assertEqual(p.u.mem_read(group+0x208+0x30, 1) != b"\1", mix)   # lines only on the active header
            self.assertEqual([p.e.r(render.ROOT+0x34+N.HDR(0x74)+i*48+44) for i in (2, 3, 4, 5)],
                             [0, 0, 0, 0x1076])
        self.assertEqual(p.values(), before)

    def test_native_encoders_edit_sound_and_click_without_editor_rebuilds(self):
        p = Drums()
        rebuilt = []
        hook = p.u.hook_add(UC_HOOK_CODE, lambda *args: rebuilt.append(1),
                            begin=0x08152144, end=0x08152144)
        try:
            for column, key in enumerate(KEYS+(N.NKEY(0x1b0),)):
                slot = VIEW+0x70+column*0x468
                self.assertEqual(struct.unpack("<H", p.u.mem_read(slot+0x9c, 2))[0], key)
                p.e.w(0x3001fe2c, 1000+column*100)
                p.e.call(0x08171e44, slot, 1280000)
                actual = p.values()[1][0] if column == 7 else p.values()[0][column]
                self.assertEqual(actual, 180 if column == 0 else 100)
                p.e.w(0x3001fe2c, 2000+column*100)
                p.e.call(0x08171e44, slot, -1280000 & 0xffffffff)
                actual = p.values()[1][0] if column == 7 else p.values()[0][column]
                self.assertEqual(actual, 25 if column == 0 else 0)
        finally:
            p.u.hook_del(hook)
        self.assertEqual(rebuilt, [])

    def fills(self, p):
        fills = []
        def capture(u, address, size, data):
            x, y, w, h = struct.unpack("<4i", u.mem_read(u.reg_read(UC_ARM_REG_R0), 16))
            fills.append((x, 480-y-h, w, h, u.reg_read(UC_ARM_REG_R1)))
        hook = p.u.hook_add(UC_HOOK_CODE, capture, begin=0x08166ef6, end=0x08166ef6)
        try:
            p.e.w(render.CTX, 0x101)
            p.call("pg_bar_paint", VIEW+0x38, render.CTX)
        finally:
            p.u.hook_del(hook)
        return fills

    def test_drum_d_tiles_under_their_encoders_and_not_touch_draggable(self):
        # exp13 (canvas "Drum option D"): picture tiles (outline in the rule grey, y 162..420) aligned with the
        # encoders they belong to; the last tile reaches the right edge. No faders any more.
        spans = {0: [(6, 632), (642, 314), (960, 314)], 1: [(6, 632), (642, 632)], 4: [(6, 632), (642, 314), (960, 314)]}
        for engine, want in spans.items():
            with self.subTest(engine=NAMES[engine]):
                p = Drums(engine)
                fills = self.fills(p)
                tops = sorted((x, w) for x, top, w, h, c in fills if top == 162 and h == 1 and c == 0xf3)
                self.assertEqual(tops, want)
                self.assertFalse([r for r in fills if r[2:4] in ((22, 178), (38, 10))])   # no fader parts
        p = Drums()
        before = p.values()
        p.e.w(POINT, 85)
        p.e.w(POINT+4, 480-180)
        self.assertEqual(p.call("drum_panel_point", VIEW+0x38, POINT, POINT+16), 0)
        p.finger(85, 180, True)
        p.finger(85, 100, True)
        p.finger(85, 100, False)
        self.assertEqual(p.values(), before)

    def test_drum_d_curves_follow_their_values_in_the_track_colour(self):
        import numpy as np
        for engine in range(5):
            p = Drums(engine)
            p.e.w(0x30035f40, 100)
            p.paint()
            colour = p.e.call(0x08140ebc, 0)
            pixels = render.ui(p.e)
            self.assertGreater(int((pixels[170:385, 6:1274] == colour).sum()), 300, NAMES[engine])
            # the first two controls of the body tile (Tune, Decay) change its curve
            for column in (0, 1):
                with self.subTest(engine=NAMES[engine], column=column):
                    tiles = []
                    for high in (False, True):
                        value = (180 if high else 25) if column == 0 and engine in (0, 4) else 100 if high else 0
                        p.u.mem_write(POINT, struct.pack("<4I", 0xcf, 0x13e, KEYS[column], value))
                        p.call("kick_ui_event", VIEW, POINT)
                        p.paint(False)
                        tiles.append(render.ui(p.e)[170:385, 16:626].copy())
                    self.assertFalse(np.array_equal(*tiles))

    def test_original_sized_readouts_do_not_clip_four_digit_tuning_values(self):
        import numpy as np
        p = Drums()
        label, string = POINT+0x1000, POINT+0x1100
        p.e.call(0x0817e7c0, label)
        p.e.call(0x0817e810, label, 0)
        for value in ("1170 Hz", "1855 Hz", "3200 Hz"):
            p.u.mem_write(string, value.encode()+b"\0")
            p.e.call(0x0817e85e, label, string)
            glyphs = []
            for width in (146, 200):
                p.u.mem_write(render.FB, bytes([0xf1])*(1280*480))
                p.u.mem_write(label+4, struct.pack("<4i", 0, 480-64, width, 64))
                p.u.mem_write(label+0x51, b"\2")
                p.u.mem_write(label+0x53, bytes([0xf2, 0xf1]))
                p.u.mem_write(label+0x56, b"\1")
                p.u.mem_write(label+0x5c, b"\1")
                p.e.w(render.CTX, 0x101)
                p.e.call(0x0817e448, label, render.CTX, label+4)
                pixels = render.ui(p.e)[:64, :width]
                ys, xs = np.nonzero(pixels != 0xf1)
                self.assertTrue(len(xs), value)
                glyphs.append(pixels[ys.min():ys.max()+1, xs.min():xs.max()+1].copy())
            self.assertTrue(np.array_equal(*glyphs), value)

    def test_readouts_use_large_white_values_and_native_size_dim_labels_on_black(self):
        # Run 16 (MAINTAINER RULE, design/native/native_settings_drum.png): every text at the native size (Rajdhani 24,
        # font 0): values white, labels dim grey, section titles in the track colour (mixed case); never font 3.
        p = Drums()
        labels = []
        def capture(u, address, size, data):
            label = u.reg_read(UC_ARM_REG_R0)
            labels.append((p.e.text(label+0x31), bytes(u.mem_read(label+0x53, 3)),
                           struct.unpack("<4i", u.mem_read(label+4, 16))[2:]))
        hook = p.u.hook_add(UC_HOOK_CODE, capture, begin=0x0817e448, end=0x0817e448)
        try:
            p.e.w(render.CTX, 0x101)
            p.call("pg_bar_paint", VIEW+0x38, render.CTX)
        finally:
            p.u.hook_del(hook)
        values = [entry for entry in labels if entry[0].endswith((" Hz", "%"))]
        self.assertEqual(len(values), 8)
        for text, style, rect in values:
            self.assertEqual(style, bytes([0xf2, 0xf1, 0]))
            self.assertEqual(rect, (150, 26))
        # exp13 (drum page D): the tile captions are dim like the labels (the curves carry the track colour)
        names = [entry for entry in labels if entry[1][0] == 0xf6]
        self.assertEqual([entry[0] for entry in names], ["Tune", "Decay", "Tone", "Impact", "Sweep", "Sweep Dec", "Punch", "Click", "Body", "Sweep", "Transient"])
        for text, style, rect in names[:8]:
            self.assertEqual(style, bytes([0xf6, 0xf1, 0]))
            self.assertEqual(rect, (150, 26))
        self.assertFalse([entry for entry in labels if entry[1][2] == 3])  # no small (15 px) text at all

    def test_exp10_sound_controls_repaint_without_rebuilds(self):
        # exp10: every sound control repaints the page (exp13: its value in the label/value row) without a rebuild.
        import numpy as np
        for engine in range(5):
            p = Drums(engine)
            p.e.w(0x30035f40, 100)
            p.paint()
            rebuilt = []
            hook = p.u.hook_add(UC_HOOK_CODE, lambda *args: rebuilt.append(1),
                                begin=0x08152144, end=0x08152144)
            try:
                count = 8 if engine == 0 else 7 if engine == 4 else 5
                for column in range(count):
                    with self.subTest(engine=NAMES[engine], column=column):
                        shown = []
                        for high in (False, True):
                            value = (180 if high else 25) if column == 0 and engine in (0, 4) else 100 if high else 0
                            key = N.NKEY(0x1b0) if column == 7 else KEYS[column]
                            p.u.mem_write(POINT, struct.pack("<4I", 0xcf, 0x13e, key, value))
                            p.call("kick_ui_event", VIEW, POINT)
                            p.paint(False)
                            shown.append(render.ui(p.e)[110:140, 6+159*column:165+159*column].copy())
                        self.assertFalse(np.array_equal(*shown))
                partial = render.ui(p.e).copy()
                p.paint()
                self.assertTrue(np.array_equal(partial, render.ui(p.e)))
            finally:
                p.u.hook_del(hook)
            self.assertEqual(rebuilt, [])

    def test_exp10_row_two_draws_nothing_without_a_held_step(self):
        # exp10: no engine name, ENGINE title, symbols or waveform; row 2 only carries a held step's strip.
        p = Drums()
        labels, fills = [], []
        hooks = [p.u.hook_add(UC_HOOK_CODE, lambda u, *a: labels.append(p.e.text(u.reg_read(UC_ARM_REG_R0)+0x31)),
                              begin=0x0817e448, end=0x0817e448),
                 p.u.hook_add(UC_HOOK_CODE, lambda u, *a: fills.append(u.reg_read(UC_ARM_REG_R1)),
                              begin=0x08166ef6, end=0x08166ef6)]
        try:
            p.e.w(render.CTX, 0x101)
            p.call("pg_bar_paint", VIEW+0x4828, render.CTX)
        finally:
            for h in hooks:
                p.u.hook_del(h)
        self.assertEqual(labels, [])
        self.assertEqual(set(fills), {0xf1})

    def test_settled_paint_is_cached_and_values_and_track_colour_invalidate(self):
        p = Drums()
        p.e.w(0x30035f40, 100)
        p.paint()
        fills = []
        hook = p.u.hook_add(UC_HOOK_CODE, lambda *args: fills.append(1),
                            begin=0x08166ef6, end=0x08166ef6)
        try:
            p.e.w(render.CTX, 0x100)
            for offset in (0x38,):  # exp10: row 2 (0x4828) is hidden unless a step is held, so never painted here
                p.call("pg_bar_paint", VIEW+offset, render.CTX)
            self.assertEqual(fills, [])
            p.u.mem_write(POINT, struct.pack("<4I", 0xcf, 0x13e, N.NKEY(0x1a1), 80))
            p.call("kick_ui_event", VIEW, POINT)
            p.call("pg_bar_paint", VIEW+0x38, render.CTX)
            self.assertTrue(fills)
            fills.clear()
            p.set_track(2)
            p.call("pg_bar_paint", VIEW+0x38, render.CTX)
            self.assertTrue(fills)
        finally:
            p.u.hook_del(hook)

    def test_exp10_active_row_lines_and_the_other_row_dimmed(self):
        # exp10 (drum_mix.png / drum_synth.png): header active = white lines above and below the header with
        # open sides, body dimmed; synth active = no lines, header labels dimmed. No blue rectangle.
        import numpy as np
        for panel in (Panel(), *(Drums(engine) for engine in range(5))):
            with self.subTest(path=panel.path):
                panel.e.w(0x30035f40, 100)
                panel.paint()
                synth = render.ui(panel.e).copy()
                colour = panel.e.call(0x08140ebc, 0)
                self.assertGreater(int((synth[180:360, 6:1274] == colour).sum()), 100)   # body in the track colour
                self.assertEqual(int((synth[4, 6:1274] == 0xf2).sum()), 0)              # no header lines
                mix = VIEW+0x2430
                self.assertEqual({panel.u.mem_read(mix+0x38+k*0x468+o+0x53, 1)[0] for k in range(8) for o in (0xa8, 0x3c8)},
                                 {0xf6})
                panel.select_view(True)
                panel.paint()
                mixed = render.ui(panel.e).copy()
                self.assertEqual(int((mixed[7, 6:1274] == 0xf2).sum()), 1268)          # line above the header (exp14: y 7, the panel cuts y 4)
                self.assertEqual(int((mixed[76, 6:1274] == 0xf2).sum()), 1268)         # line below it
                self.assertNotEqual(int(mixed[40, 6]), 0xf2)                            # open sides
                self.assertNotEqual(int(mixed[40, 1273]), 0xf2)
                self.assertEqual(int((mixed[180:360, 6:1274] == colour).sum()), 0)     # body dimmed
                self.assertEqual({panel.u.mem_read(mix+0x38+k*0x468+o+0x53, 1)[0] for k in range(8) for o in (0xa8, 0x3c8)},
                                 {0xf2})
                panel.paint(False)
                self.assertTrue(np.array_equal(mixed, render.ui(panel.e)))
                panel.select_view(False)
                panel.paint()
                self.assertTrue(np.array_equal(synth, render.ui(panel.e)))

    def test_actual_native_track_property_colours_all_drum_panel_regions(self):
        p = Drums()
        p.e.w(0x30035f40, 100)
        for track in (0, 3, 6):
            p.set_track(track)
            colour = p.e.call(0x08140ebc, track)
            self.assertEqual(p.u.mem_read(0x30024b00+0x131, 1), b"\0")
            p.paint(False)
            pixels = render.ui(p.e)
            # exp13 (drum page D): the curves carry the selected track's colour; texts are white / dim
            self.assertGreater(int((pixels[170:385, 6:1274] == colour).sum()), 300)
            self.assertEqual(int((pixels[0:160, 6:1274] == colour).sum()), 0)
            self.assertGreater(int((pixels[110:140, 10:160] == 0xf2).sum()), 30)
            p.save(CANDIDATE/("screens/daisydrums-track-"+str(track+1)+".png"))

    def test_leaving_drums_restores_native_sample_layout(self):
        native = Panel(b"\\Piano.wav\0")
        rects = [bytes(native.u.mem_read(VIEW+offset+4, 16)) for offset in (0x38, 0x2430, 0x4828)]
        hidden_offsets = tuple(offset+0x30 for offset in
                               (0x7f30, 0x7e60, 0x8000, 0x803c, 0x8078, 0x715c,
                                0x710c, 0x8284, 0x8244, 0x8204, 0x8194, 0x8124))
        hidden = [bytes(native.u.mem_read(VIEW+offset, 1)) for offset in hidden_offsets]
        p = Drums()
        self.assertEqual([bytes(p.u.mem_read(VIEW+offset, 1)) for offset in hidden_offsets],
                         [b"\1"]*12)
        p.select_view(True)
        p.path = b"\\Piano.wav\0"
        p.call("kick_ui_before", VIEW)
        p.call("kick_ui_after", VIEW)
        p.header()
        self.assertEqual([bytes(p.u.mem_read(VIEW+offset+4, 16)) for offset in (0x38, 0x2430, 0x4828)], rects)
        self.assertEqual([bytes(p.u.mem_read(VIEW+offset, 1)) for offset in hidden_offsets],
                         hidden)
        self.assertEqual(p.call("drum_panel", VIEW+0x38, 0), 0)
        self.assertEqual([p.e.r(render.ROOT+0x34+N.HDR(0x74)+i*48+44) for i in (2, 3, 4, 5)],
                         [0, 3, 8, 0x1076])

    def group(self, p):
        return p.e.r(VIEW+0x38+0x2c)

    def focus(self, p):
        group = self.group(p)
        box = struct.unpack("<4i", p.u.mem_read(group+0x208+4, 16))
        return p.e.r(group+0x39c), box

    def bar_rect(self, p, row):
        return struct.unpack("<4i", p.u.mem_read(VIEW+0x38+row*0x23f8+4, 16))

    def test_exp10_up_down_focus_header_or_body(self):
        p = Drums()
        self.assertEqual(self.focus(p)[0], 0)                       # first open: synth
        for index, row in ((1, 1), (1, 1), (8, 0), (8, 0), (1, 1)):
            self.assertEqual(p.call("drum_panel_rows", 0xaf, index), 1)
            self.assertEqual(p.call("drum_panel_rows", 0xb0, index), 1)
            p.call("kick_ui_after", VIEW)
            want = self.bar_rect(p, row)
            if row == 1:
                want = (want[0], want[1]-4, want[2], want[3])          # header lines at y 4 and 76
            self.assertEqual(self.focus(p), (row, want))
        for index in (0, 9, 2):
            self.assertEqual(p.call("drum_panel_rows", 0xaf, index), 0)

    def test_exp10_the_last_row_choice_is_remembered_and_metal_works_alike(self):
        p = Drums()
        for mix in (True, False):
            p.select_view(mix)
            p.path = b"\\Piano.wav\0"
            p.call("kick_ui_before", VIEW)
            p.call("kick_ui_after", VIEW)
            p.path = Drums.engine_path(0)
            p.call("kick_ui_before", VIEW)
            p.call("kick_ui_after", VIEW)
            self.assertEqual(self.focus(p)[0], int(mix))           # reopened on the last choice
        s = Panel()
        self.assertEqual(s.call("drum_panel_rows", 0xaf, 1), 1)
        s.call("kick_ui_after", VIEW)
        self.assertEqual(self.focus(s)[0], 1)
        self.assertEqual(s.call("drum_panel_rows", 0xaf, 8), 1)
        s.call("kick_ui_after", VIEW)
        self.assertEqual(self.focus(s)[0], 0)

    def test_engine_specific_group_headings_render(self):
        headings = {0: ("Body", "Sweep", "Transient"), 1: ("Shells", "Snappy"), 2: ("Body", "Noise"),  # exp13: snare as on the canvas
                    3: ("Body", "Spread"), 4: ("Body", "Sweep", "Drive")}  # Run 16: native-size mixed case
        for engine, words in headings.items():
            with self.subTest(engine=NAMES[engine]):
                p = Drums(engine)
                drawn = []
                def capture(u, address, size, data):
                    drawn.append(p.e.text(u.reg_read(UC_ARM_REG_R0)+0x31))
                hook = p.u.hook_add(UC_HOOK_CODE, capture, begin=0x0817e448, end=0x0817e448)
                p.paint()
                p.u.hook_del(hook)
                for word in words:
                    self.assertIn(word, drawn)
                for word in ("SOUND", "CHARACTER", "Sound", "Character", "BODY"):
                    self.assertNotIn(word, drawn)
                p.save(CANDIDATE/("screens/daisydrums-headings-"+NAMES[engine].lower()+".png"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
