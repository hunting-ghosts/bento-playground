"""Native Mixer widgets, property/audio packets and bounded cached painting.

Project enumeration, global settings and meter publications are controlled
fixture boundaries. Track property edits and the native audio packet writer
execute; these checks do not establish device CPU use or hardware acceptance.
"""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N # 1.6.8 port: version-dependent native offsets
import os
from pathlib import Path
import struct
import numpy as np
import unittest

from unicorn import UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3
from test_tracks import NativeTracks, MODEL, VIEW, POINT, MANAGER, UU, render

MIXER = 0xc1840000
KEYS = (0x134, N.NKEY(0x13f), N.NKEY(0x140), N.NKEY(0x141))
COMP = (0x9c, 0x123, 0x124, 0x125, 0x126, 0x12e, 0x127, 0x130)
TRACK = (0x134, N.NKEY(0x13f), N.NKEY(0x140), N.NKEY(0x141), 0, 0) + ((0x18, 0xa9) if N.BENTO_FW >= 168 else (0, 0))  # R6.4: Mixer > Track overlay; exp23: Metronome and Main on 7 and 8
PROJECT = 0x2a  # native 08133E54 project node: compressor is Project Settings
OUTPUTS = (0x138, 0x137, 0x136, 0x135, 0, 0, 0x18, 0xa9)


class Mixer(NativeTracks):
    def __init__(self):
        self.mix_ready = False
        self.encoder = False
        self.track_writes = None
        super().__init__()
        self.global_values = dict.fromkeys(OUTPUTS + COMP, 0)
        self.global_values.update({0x123: 30, 0x124: 200, 0x125: -18000,
                                   0x126: 4, 0x12e: 1000})
        for i in range(8):
            props = 0x20017000 + i * 0x100
            values = [(0x73, i), (N.NKEY(0x13d), 0), (N.NKEY(0x13e), 0),
                      (0x134, -3000), (N.NKEY(0x13f), 0), (N.NKEY(0x140), 100), (N.NKEY(0x141), 200)]
            self.w(0x20015000 + i * 0x100 + 12, len(values))
            self.u.mem_write(props, b"".join(struct.pack("<IHBB", value & 0xffffffff, key, 1, 0)
                                            for key, value in values))
        self.hooks.append(self.u.hook_add(UC_HOOK_CODE, self.hook,
                                         begin=0x0813393e, end=0x0813393e))
        self.mix_ready = True
        self.call(0x0814ad54, MIXER)
        self.u.mem_write(MODEL + 0x12c, b"\x1f")
        self.u.mem_write(VIEW + 0x30, b"\1")
        self.call(0x0816fb64, MANAGER + 0x470, MIXER)
        self.w(MANAGER + 0x470 + 0x3c, MIXER)
        self.event("pg_mixer_event", 0x78)
        self.u.mem_write(self.bar() + 0x30, b"\0")
        self.tick()
        self.events.clear()

    def strip(self, index):
        return MIXER + 0x34 + index * 0x750

    def bar(self):
        return MIXER + 0x7610 if self.mix_ready else super().bar()

    def hook(self, u, address, size, data):
        if self.mix_ready:
            r = [u.reg_read(reg) for reg in
                 (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)]
            if address == 0x0813393e:
                self.w(r[2], 100 + r[1] if r[1] < 8 else 0)
                self.ret(int(r[1] < 8))
                return
            if address == 0x0813390e:
                h = self.e.r(r[1])
                self.u.mem_write(r[3], N.native_string(f"Track {h - 99}".encode() if 100 <= h < 108 else b""))
                self.ret(1)
                return
            if address == 0x08133614:
                h = self.e.r(r[1])
                if 100 <= h < 108 and r[2] in KEYS + (N.NKEY(0x13d), N.NKEY(0x13e), 0x73):
                    return
                if h == 0xfffffffe and r[2] not in COMP or h == PROJECT and r[2] in COMP:
                    self.w(r[3], self.global_values.get(r[2], 0) & 0xffffffff)
                    self.ret(1)
                    return
            if address == 0x0816fc34 and self.encoder and self.bar() <= r[0] < self.bar() + 0x23f8:
                return
            if address == 0x081403ec and self.e.h(r[1]) == 0xd3 and self.e.r(r[1] + 8) in KEYS and self.track_writes is not None:
                self.track_writes.append(struct.unpack("<5I", u.mem_read(r[1], 20)))  # D3 = the native mixer set event; recorded, then handled natively
            if address == 0x081403ec and self.e.h(r[1]) == 0xcf:
                e = struct.unpack("<5I", u.mem_read(r[1], 20))
                self.events.append(e)
                self.global_values[e[2]] = e[3]
                self.ret()
                return
        return super().hook(u, address, size, data)

    def event(self, function, code, handle=0, key=0, value=0):
        address = POINT + 0x80
        self.u.mem_write(address, struct.pack("<5I", code, handle, key, value & 0xffffffff, 0))
        return self.call(function, MIXER, address)

    def direct(self, function, index, top, ident=0, dx=0):
        self.w(POINT, 84 + 159 * index + dx)
        self.w(POINT + 4, 480 - top)
        self.call(function, MIXER, POINT, ident)

    def get(self, index, key):
        self.w(POINT + 0x60, 100 + index)
        self.call(0x08133614, MODEL, POINT + 0x60, key, POINT + 0x64)
        return struct.unpack("<i", self.u.mem_read(POINT + 0x64, 4))[0]

    def paint(self, full=True):
        self.u.mem_write(render.CTX, struct.pack("<II", 1 if full else 256, render.SURF))
        parent = MANAGER + 0x470
        self.u.mem_write(POINT + 0x200, struct.pack("<4i", 0, 0, 1280, 480))
        self.call(self.e.r(self.e.r(parent) + 4), parent, render.CTX)
        self.call(self.e.r(self.e.r(parent) + 8), parent, render.CTX, POINT + 0x200)

    def tick(self):
        self.u.mem_write(render.CTX, struct.pack("<II", 0, render.SURF))
        self.call("pg_mixer_tick", MIXER, render.CTX)

    def bindings(self):
        return [self.e.h(self.bar() + 0x38 + 0x468 * i + 0x9c) for i in range(8)]


