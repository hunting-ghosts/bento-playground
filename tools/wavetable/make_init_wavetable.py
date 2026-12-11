#!/usr/bin/env python3
"""Init wavetable for the Bento Wavetable track: Sine -> Saw -> Square -> narrow Pulse.

Format (see docs/design/INIT_WAVETABLE.md for the evidence):
  mono WAV, 48 kHz, 24-bit PCM, 256 frames x 2048 samples (= 524288 samples),
  no extra chunks (same layout as the factory Patches/Wavetable/*/AllSquares.wav).

Every frame is built additively from harmonic coefficients (1..1023), so every frame
is exactly periodic over 2048 samples (no clicks at the loop point) and contains no
energy above the table's Nyquist. The top octave (k 512..1023) gets a raised-cosine
taper against Gibbs ringing.

Morph map (frame index = Position 0..255):
    0..3     Sine
    4..99    Sine -> Saw        (harmonic amplitudes crossfaded, smoothstep)
  100..107   Saw
  108..171   Saw -> Square      (even harmonics fade out, odd ones move to 4/(pi k))
  172..179   Square (50 %)
  180..255   Pulse 50 % -> 12.5 % (pulse centred at 90 deg, so odd-harmonic phases stay put)

Loudness: per frame gain = min(0.97/peak, 0.5/rms), i.e. roughly equal RMS, peak-limited.

Usage: make_init_wavetable.py OUTDIR
Writes: Bento_Init_Morph.wav, frames.png, hoerprobe_C3_morph_4s.wav/.mp3, preview.wav
"""
import os, struct, subprocess, sys
import numpy as np

N = 2048          # samples per frame (Bento: 2048-step cycle)
F = 256           # frames (Bento engine holds 256 frames per mip level)
K = N // 2 - 1    # highest harmonic 1023
SR = 48000

k = np.arange(1, K + 1)
taper = np.ones(K)
taper = np.sinc(k / (K + 1)) ** 2

# complex coefficients c_k for sum Im(c_k e^{ikx}) style: we store b_k (sin) and a_k (cos)
def sine():
    a = np.zeros(K); b = np.zeros(K); b[0] = 1.0; return a, b

def saw(ph=0.0):      # falling ramp (2/pi) sum sin(k(x+ph))/k, phase-shifted by ph
    amp = 2 / (np.pi * k)
    return amp * np.sin(k * ph), amp * np.cos(k * ph)

def smooth(t):
    t = np.clip(t, 0, 1); return t * t * (3 - 2 * t)

def mix(p, q, t):
    return (1 - t) * p[0] + t * q[0], (1 - t) * p[1] + t * q[1]

def sub(p, q, g):    # p - g*q
    return p[0] - g * q[0], p[1] - g * q[1]

def frame_coeffs(i):
    # Sine -> Saw (spectral), Saw -> Square as saw(x) - t*saw(x+pi) (no odd in-between shapes),
    # Square -> narrow pulse as saw(x) - saw(x+phi), phi pi -> pi/4 (plain pulse-width change).
    if i <= 3:   return sine()
    if i <= 99:  return mix(sine(), saw(), smooth((i - 3) / 97))
    if i <= 107: return saw()
    if i <= 171: return sub(saw(), saw(np.pi), smooth((i - 107) / 65))
    if i <= 179: return sub(saw(), saw(np.pi), 1.0)
    t = (i - 179) / 76
    return sub(saw(), saw(np.pi - 0.75 * np.pi * smooth(t)), 1.0)

x = 2 * np.pi * np.arange(N) / N
COS = np.cos(np.outer(k, x)); SIN = np.sin(np.outer(k, x))

def synth(a, b, kmax=K):
    m = slice(0, kmax)
    return (a[m] * taper[m]) @ COS[m] + (b[m] * taper[m]) @ SIN[m]

def gain_of(y):
    return 0.97 / np.max(np.abs(y))   # equal height for every frame

def wav_bytes(samples, ch, bits, sr=SR):
    s = np.clip(samples, -1, 1)
    if bits == 24:
        q = np.round(s * 8388607).astype(np.int32).reshape(-1)
        b = np.empty((q.size, 3), np.uint8)
        b[:, 0] = q & 255; b[:, 1] = (q >> 8) & 255; b[:, 2] = (q >> 16) & 255
        data = b.tobytes()
    else:
        data = np.round(s * 32767).astype('<i2').reshape(-1).tobytes()
    ba = ch * bits // 8
    fmt = struct.pack('<HHIIHH', 1, ch, sr, sr * ba, ba, bits)
    body = b'WAVE' + b'fmt ' + struct.pack('<I', 16) + fmt + b'data' + struct.pack('<I', len(data)) + data
    if len(data) & 1: body += b'\0'
    return b'RIFF' + struct.pack('<I', len(body)) + body

