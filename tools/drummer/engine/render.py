#!/usr/bin/env python3
"""Render Drummer engine output to WAV (offline listening, no firmware).

Builds dump.c + drummer.c with the host compiler, runs the real engine and
renders its hits (pad, step, tick offset in 1/960 step, velocity). With
--kit DIR (a Bento one-shot kit folder, 16 WAVs in pad order) the samples are
played per pad and the pad map comes from drummer_kit_roles(); without it
every role gets a simple synthesized drum sound.

  python3 render.py STYLE.bdg OUT.wav [--bpm 100] [--fills FUNK.bdg] [--kit DIR]
                    [key=value ...]          (keys as in dump.c: groove=3 fill=80 ...)
"""
import argparse, os, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile

SR = 44100
HERE = os.path.dirname(os.path.abspath(__file__))


def build():
    exe = os.path.join(tempfile.gettempdir(), 'drummer_dump')
    src = [os.path.join(HERE, 'dump.c'), os.path.join(HERE, 'drummer.c')]
    if not os.path.exists(exe) or any(os.path.getmtime(s) > os.path.getmtime(exe) for s in src + [os.path.join(HERE, 'drummer.h')]):
        subprocess.check_call(['cc', '-std=c99', '-O2', '-o', exe] + src)
    return exe


def run(exe, bdg, args):
    out = subprocess.check_output([exe, bdg] + args, text=True)
    hits, info = [], []
    for line in out.splitlines():
        if line.startswith('#'):
            info.append(line[2:]); continue
        b, pad, role, step, tick, vel, flags = map(int, line.split())
        hits.append((b, pad, role, step, tick, vel, flags))
    return hits, info


# ---- synthesized kit (used when no real kit samples are given) -------------
def env(n, decay):
    return np.exp(-np.arange(n) / (decay * SR))


def noise(n, seed):
    return np.random.default_rng(seed).standard_normal(n)


def hp(x, a=0.95):
    y = np.zeros_like(x); prev = 0.0; px = 0.0
    for i, v in enumerate(x):
        prev = a * (prev + v - px); px = v; y[i] = prev
    return y


def synth_kit():
    t = lambda d: np.arange(int(d * SR)) / SR
    k = {}
    tt = t(0.45); f = 50 + 110 * np.exp(-tt * 35)
    k[0] = np.sin(2 * np.pi * np.cumsum(f) / SR) * env(len(tt), 0.16)                      # kick
    tt = t(0.3); k[1] = 0.5 * np.sin(2 * np.pi * 190 * tt) * env(len(tt), 0.05) + 0.6 * hp(noise(len(tt), 1), 0.7) * env(len(tt), 0.07)
    tt = t(0.08); k[2] = (np.sin(2 * np.pi * 1700 * tt) + 0.5 * hp(noise(len(tt), 2))) * env(len(tt), 0.012)  # rim
    tt = t(0.08); k[3] = 0.5 * hp(noise(len(tt), 3), 0.5) * env(len(tt), 0.018)              # closed hat
    tt = t(0.5); k[4] = 0.45 * hp(noise(len(tt), 4), 0.5) * env(len(tt), 0.16)               # open hat
    for r, base in ((5, 90), (6, 130), (7, 175)):                                            # toms
        tt = t(0.5); f = base * (1 + 0.5 * np.exp(-tt * 20))
        k[r] = 0.8 * np.sin(2 * np.pi * np.cumsum(f) / SR) * env(len(tt), 0.18)
    tt = t(1.8); k[8] = 0.35 * hp(noise(len(tt), 8), 0.6) * env(len(tt), 0.55)               # crash
    tt = t(1.2); k[9] = (0.12 * hp(noise(len(tt), 9), 0.4) + 0.08 * np.sin(2 * np.pi * 3100 * tt)) * env(len(tt), 0.4)  # ride
    tt = t(0.15); k[10] = 0.5 * hp(noise(len(tt), 10), 0.8) * env(len(tt), 0.03)             # perc
    return {r: v.astype(np.float32) for r, v in k.items()}


def load_kit(d):
    files = sorted(f for f in os.listdir(d) if f.lower().endswith('.wav'))[:16]
    pads = {}
    for i, f in enumerate(files):
        sr, x = wavfile.read(os.path.join(d, f))
        x = x.astype(np.float32)
        if x.ndim > 1: x = x.mean(1)
        x /= max(1.0, float(np.abs(x).max()))
        if sr != SR:
            x = np.interp(np.arange(0, len(x), sr / SR), np.arange(len(x)), x).astype(np.float32)
        pads[i] = x[: SR * 3]
    return [os.path.splitext(f)[0] for f in files], pads


def render(hits, bars, bpm, sounds, by_pad, path):
    step = 60.0 / bpm / 4
    out = np.zeros(int((bars * 16 * step + 3) * SR), np.float32)
    for b, pad, role, s, tick, vel, flags in hits:
        x = sounds.get(pad if by_pad else role)
        if x is None: continue
        t0 = int(((b * 16 + s + tick / 960.0) * step + 0.05) * SR)
        if t0 < 0: t0 = 0
        g = (vel / 127.0) ** 1.6
        n = min(len(x), len(out) - t0)
        out[t0:t0 + n] += g * x[:n]
    out /= max(1.0, float(np.abs(out).max()) / 0.9)
    wavfile.write(path, SR, (out * 32767).astype(np.int16))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('bdg'); ap.add_argument('out')
    ap.add_argument('--bpm', type=float, default=0)
    ap.add_argument('--fills'); ap.add_argument('--kit')
    ap.add_argument('kv', nargs='*')
    a = ap.parse_args()
    exe = build()
    args = list(a.kv)
    if a.fills: args.append('fills=' + a.fills)
    if a.kit:
        names, sounds = load_kit(a.kit)
        args.append('kit=' + ','.join(names)); by_pad = True
    else:
        sounds, by_pad = synth_kit(), False
    hits, info = run(exe, a.bdg, args)
    bars = int(dict(kv.split('=') for kv in a.kv).get('bars', 16))
    bpm = a.bpm or float(info[0].split(' bpm ')[1].split()[0])
    render(hits, bars, bpm, sounds, by_pad, a.out)
    print('%s: %s, %d bars at %g BPM, %d hits%s' % (a.out, info[0], bars, bpm, len(hits),
                                                  '' if a.kit else ' (synthesized drums)'))


if __name__ == '__main__':
    main()