class Tests(unittest.TestCase):
    def test_track_overlay_transition_leaves_no_old_output_glyphs(self):
        # R6.4: Mixer > Track keeps the mixer page; only the header
        # strip changes (the former compressor overlay path).
        p = Mixer()
        p.paint()
        p.event("pg_mixer_receive", 0x1087)
        p.paint(False)
        q = Mixer()
        q.event("pg_mixer_receive", 0x1087)
        q.paint()
        self.assertTrue((p.pixels()[:73] == q.pixels()[:73]).all())
        self.assertTrue((p.pixels()[73:] == q.pixels()[73:]).all())  # mixer page unchanged
        p.labels.clear()
        before = p.pixels().copy()
        p.tick()
        p.paint(False)
        self.assertTrue((p.pixels() == before).all())

    def test_native_header_mute_audio_and_feedback_without_selection(self):
        p = Mixer()
        p.paint()
        p.tap(3, 130)
        self.assertEqual(p.get(3, N.NKEY(0x13d)), 1)
        self.assertEqual(p.packet(0)[4:8], (0xfffffffe, N.NKEY(0x13d), 1, 3))
        self.assertEqual(p.selected, 0)
        self.assertEqual(p.u.mem_read(p.strip(3) + 0x3e0, 1), b"\1")
        p.tick()
        self.assertNotEqual(p.u.mem_read(render.CTX, 2), b"\0\0")
        p.labels.clear()
        p.paint(False)
        self.assertIn(("M", 0), p.labels)
        self.assertFalse(any(s == "MUTED" for s, font in p.labels))

    def test_touch_level_does_not_edit_selects_track_and_keeps_display(self):
        p = Mixer()
        p.direct("pg_mixer_down", 2, 200)
        self.assertEqual(p.get(2, 0x134), -3000)
        p.direct("pg_mixer_move", 2, 200)
        self.assertEqual(p.get(2, 0x134), -3000)
        p.direct("pg_mixer_move", 2, 170)
        self.assertEqual(p.get(2, 0x134), -3000)
        p.direct("pg_mixer_move", 2, 170)
        p.direct("pg_mixer_up", 2, 170)
        self.assertEqual(p.packet(0), (0,) * 9)
        self.assertEqual(p.packet(1), (0,) * 9)
        self.assertEqual(p.selected, 2)

    def test_pan_and_both_sends_use_exact_native_units_and_bounds(self):
        # run 22 (1.6.8 Mixer redesign): the drags follow the new drawing - Delay bar 381..391, Reverb bar 392..402,
        # pan line 403..430; above 381 (rail and value) is Level
        # exp23 (new strip): the right half of the strip, pan slider 216..271, Delay ring ..346, Reverb ring below
        rows = ([(243, N.NKEY(0x13f), 1000), (310, N.NKEY(0x140), 1000), (384, N.NKEY(0x141), 1000)] if N.BENTO_FW >= 168 else
                [(372, N.NKEY(0x13f), 1000), (395, N.NKEY(0x140), 1000), (418, N.NKEY(0x141), 1000)])
        at = 32 if N.BENTO_FW >= 168 else 0
        for top, key, hi in rows:
            p = Mixer()
            start = p.get(1, key)
            p.direct("pg_mixer_down", 1, top, dx=at)
            p.direct("pg_mixer_move", 1, top - 40, dx=at)
            self.assertEqual(p.get(1, key), start)
            p.direct("pg_mixer_move", 1, top, dx=at + 300)
            self.assertEqual(p.get(1, key), hi)
            p.direct("pg_mixer_move", 1, top, dx=at - 300)
            self.assertEqual(p.get(1, key), -1000 if key == N.NKEY(0x13f) else 0)

    def test_drag_cancels_on_project_page_identity_and_multitouch(self):
        for reason in ("project", "page", "id", "track", "multi", "mode", "compressor"):
            p = Mixer()
            p.direct("pg_mixer_down", 1, 372)
            if reason == "project":
                p.w(MODEL, 0x20019000)
            elif reason == "page":
                p.u.mem_write(MODEL + 0x12c, b"\2")
            elif reason == "track":
                p.w(p.strip(1) + 0x34, 102)
            elif reason == "multi":
                p.direct("pg_mixer_down", 2, 210, ident=1)
            elif reason == "mode":
                p.event("pg_mixer_receive", N.NUI(0x109))
            elif reason == "compressor":
                p.event("pg_mixer_receive", 0x1076)
            p.direct("pg_mixer_move", 1, 372, dx=100, ident=1 if reason == "id" else 0)
            self.assertEqual(p.packet(0), (0,) * 9, reason)

    def test_native_modes_and_output_parameter_ownership(self):
        p = Mixer()
        for command, key in [(N.NUI(0x108), 0x134), (N.NUI(0x109), N.NKEY(0x13f)), (N.NUI(0x10a), N.NKEY(0x140)), (N.NUI(0x10b), N.NKEY(0x141))]:
            p.event("pg_mixer_receive", command)
            self.assertEqual(p.e.r(MIXER + 0x75bc), key)
            self.assertEqual(p.bindings(), [key] * 8)
        p.direct("pg_mixer_down", 0, 40)
        self.assertEqual(p.bindings(), list(OUTPUTS))
        self.assertEqual(p.selected, 0)

    def arrow(self, p, index):
        # exp12: the current strip is the native strip flag +3DD (as on the device), set here from the model selection
        for i in range(8):
            p.e.u.mem_write(MIXER + 0x34 + i * 0x750 + 0x3dd, bytes([int(i == p.selected)]))
        for code in (0xaf, 0xb0):
            self.assertEqual(p.call("fx_dispatch", MODEL, code, 0, index), 1)

    def test_run18_up_down_move_the_encoders_between_outputs_and_strips_with_frame_a(self):
        # Run 18 (design/mixer_updown.png, design/native/native_mixer_up.png): Up = encoders on the output row
        # (as a native tap on an output: +75B4 = 1, native rebind), thin frame A (A6) around it; Down = back on the
        # strips in the footer mode. Natively the Mixer view ignores the arrows.
        p = Mixer()
        p.event("pg_mixer_receive", N.NUI(0x10a))
        self.arrow(p, 1)
        self.assertEqual(p.e.r(MIXER + 0x75b4), 1)
        self.assertEqual(p.bindings(), list(OUTPUTS))
        p.tick(); p.paint(False)
        # run 21: thin white lines above (row 5, below the device's cut top rows) and below (72), open sides
        self.assertTrue((p.pixels()[7 if N.BENTO_FW >= 168 else 5, 4:1276] == 0xf2).all()); self.assertTrue((p.pixels()[72, 4:1276] == 0xf2).all())  # exp23: upper line at row 7 (rows above are not visible on the device)
        self.assertNotEqual(int(p.pixels()[40, 4]), 0xf2)
        self.arrow(p, 8)
        self.assertEqual(p.e.r(MIXER + 0x75b4), 0)
        self.assertEqual(p.bindings(), [N.NKEY(0x140)] * 8)
        p.tick(); p.paint(False)
        self.assertFalse((p.pixels()[7 if N.BENTO_FW >= 168 else 5, 4:1276] == 0xf2).all())
        p.direct("pg_mixer_down", 0, 40)  # a tap on the outputs frames them too
        p.tick(); p.paint(False)
        self.assertTrue((p.pixels()[7 if N.BENTO_FW >= 168 else 5, 4:1276] == 0xf2).all())

    def test_run18_left_right_select_the_track_without_wrap(self):
        p = Mixer(); p.events.clear()
        for index, want in ((9, 1), (9, 2), (0, 1), (0, 0), (0, 0)):
            self.arrow(p, index)
            self.assertEqual(p.selected, want)
        p.event("pg_mixer_receive", 0x1087)  # Track overlay: Left/Right still pick the track, Up/Down stay
        self.arrow(p, 9); self.assertEqual(p.selected, 1)
        self.arrow(p, 1); self.assertEqual(p.e.r(MIXER + 0x75b4), 0)
        self.assertEqual(p.bindings(), list(TRACK))

    def test_native_tab_lights_do_not_rearm_header_relayout(self):
        # W7 hardware: Mixer footer stayed black. Native 0x68 lights made the
        # snapshot stale, so every prepare re-armed ROOT+117C and relayout.
        p = Mixer()
        root = 0x30034D48
        p.call(0x08180198, root)
        template = bytes(p.u.mem_read(0x08199008 + 24 * N.HDR_SIZE, N.HDR_SIZE))

        def cycle():
            p.u.mem_write(POINT + 0x400, template)
            p.u.mem_write(root + N.ROOT_LAYOUT, b"\0")
            p.call("device_header_prepare", POINT + 0x400)
            flag = p.u.mem_read(root + N.ROOT_LAYOUT, 1)[0]
            p.call(0x0817FAF8, root, POINT + 0x400)
            return flag, [p.u.mem_read(root + N.ROOT_TABS + i * 0xD0 + 0xAC, 1)[0] for i in (1, 2, 3, 4)]  # exp22: Track tab at 0

        for _ in range(3):
            cycle()
        for tab in (N.NUI(0x108), N.NUI(0x109), N.NUI(0x10A), N.NUI(0x10B)):
            for other in range(N.NUI(0x108), N.NUI(0x10C)):
                p.u.mem_write(POINT + 0x300, struct.pack("<5I", 0x68, 0, other, int(other == tab), 0))
                p.call("header_root_event", root, POINT + 0x300)
            lit = [1 if i == tab - N.NUI(0x108) else 0 for i in range(4)]
            for _ in range(3):
                self.assertEqual(cycle(), (0, lit), hex(tab))

    def test_solo_mute_mode_has_no_strip_buttons_and_keeps_name_mute(self):
        p = Mixer()
        if not p.u.mem_read(MIXER + 0x9a08, 1)[0]:
            p.event("pg_mixer_receive", N.NUI(0x10c))
        p.paint()
        self.assertNotIn("Solo", [name.strip() for name, font in p.labels])
        self.assertNotIn("Mute", [name.strip() for name, font in p.labels])
        self.assertFalse(any("%" in name for name, font in p.labels))
        self.assertNotIn("C", [name.strip() for name, font in p.labels])
        self.assertFalse({"Pan", "Dly", "Rev"} & {name.strip() for name, font in p.labels})
        p.direct("pg_mixer_down", 1, 167, dx=-40)
        p.direct("pg_mixer_up", 1, 167, dx=-40)
        self.assertEqual(p.get(1, N.NKEY(0x13e)), 0)
        self.assertEqual(p.get(1, N.NKEY(0x13d)), 0)
        p.direct("pg_mixer_down", 2, 120)
        p.direct("pg_mixer_up", 2, 120)
        self.assertEqual(p.get(2, N.NKEY(0x13d)), 1)
        self.assertEqual(p.get(2, N.NKEY(0x13e)), 0)

    def test_track_overlay_binds_the_selected_tracks_real_handle(self):
        p = Mixer()
        p.event("pg_mixer_receive", 0x1087)
        self.assertEqual(p.bindings(), list(TRACK))
        self.assertEqual([p.e.r(p.bar() + 0x38 + 0x468 * i + 0x34) for i in range(4)], [100] * 4)
        p.labels.clear()
        p.paint()
        self.assertIn("Pan", [name.strip() for name, font in p.labels])
        p.events.clear(); p.track_writes = []
        p.event("pg_mixer_receive", 0xcf, 100, N.NKEY(0x13f), 25)
        self.assertEqual(p.track_writes, [(0xd3, 100, N.NKEY(0x13f), 25, 0)])  # exp3: the native mixer set event, as the native view sends it
        self.assertEqual(p.events, [])                                         # and no longer the generic CF
        p.event("pg_mixer_receive", N.NUI(0x109))
        self.assertEqual(p.bindings(), [N.NKEY(0x13f)] * 8)

    def test_compressor_footer_removed_without_changing_burger(self):
        p = Mixer()
        root = 0x30034d48
        p.call(0x08180198, root)
        template = 0x08199008 + 24 * N.HDR_SIZE
        out = POINT + 0x400
        p.u.mem_write(out, bytes(p.u.mem_read(template, N.HDR_SIZE)))
        p.call("pg_mixer_toolbar", MODEL, out)
        self.assertEqual([p.e.h(out + N.HDR(0x74) + i * 48 + 44) for i in range(6)],
                         [0x1087, N.NUI(0x108), N.NUI(0x109), N.NUI(0x10a), N.NUI(0x10b), N.NUI(0x10c)])  # exp22: Track first
        self.assertEqual(p.e.h(out + N.HDR(0x194)), p.e.h(template + N.HDR(0x194)))
        p.call("device_header_prepare", out)
        p.call(0x0817faf8, root, out)
        self.assertEqual(p.u.mem_read(root + N.ROOT_SLOTS + 5 * 0xd0 + 0x30, 1), b"\0")
        self.assertEqual([p.u.mem_read(root + N.ROOT_TABS + i * 0xd0 + 0x30, 1)[0] for i in range(6)], [0, 0, 0, 0, 0, 1])  # R6.2: five tabs shown

    def test_footer_root_parented_by_native_set_page_is_painted_and_walked(self):
        # Native setPage (0816E2A0) adds the footer root, popups and overlays
        # as children of the active page; generic page paint reaches them.
        root = 0x30034d48
        footers = []
        for compressor in (False, True):
            p = Mixer()
            if compressor:
                p.event("pg_mixer_receive", 0x1076)
                p.tick()
            p.call(0x08180198, root)
            out = POINT + 0x400
            p.u.mem_write(out, bytes(p.u.mem_read(0x08199008 + 24 * N.HDR_SIZE, N.HDR_SIZE)))
            p.call("pg_mixer_toolbar", MODEL, out)
            p.call("device_header_prepare", out)
            p.call(0x0817faf8, root, out)
            self.assertEqual(p.e.r(root + 0x2c), 0)
            p.call(0x0816fb64, MIXER, root)
            vt = p.e.r(root)
            calls = []
            hooks = [p.u.hook_add(UC_HOOK_CODE, lambda u, a, s, d, k=k: u.reg_read(UC_ARM_REG_R0) == root and calls.append(k),
                                  begin=p.e.r(vt + 4 * k) & ~1, end=p.e.r(vt + 4 * k) & ~1)
                     for k in (1, 2)]
            p.paint()
            self.assertIn(1, calls)
            self.assertIn(2, calls)
            footers.append(p.pixels()[438:480].copy())
            self.assertTrue((footers[-1] != footers[-1][0, 0]).any())
            p.u.mem_write(root + 0x30, b"\1")
            calls.clear()
            p.paint()
            self.assertEqual(calls, [])
            for h in hooks:
                p.u.hook_del(h)

    def test_track_overlay_real_encoder_writes_the_track(self):
        p = Mixer()
        p.event("pg_mixer_receive", 0x1087)
        p.encoder = True
        p.events.clear(); p.track_writes = []
        p.call(0x08171e44, p.bar() + 0x38 + 0x468, 10000)
        # exp3: the write must be the native mixer set event D3 (it reaches the audio engine's mixer strip);
        # the earlier CF only stored the value (display changed, sound did not).
        self.assertTrue(any(e[0] == 0xd3 and e[1] == 100 and e[2] == N.NKEY(0x13f) for e in p.track_writes), p.track_writes)
        self.assertFalse(any(e[0] == 0xcf and e[2] in KEYS for e in p.events))

    def test_mixer_button_on_track_goes_on_to_pan_after_the_native_press_reopened_the_page(self):
        # P168 exp3 (on exp2: MIXER on Track flashed Level and returned to Track).
        # Oracle: the native button handler 08142AFC. For button 5 it navigates to page 1F
        # even from page 1F; that navigation (our hook at its entry runs for real) ends the
        # Track overlay before the release arrives. The release must still go on to Pan.
        from unicorn.arm_const import (UC_ARM_REG_SP, UC_ARM_REG_PC, UC_ARM_REG_R4, UC_ARM_REG_R5,
                                       UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8)
        p = Mixer()
        taps, navs = [], []

        def tap(u, a, n, d):
            taps.append(p.e.h(u.reg_read(UC_ARM_REG_R1) + 8))
            p.ret()

        def navigate(u, a, n, d):  # native body after its prologue push.w {r4-r8,lr}
            sp = u.reg_read(UC_ARM_REG_SP)
            navs.append(u.reg_read(UC_ARM_REG_R1))
            saved = struct.unpack("<6I", u.mem_read(sp, 24))
            for reg, v in zip((UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8), saved):
                u.reg_write(reg, v)
            u.reg_write(UC_ARM_REG_SP, sp + 24)
            u.reg_write(UC_ARM_REG_PC, saved[5] | 1)

        p.u.hook_del(p.hooks[7])  # the fixture's stand-in for native navigation (081420EC): run the real entry
        p.hooks[7] = p.u.hook_add(UC_HOOK_CODE, navigate, begin=0x081420f0, end=0x081420f0)
        p.hooks.append(p.u.hook_add(UC_HOOK_CODE, tap, begin=0x0817fe70, end=0x0817fe70))
        p.call("nav_inst_tabs")  # the tab memory exists, as after any earlier page visit of a session
        p.event("pg_mixer_receive", 0x1087)
        self.assertEqual(p.call("pg_mixer_compressor"), 1)
        p.w(0x3001fe2c, 5000)
        self.assertEqual(p.call("fx_dispatch", MODEL, 0xaf, 0, 5, 0), 0)  # the press stays native
        p.u.mem_write(POINT + 0x80, struct.pack("<5I", 0x73, 0, 5, 0, 0))
        p.call(0x08142afc, MODEL, POINT + 0x80)
        self.assertEqual(navs, [0x1f])
        self.assertEqual(p.call("pg_mixer_compressor"), 0)
        p.w(0x3001fe2c, 5050)
        self.assertEqual(p.call("fx_dispatch", MODEL, 0xb0, 0, 5, 0), 0)  # the release stays with the hold controls
        self.assertEqual(taps, [N.NUI(0x108)])  # exp22: Track is first, MIXER goes on to Level

    def test_exp5_mixer_cycle_is_level_track_pan_delay_reverb_whatever_the_header_timing(self):
        # P168 exp5 (cycling the Mixer views skips Delay). Native parts run for real: the button
        # handler 08142AFC (its navigation entry with our hook), the root footer tap 0817FE70 (it rebuilds
        # and applies the header snapshot first), the Mixer view's receive (through pg_mixer_receive) and
        # the root's tab-light events. The footer record lights are refreshed by native header rebuilds on
        # their own schedule; the cycle must not depend on when they come (failed on exp4 with no rebuild,
        # or with one between the release and the view's tab event). Oracle for "where am I": the native
        # Mixer view's own mode (view+75BC).
        from unicorn.arm_const import (UC_ARM_REG_SP, UC_ARM_REG_PC, UC_ARM_REG_R4, UC_ARM_REG_R5,
                                       UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8)
        root = 0x30034D48
        tabs = (0x1087, N.NUI(0x108), N.NUI(0x109), N.NUI(0x10A), N.NUI(0x10B), N.NUI(0x10C))
        want = [N.NUI(0x109), N.NUI(0x10A), N.NUI(0x10B), 0x1087, N.NUI(0x108), N.NUI(0x109)]  # exp22: Track, Level, Pan, Delay, Reverb
        for timing in ("", "A", "C", "D", "E", "DE", "ACE"):
            p = Mixer(); p.call(0x08180198, root)
            template = bytes(p.u.mem_read(0x08199008 + 24 * N.HDR_SIZE, N.HDR_SIZE))

            def rebuild():
                p.u.mem_write(POINT + 0x400, template); p.u.mem_write(root + N.ROOT_LAYOUT, b"\0")
                p.call("device_header_prepare", POINT + 0x400); p.call(0x0817FAF8, root, POINT + 0x400)
            for _ in range(2):
                rebuild()
            for other in range(N.NUI(0x108), N.NUI(0x10C)):
                p.u.mem_write(POINT + 0x300, struct.pack("<5I", 0x68, 0, other, int(other == N.NUI(0x108)), 0))
                p.call("header_root_event", root, POINT + 0x300)
            rebuild()
            queue, taps = [], []

            def post(u, a, n, d):   # posts of the root and of the view: delivered after the current call
                ev = bytes(u.mem_read(u.reg_read(UC_ARM_REG_R1), 20)); c = ev[0] | ev[1] << 8
                if c in tabs or c == 0x68:
                    queue.append(ev); p.ret(0)

            def drain():
                while queue:
                    ev = queue.pop(0); p.u.mem_write(POINT + 0x500, ev)
                    if ev[0] == 0x68 and ev[1] == 0:
                        p.call("header_root_event", root, POINT + 0x500)
                    else:
                        p.call("pg_mixer_receive", MIXER, POINT + 0x500)

            def navigate(u, a, n, d):  # native body after its prologue push.w {r4-r8,lr}
                sp = u.reg_read(UC_ARM_REG_SP); saved = struct.unpack("<6I", u.mem_read(sp, 24))
                for reg, v in zip((UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8), saved):
                    u.reg_write(reg, v)
                u.reg_write(UC_ARM_REG_SP, sp + 24); u.reg_write(UC_ARM_REG_PC, saved[5] | 1)
            p.u.hook_add(UC_HOOK_CODE, post, begin=0x0816fc34, end=0x0816fc34)
            p.u.hook_del(p.hooks[7]); p.hooks[7] = p.u.hook_add(UC_HOOK_CODE, navigate, begin=0x081420f0, end=0x081420f0)
            p.u.hook_add(UC_HOOK_CODE, lambda u, a, n, d: taps.append(p.e.h(u.reg_read(UC_ARM_REG_R1) + 8)),
                         begin=0x0817fe70, end=0x0817fe70)
            p.call("nav_inst_tabs")
            for step in range(6):
                t = 5000 + step * 1000
                p.w(0x3001fe2c, t); p.call("fx_dispatch", MODEL, 0xaf, 0, 5, 0)
                if "A" in timing:
                    rebuild()
                p.u.mem_write(POINT + 0x80, struct.pack("<5I", 0x73, 0, 5, 0, 0)); p.call(0x08142afc, MODEL, POINT + 0x80)
                drain()
                if "C" in timing:
                    rebuild()
                p.w(0x3001fe2c, t + 50); p.call("fx_dispatch", MODEL, 0xb0, 0, 5, 0)
                if "D" in timing:
                    rebuild()
                drain()
                if "E" in timing:
                    rebuild()
            self.assertEqual(taps, want, (timing, [hex(t) for t in taps]))
            self.assertEqual(p.call("pg_mixer_compressor"), 0)  # exp22: six presses from Level end on Pan (Track was the fourth)

    def test_exp3_track_view_encoder_sends_what_the_native_mixer_view_sends(self):
        # P168 exp3 (old bug: Mixer Track view encoders change the display, not the sound).
        # Oracle: the native Mixer view handler 0814BAEA. For a slot's value event it posts its own
        # event to the model; the Track view must send the model the same event for the same turn.
        p = Mixer(); posted = []

        def post(u, a, n, d):  # native "post to the owner" (0816FC34): what the native view sends on
            posted.append(struct.unpack("<5I", u.mem_read(u.reg_read(UC_ARM_REG_R1), 20)))
        hook = p.u.hook_add(UC_HOOK_CODE, post, begin=0x0816fc34, end=0x0816fc34)
        p.event(0x0814baea, 0xcf, 100, N.NKEY(0x13f), 25)      # native tab: the native handler itself
        p.u.hook_del(hook)
        self.assertEqual(len(posted), 1); native = posted[0]
        self.assertEqual(native[1:], (100, N.NKEY(0x13f), 25, 0)); self.assertNotEqual(native[0] & 0xffff, 0xcf)
        p.event("pg_mixer_receive", 0x1087); p.events.clear(); p.track_writes = []
        p.event("pg_mixer_receive", 0xcf, 100, N.NKEY(0x13f), 25)
        self.assertEqual(p.track_writes, [(native[0] & 0xffff,) + native[1:]]); self.assertEqual(p.events, [])

    def test_exp3_track_view_stays_while_mixer_is_held_down(self):
        # P168 exp3 (Level flashes while MIXER is held on the Track view). The native press
        # navigates to the Mixer page again (native button handler 08142AFC, real navigation entry);
        # with the hold controls holding MIXER (their state: button 5) the Track view must survive it.
        from unicorn.arm_const import (UC_ARM_REG_SP, UC_ARM_REG_PC, UC_ARM_REG_R4, UC_ARM_REG_R5,
                                       UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8)
        p = Mixer(); navs = []

        def navigate(u, a, n, d):  # native body after its prologue push.w {r4-r8,lr}
            sp = u.reg_read(UC_ARM_REG_SP); navs.append(u.reg_read(UC_ARM_REG_R1))
            saved = struct.unpack("<6I", u.mem_read(sp, 24))
            for reg, v in zip((UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8), saved):
                u.reg_write(reg, v)
            u.reg_write(UC_ARM_REG_SP, sp + 24); u.reg_write(UC_ARM_REG_PC, saved[5] | 1)
        p.u.hook_del(p.hooks[7]); p.hooks[7] = p.u.hook_add(UC_HOOK_CODE, navigate, begin=0x081420f0, end=0x081420f0)
        p.call("nav_inst_tabs"); p.event("pg_mixer_receive", 0x1087)
        self.assertEqual(p.call("pg_mixer_compressor"), 1)
        p.w(0x24048cc0, 0x354d5442); p.w(0x24048cc0 + 4, 5)   # hold controls: MIXER is down
        p.u.mem_write(POINT + 0x80, struct.pack("<5I", 0x73, 0, 5, 0, 0)); p.call(0x08142afc, MODEL, POINT + 0x80)
        self.assertEqual(navs, [0x1f]); self.assertEqual(p.call("pg_mixer_compressor"), 1)   # still Track
        p.w(0x24048cc0 + 4, 0)                                 # released; any later navigation ends it as before
        p.call(0x08142afc, MODEL, POINT + 0x80); self.assertEqual(p.call("pg_mixer_compressor"), 0)

    def test_entering_mixer_does_not_enable_solo_mute_or_lose_track_overlay(self):
        p = Mixer()
        if p.u.mem_read(MIXER + 0x9a08, 1)[0]:
            p.event("pg_mixer_receive", N.NUI(0x10c))
        p.event("pg_mixer_receive", 0x1087)
        p.w(0x24048cc0, 0x354d5442)
        p.w(0x24048cc4, 5)
        p.w(0x24048cc0 + 44, 1)
        p.tick()
        self.assertEqual(p.u.mem_read(MIXER + 0x9a08, 1), b"\0")
        self.assertEqual(p.bindings(), list(TRACK))
        p.w(0x24048cc4, 0)
        p.tick()
        self.assertEqual(p.u.mem_read(MIXER + 0x9a08, 1), b"\0")
        self.assertEqual(p.bindings(), list(TRACK))

    def test_manual_solo_mute_switch_survives_mixer_button_release(self):
        p = Mixer()
        if p.u.mem_read(MIXER + 0x9a08, 1)[0]:
            p.event("pg_mixer_receive", N.NUI(0x10c))
        p.w(0x24048cc0, 0x354d5442)
        p.w(0x24048cc4, 5)
        p.tick()
        self.assertEqual(p.u.mem_read(MIXER + 0x9a08, 1), b"\0")
        p.event("pg_mixer_receive", N.NUI(0x10c))
        p.tick()
        self.assertEqual(p.u.mem_read(MIXER + 0x9a08, 1), b"\1")
        p.w(0x24048cc4, 0)
        p.tick()
        self.assertEqual(p.u.mem_read(MIXER + 0x9a08, 1), b"\1")

    def test_output_change_wakes_idle_paint_and_metronome_has_no_fake_meter(self):
        p = Mixer()
        p.paint()
        p.u.mem_write(p.strip(8) + 0x1f5, b"-12.0dB\0")
        p.tick()
        self.assertNotEqual(p.u.mem_read(render.CTX, 2), b"\0\0")
        p.labels.clear()
        p.paint(False)
        self.assertIn(("-12.0dB", 0), p.labels)
        p.fills.clear()
        p.u.mem_write(p.strip(14) + 0x498, struct.pack("<f", -1))
        p.paint(False)
        self.assertEqual(p.fills, [])

    def test_settled_paint_and_quantized_meter_only_update(self):
        p = Mixer()
        p.paint()
        p.fills.clear()
        p.labels.clear()
        p.paint(False)
        self.assertEqual(p.fills, [])
        self.assertEqual(p.labels, [])
        p.meters[0] = (-12, -60)
        p.tick()
        p.paint(False)
        if N.BENTO_FW >= 168:  # run 22: meter and fader are one object; only that object (strip 0's rail block) repaints
            self.assertGreater(len(p.fills), 2)
            for rect, colour in p.fills:
                x, y, w, h = rect; top = 480 - y - h
                self.assertTrue(6 + 24 <= x and x + w <= 6 + 74 and 188 <= top and top + h <= 412, (rect, colour))  # exp23: the fader block
        else:
            self.assertEqual(len(p.fills), 2)
        self.assertEqual(p.labels, [])

    def test_native_stereo_publications_drive_real_meter_samples_not_palette_fields(self):
        p = Mixer()
        p.paint()
        colour = p.call(0x08140ebc, 0)
        self.assertNotEqual(int(p.pixels()[270, 48]), colour)
        p.meters[0] = (-12, -45)
        p.tick()
        self.assertEqual(struct.unpack("<f", p.u.mem_read(p.strip(0) + 0x498, 4))[0], -12)
        self.assertEqual(struct.unpack("<f", p.u.mem_read(p.strip(0) + 0x4e4, 4))[0], -45)
        p.paint(False)
        if N.BENTO_FW >= 168:  # run 22: bars at x+69 / x+81 on the dim rail; -12 dB reaches y 197, -45 dB y 299
            # exp24: columns at x+34 / x+48 (12 px), 192..407, 0 dB at 212: -12 dB reaches y 252, -45 dB y 360
            self.assertEqual(int(p.pixels()[260, 6 + 38]), colour)
            self.assertNotEqual(int(p.pixels()[260, 6 + 53]), colour)
            self.assertEqual(int(p.pixels()[370, 6 + 53]), colour)
            self.assertNotEqual(int(p.pixels()[245, 6 + 38]), colour)
        else:
            self.assertEqual(int(p.pixels()[220, 48]), colour)
            self.assertNotEqual(int(p.pixels()[220, 58]), colour)
            self.assertEqual(int(p.pixels()[310, 58]), colour)

    def run22_strip(self):
        """exp23 strip (approved mockup mix_b3): the value under the name; left of the centre two meter columns
        192..407 (dark above the white handle, a dim tint below it), right of the centre the pan slider and the two send
        rings, the lower ring standing on the fader's foot line. No 0 dB ticks, no send bars, no pan line."""
        p = Mixer()
        p.paint()
        px = p.pixels(); x = 6 + 159 * 2; colour = p.call(0x08140ebc, 2); tint = (colour & 15) | 0x50
        self.assertEqual(int(px[193, x + 35]), 0x22); self.assertEqual(int(px[193, x + 53]), 0x22)       # above the handle
        self.assertEqual(int(px[300, x + 35]), tint); self.assertEqual(int(px[406, x + 53]), tint)       # the setting
        self.assertEqual(int(px[191, x + 35]), 0xf1); self.assertEqual(int(px[408, x + 35]), 0xf1)
        self.assertEqual(int(px[300, x + 46]), 0xf1)                                                      # exp24: 2 px gap between the columns
        # -3.0 dB: handle rows 220..223, exp24 fc-19..fc+19 (x+29..x+67)
        self.assertTrue((px[220:224, x + 29:x + 68] == 0xf2).all()); self.assertNotEqual(int(px[219, x + 35]), 0xf2)
        self.assertIn(("-3.0 dB", 0), p.labels)
        # pan 0: the marker on the centre of a 49 px slider; Delay 100 / 1000 and Reverb 200 / 1000 as arcs of the two rings
        rc = x + 112
        # exp24: marker 6 x 18 at y 240, track 4 px at y 247, rings radius 22 at 315 / 386
        self.assertTrue((px[240:258, rc - 3:rc + 3] == colour).all()); self.assertEqual(int(px[248, rc - 20]), 0x42)
        delay = px[315 - 25:315 + 26, rc - 25:rc + 26]; reverb = px[386 - 25:386 + 26, rc - 25:rc + 26]
        self.assertTrue((delay == 0x42).any()); self.assertTrue((reverb == 0x42).any())
        self.assertGreater(int((delay == colour).sum()), 0); self.assertGreater(int((reverb == colour).sum()), int((delay == colour).sum()))
        self.assertLessEqual(int(np.argwhere(reverb != 0xf1)[:, 0].max()) + 386 - 25, 408)             # the lower ring ends on the foot line
        self.assertFalse((px[410:431, x + 4:x + 153] != 0xf1).any())                                   # nothing below the foot line

    def test_meter_and_fader_rails_are_shortened_evenly_without_moving_readout(self):
        p = Mixer()
        p.paint()
        pixels = p.pixels()
        if N.BENTO_FW >= 168:  # run 22: the 1.6.8 rail is the redesigned one-object strip
            return self.run22_strip()

        # Both endpoints are inset by four pixels; the output text stays at its
        # established baseline and the hit/drag region remains unchanged.
        self.assertEqual(int(pixels[143, 46]), 0xa3)
        self.assertEqual(int(pixels[144, 46]), 0x22)
        self.assertEqual(int(pixels[324, 46]), 0x22)
        self.assertEqual(int(pixels[325, 46]), 0xa3)
        self.assertEqual(int(pixels[143, 97]), 0xa3)
        self.assertEqual(int(pixels[144, 97]), 0xf3)
        self.assertEqual(int(pixels[324, 97]), 0xf3)
        self.assertEqual(int(pixels[325, 97]), 0xa3)
        self.assertIn(("-3.0 dB", 0), p.labels)

    def test_typography_seamless_background_and_no_empty_name(self):
        p = Mixer()
        p.w(p.strip(2) + 0x34, 0)
        p.paint()
        self.assertIn(("Track 1", 1), p.labels)
        self.assertNotIn(("Pan", 0), p.labels)
        self.assertFalse(any(s in ("Empty", "MUTED") for s, f in p.labels))
        if N.BENTO_FW >= 168:  # run 22: selected strip = track-colour lines + faint tint
            colour = p.call(0x08140ebc, 0)
            self.assertEqual(int(p.pixels()[415, 7]), colour); self.assertEqual(int(p.pixels()[415, 164]), colour)
            self.assertEqual(int(p.pixels()[415, 30]), (colour & 15) | 0x20)
        else:
            self.assertEqual(int(p.pixels()[415, 7]), 0xa3)
            self.assertEqual(int(p.pixels()[415, 164]), 0xa3)

    def test_hardware_output_drag_never_changes_volume_or_opens_macros(self):
        p = Mixer()
        p.tick()
        p.finger(0, 40, True)
        p.finger(0, 60, True)
        p.finger(0, 60, False)
        self.assertFalse(any(e[0] == 0xcf and e[2] in OUTPUTS for e in p.events))
        self.assertEqual(p.call("macro_overlay"), 0)
        p.finger(3, 40, True)
        p.finger(3, 40, True, dx=-200)
        p.finger(3, 40, False, dx=-200)
        self.assertEqual(p.call("macro_overlay"), 0)  # W13: swipe overlay removed

    def test_settings_keeps_set_time_second_and_removes_duplicate_compressor(self):
        p = Mixer()
        p.call("perf_dispatch", MODEL, 0xaf, 7)
        p.event("perf_event", 0x1074)
        out = MIXER + 0x93c4
        self.assertEqual(p.call("perf_header", out, 0x08145f22), 1)
        self.assertEqual(p.u.mem_read(out, 1), b"\3")
        self.assertEqual([p.e.h(out + 0x14 + i * 2) for i in range(8)],
                         [0x83, 0xa2, 0xa3, 0xe1, 0x67, 0xa4, 0xa8, 0])
        self.assertEqual([p.e.h(out + 0x24 + i * 2) for i in range(8)],
                         [N.NKEY(0x1d4), N.NKEY(0x1d5), N.NKEY(0x1d6), N.NKEY(0x1d7), N.NKEY(0x1d8), 0, 0, 0])  # exp21: Hour, Minute beside Day
        self.assertEqual([p.e.h(out + 0x34 + i * 2) for i in range(8)],
                         [0x13, 0x14, 0xbc, 0xbd if N.BENTO_FW >= 168 else 0, 0xbe if N.BENTO_FW >= 168 else 0, 0, 0, 0xbb if N.BENTO_FW >= 168 else 0])  # exp26 item 2: Colours (BE)  # exp22: Project row (MIDI In Port, MIDI In Ch, Mixer Opens), CPU Log; exp25 item 8: New Clip (BD)


if __name__ == "__main__":
    unittest.main(verbosity=2)