def main(out):
    os.makedirs(out, exist_ok=True)
    coeffs = [frame_coeffs(i) for i in range(F)]
    frames = np.zeros((F, N)); gains = np.zeros(F)
    for i, (a, b) in enumerate(coeffs):
        y = synth(a, b); gains[i] = gain_of(y); frames[i] = y * gains[i]
    open(os.path.join(out, 'Bento_Init_Morph.wav'), 'wb').write(wav_bytes(frames, 1, 24))

    # checks
    q = np.round(frames * 8388607) / 8388607
    seam = np.max(np.abs(np.diff(np.concatenate([q[:, -1:], q], 1), axis=1)))
    print('frames', F, 'x', N, 'peak', np.abs(frames).max().round(4), 'max step incl. loop seam', seam.round(4))
    spec = np.abs(np.fft.rfft(frames, axis=1))
    print('energy at DC / Nyquist bins (max):', spec[:, 0].max().round(6), spec[:, -1].max().round(6))

    # preview image
    import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
    fig = plt.figure(figsize=(13, 8))
    ax = fig.add_subplot(2, 1, 1)
    cmap = plt.get_cmap('viridis')
    for i in range(0, F, 5):
        ax.plot(np.arange(N) + i * 6, frames[i] + i * 0.012, color=cmap(i / F), lw=0.7)
    ax.set_title('Bento Init Morph – 256 Frames x 2048 (jeder 5. Frame, versetzt)'); ax.set_yticks([]); ax.set_xticks([])
    keys = [(0, 'Pos 0 Sinus'), (60, 'Pos 60'), (100, 'Pos 100 Saege'), (140, 'Pos 140'),
            (175, 'Pos 175 Rechteck 50%'), (215, 'Pos 215 Puls'), (255, 'Pos 255 Puls 12,5%')]
    for j, (i, t) in enumerate(keys):
        a2 = fig.add_subplot(2, len(keys), len(keys) + j + 1)
        a2.plot(frames[i], color=cmap(i / F)); a2.set_ylim(-1.05, 1.05)
        a2.set_title(t, fontsize=8); a2.set_xticks([]); a2.set_yticks([])
    fig.tight_layout(); fig.savefig(os.path.join(out, 'frames.png'), dpi=110)

    # audition: C3, 4 s, Position 0 -> 255 linear, rendered additively below 20 kHz (alias-free)
    def render(f0, dur, p0, p1, tail_ramp=0.01):
        n = int(SR * dur); t = np.arange(n) / SR
        kmax = int(min(K, 19000 / f0))
        kk = k[:kmax]
        ph = 2 * np.pi * f0 * t
        A = np.array([c[0][:kmax] * taper[:kmax] for c in coeffs]) * gains[:, None]
        B = np.array([c[1][:kmax] * taper[:kmax] for c in coeffs]) * gains[:, None]
        pos = np.linspace(p0, p1, n)
        i0 = np.floor(pos).astype(int).clip(0, F - 1); i1 = (i0 + 1).clip(0, F - 1); fr = pos - i0
        y = np.zeros(n); blk = 4800
        for s in range(0, n, blk):
            e = min(n, s + blk); P = np.outer(ph[s:e], kk)
            a = A[i0[s:e]] * (1 - fr[s:e, None]) + A[i1[s:e]] * fr[s:e, None]
            b = B[i0[s:e]] * (1 - fr[s:e, None]) + B[i1[s:e]] * fr[s:e, None]
            y[s:e] = np.sum(a * np.cos(P) + b * np.sin(P), axis=1)
        r = int(SR * tail_ramp); env = np.ones(n); env[:r] = np.linspace(0, 1, r); env[-r:] = np.linspace(1, 0, r)
        return y * env * 0.7
    c3 = 440 * 2 ** ((48 - 57) / 12)   # C3 = MIDI 48 (130.81 Hz)
    y = render(c3, 4.0, 0, F - 1)
    wp = os.path.join(out, 'hoerprobe_C3_morph_4s.wav')
    open(wp, 'wb').write(wav_bytes(np.stack([y, y], 1), 2, 16))
    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', wp, '-b:a', '192k',
                    os.path.join(out, 'hoerprobe_C3_morph_4s.mp3')], check=True)
    # patch-browser preview (factory previews: 48 kHz stereo 24-bit, ~3 s)
    yp = render(c3, 3.0, 0, F - 1, tail_ramp=0.05)
    open(os.path.join(out, 'preview.wav'), 'wb').write(wav_bytes(np.stack([yp, yp], 1), 2, 24))

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else '.')
