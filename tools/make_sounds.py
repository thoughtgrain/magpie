#!/usr/bin/env python3
"""Make the sounds that come on the card: firmware/card/samples, wavetables and tunings.

Everything here is worked out from arithmetic. Nothing is recorded or taken from a record, so all of it
can be used for anything. Usage: python3 tools/make_sounds.py   (needs numpy)

    LOOPS   drum loops, two bars each, the tempo in the name. A drummer's kit made from decaying tones
            and filtered noise, played a little loose, through a small room and a bit of tape.
    BLIPS   the noises a rack of modules makes: struck filters, one oscillator bending another, zaps.
"""
import wave
from pathlib import Path

import numpy as np

SR = 44100
OUT = Path(__file__).resolve().parent.parent / "firmware" / "card"
rng = np.random.default_rng(1969)


def t_(s):
    return np.arange(int(s * SR)) / SR


def noise(n):
    return rng.uniform(-1, 1, n)


def band(x, lo=0.0, hi=SR / 2, slope=2):
    """Filter by shaping the spectrum: soft edges, no ringing to speak of."""
    n = len(x)
    f = np.fft.rfftfreq(2 * n, 1 / SR) + 1e-6
    g = 1 / (1 + (lo / f) ** (2 * slope)) if lo > 0 else 1.0
    return np.fft.irfft(np.fft.rfft(x, 2 * n) * g / (1 + (f / hi) ** (2 * slope)), 2 * n)[:n]


def write(path, x, peak=0.89):
    x = np.atleast_2d(x)
    x = x / max(1e-9, np.abs(x).max()) * peak
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.round(x.T * 32767 + rng.uniform(-0.5, 0.5, x.T.shape)).clip(-32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(x.shape[0]); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())


# ------------------------------------------------------------------ a drummer's kit

def kick(tune=52, length=0.32, click=0.5, body=1.0):
    t = t_(length * 2.2)
    sweep = tune * (1 + 1.9 * np.exp(-t / 0.018) + 0.25 * np.exp(-t / 0.07))
    x = body * np.sin(2 * np.pi * np.cumsum(sweep) / SR) * np.exp(-t / (length * 0.45))
    x += 0.35 * np.sin(2 * np.pi * np.cumsum(sweep * 1.52) / SR) * np.exp(-t / (length * 0.16))
    return x + click * band(noise(len(t)), 900, 4200) * np.exp(-t / 0.004)


def snare(tune=186, wires=0.8, length=0.2, ring=0.35):
    t = t_(length * 3)
    head = sum(a * np.sin(2 * np.pi * tune * r * t * (1 + 0.05 * np.exp(-t / 0.01)) + p) * np.exp(-t / (d * length))
               for r, a, d, p in ((1, 0.9, 0.5, 0), (1.59, 0.55, 0.38, 1), (2.14, 0.3, 0.3, 2), (2.65, ring * 0.5, 0.7, 0.5), (3.6, ring * 0.25, 0.5, 0.2)))
    buzz = band(noise(len(t)), 1500, 9000) * (np.exp(-t / (0.32 * length)) + 0.25 * np.exp(-t / (0.9 * length)))
    return head * 0.7 + wires * 1.5 * buzz * np.clip(t / 0.0015, 0, 1) + 0.6 * band(noise(len(t)), 2500, 7000) * np.exp(-t / 0.003)


def metal(freqs, length, lo, hi, hiss=0.5):
    t = t_(length * 3)
    x = sum(np.sign(np.sin(2 * np.pi * f * t + rng.uniform(0, 6))) for f in freqs) / len(freqs)
    return band(x + hiss * noise(len(t)), lo, hi) * np.exp(-t / (length * 0.6))


HAT = (2210, 3150, 3987, 4720, 5641, 6523, 7310)
RIDE = (1130, 1587, 2093, 2511, 3376, 4180, 5230, 6120)


def hat(length=0.04):
    return metal(HAT, length, 6200, 14500) * 1.6


def ride(length=0.55):
    t = t_(length * 3)
    ping = sum(np.sin(2 * np.pi * f * t) * np.exp(-t / d) for f, d in ((2950, 0.05), (3790, 0.035), (5120, 0.03)))
    return metal(RIDE, length, 3200, 12000, 0.7) + 0.16 * ping


def rim():
    t = t_(0.09)
    return (np.sin(2 * np.pi * 1720 * t) + 0.7 * np.sin(2 * np.pi * 2630 * t) + 0.5 * np.sin(2 * np.pi * 480 * t)) * np.exp(-t / 0.011)


def conga(f, length=0.22, slap=0.2):
    t = t_(length * 3)
    s = f * (1 + 0.12 * np.exp(-t / 0.012))
    x = np.sin(2 * np.pi * np.cumsum(s) / SR) + 0.35 * np.sin(2 * np.pi * np.cumsum(s * 1.98) / SR) * np.exp(-t / 0.03)
    return x * np.exp(-t / (length * 0.5)) + slap * band(noise(len(t)), 1200, 5200) * np.exp(-t / 0.008)


def shaker(length=0.055):
    t = t_(length * 3)
    return band(noise(len(t)), 5200, 11000) * np.minimum(t / (length * 0.35), 1) * np.exp(-np.maximum(0, t - length * 0.35) / (length * 0.3))


def cowbell():
    t = t_(0.35)
    return band(np.sign(np.sin(2 * np.pi * 562 * t)) + np.sign(np.sin(2 * np.pi * 845 * t)), 500, 5000) * (np.exp(-t / 0.02) + 0.3 * np.exp(-t / 0.09))


def clap():
    t = t_(0.35)
    env = sum(np.where(t >= d, np.exp(-(t - d) / 0.006), 0) for d in (0, 0.011, 0.021)) + np.where(t >= 0.03, np.exp(-(t - 0.03) / 0.06), 0)
    return band(noise(len(t)), 750, 3800) * env


def play(bpm, parts, swing=0.5, loose=0.004, room=0.12, drive=1.6, top=12000, bars=2):
    """PARTS: how to make the sound, its level, and 16 letters a bar. X hard, x normal, o soft, . a ghost, - nothing.
    The end runs over into the start, so it loops without a seam."""
    n = int(round(bars * 4 * 60 / bpm * SR))
    out = np.zeros(n)
    six = 60 / bpm / 4
    for make, level, text in parts:
        steps = text.replace(" ", "")
        assert len(steps) == bars * 16, (len(steps), text)
        for i, c in enumerate(steps):
            if c == "-":
                continue
            v = {"X": 1.0, "x": 0.78, "o": 0.48, ".": 0.2}[c] * rng.uniform(0.92, 1.06)
            at = i * six + (six * 2 * (swing - 0.5) if i % 2 else 0) + rng.normal(0, loose)
            hit = make() * level * v
            hit = band(hit, 0, 2500 + 15000 * v) if v < 0.6 else hit  # a soft hit is duller, not only quieter
            idx = (int(at * SR) + np.arange(len(hit))) % n
            np.add.at(out, idx, hit)
    if room:  # a small room: noise that dies away, wrapped round with the loop
        t = t_(0.5)
        ir = band(noise(len(t)), 220, 6500) * np.exp(-t / 0.075) * np.clip(t / 0.004, 0, 1)
        out = out + room * np.fft.irfft(np.fft.rfft(out) * np.fft.rfft(ir / np.sqrt((ir ** 2).sum()), n), n)
    out = np.tanh(out * drive / np.abs(out).max() * 1.1) + 0.03 * np.tanh(out * drive) ** 2
    f = np.fft.rfftfreq(n, 1 / SR) + 1e-6
    return np.fft.irfft(np.fft.rfft(out) / (1 + (30 / f) ** 4) / (1 + (f / top) ** 4), n)


def loops():
    K, S, H = kick, snare, hat
    oh = lambda: hat(0.26)
    d = OUT / "samples" / "LOOPS"
    write(d / "FUNK 98.wav", play(98, [
        (lambda: K(58, 0.24, 0.7), 1.0, "X-----x---x--o-- X--o----x-x-----"),
        (lambda: S(204, 0.8, 0.17), 0.85, "----X--.-.--X--. .---X--.-.-.X---"),
        (H, 0.34, "x-o-x-o-x-o-x-o- x-o-x-o-x-o-x---"), (oh, 0.3, "---------------- --------------o-")], 0.54))
    write(d / "FUNK 112.wav", play(112, [
        (lambda: K(61, 0.2, 0.8), 1.0, "X-x-------o--x-- X-x----o--x-----"),
        (lambda: S(222, 0.9, 0.14), 0.8, "----X--o-o--X-.- ----X--o-.-oX-o-"),
        (lambda: ride(0.3), 0.24, "x-x-x-x-x-x-x-x- x-x-x-x-x-x-x-x-")], 0.52, room=0.16))
    write(d / "BREAK 136.wav", play(136, [
        (lambda: K(63, 0.2, 0.8), 1.0, "X--x------x----- X-----x---xx----"),
        (lambda: S(231, 0.95, 0.16, 0.5), 0.9, "----X--o-o--X-.o -.--X--o.o-oX--o"),
        (lambda: ride(0.35), 0.26, "x-o-x-o-x-o-x-o- x-o-x-o-x-o-x-o-")], 0.53, 0.005, 0.22, 2.3, 10000))
    write(d / "BREAK 160.wav", play(160, [
        (lambda: K(66, 0.17, 0.9), 1.0, "X-x-------x--x-- X-x-------x-----"),
        (lambda: S(246, 1.0, 0.13, 0.5), 0.9, "----X--.-X--X-.. ----X-.o-X-.X-X-"),
        (H, 0.34, "x-x-x-x-x-x-x-x- x-x-x-x-x-x-x-x-")], 0.52, 0.004, 0.18, 2.6))
    write(d / "DUSTY 86.wav", play(86, [
        (lambda: K(50, 0.3, 0.35), 1.0, "X------x--x----- X--x------x---o-"),
        (lambda: S(172, 0.7, 0.2, 0.2), 0.95, "----X-------X--. ----X--.----X---"),
        (H, 0.3, "x-x-x-x-x-xox-x- x-x-x-xox-x-x-x-")], 0.6, 0.007, 0.1, 2.8, 6500))
    write(d / "LAZY 74.wav", play(74, [
        (lambda: K(48, 0.36, 0.3), 1.0, "X-----o---x----- X-o-------x--o--"),
        (lambda: S(165, 0.6, 0.22, 0.2), 0.9, "----X------.X--- ----X--.----X-.-"),
        (H, 0.26, "x-o-x-o-x-o-x-o- x-o-x-oxx-o-x-o-"), (lambda: shaker(0.06), 0.22, "-o-o-o-o-o-o-o-o -o-o-o-o-o-o-o-o")], 0.63, 0.008, 0.14, 2.2, 7500))
    write(d / "ROCK 120.wav", play(120, [
        (lambda: K(56, 0.27, 0.9), 1.0, "X-------x-x----- X-------x-x--x--"),
        (lambda: S(190, 1.0, 0.25), 0.95, "----X-------X--- ----X-------X-xx"),
        (lambda: hat(0.06), 0.36, "X-o-x-o-X-o-x-o- X-o-x-o-X-o-----")], 0.5, 0.003, 0.3, 1.8))
    write(d / "DISCO 118.wav", play(118, [
        (lambda: K(57, 0.2, 0.7), 1.0, "X---X---X---X--- X---X---X---X---"),
        (lambda: S(212, 0.9, 0.15), 0.75, "----X-------X--- ----X-------X--."),
        (H, 0.28, "x-.-x-.-x-.-x-.- x-.-x-.-x-.-x-.-"), (oh, 0.32, "--x---x---x---x- --x---x---x---x-")], 0.51, 0.002, 0.1))
    write(d / "HOUSE 124.wav", play(124, [
        (lambda: K(49, 0.3, 0.6), 1.0, "X---X---X---X--- X---X---X---X---"), (clap, 0.6, "----x-------x--- ----x-------x---"),
        (oh, 0.27, "--x---x---x---x- --x---x---x---x-"), (lambda: shaker(0.05), 0.26, "xo.oxo.oxo.oxo.o xo.oxo.oxo.oxo.o"),
        (rim, 0.22, "---o--o----o---- ---o--o----o-o--")], 0.56, 0.001, 0.08, 1.7))
    write(d / "LATIN 104.wav", play(104, [
        (lambda: K(55, 0.22, 0.4), 0.8, "X-----x-X-----x- X-----x-X-----x-"), (rim, 0.4, "x--x--x---x-x--- x--x--x---x-x---"),
        (lambda: conga(196), 0.45, "--------------xx --------------xx"), (lambda: conga(262, 0.13, 0.6), 0.45, "----x-------x--- ----x-------x---"),
        (lambda: conga(262, 0.09, 0.1), 0.3, "xoo--oooxoo--o-- xoo--oooxoo--o--"), (lambda: shaker(0.06), 0.24, "xoxoxoxoxoxoxoxo xoxoxoxoxoxoxoxo")], 0.51, 0.004, 0.12, 1.2))
    write(d / "GO-GO 100.wav", play(100, [
        (lambda: K(54, 0.24, 0.6), 1.0, "X--x--x---x--x-- X--x--x---x-----"), (lambda: S(200, 0.85, 0.17), 0.85, "----X--.----X--. ----X--.-.--X-o-"),
        (cowbell, 0.2, "x---x-x---x-x--- x---x-x---x-x---"), (H, 0.28, "x-xox-xox-xox-xo x-xox-xox-xox-xo"),
        (lambda: conga(180), 0.35, "--x---xx--x---xx --x---xx--x---x-")], 0.6))
    write(d / "BRUSHES 132.wav", play(132, [
        (lambda: K(52, 0.25, 0.1), 0.5, "x-----------x--- x-------------o-"), (lambda: band(noise(9000), 900, 7000) * np.hanning(9000), 0.4, "x---o---x---o--- x---o---x---o---"),
        (lambda: ride(0.7), 0.3, "x---x--ox---x--o x---x--ox---x--o"), (lambda: hat(0.03), 0.3, "----x-------x--- ----x-------x---")], 0.66, 0.005, 0.2, 1.1))


# ------------------------------------------------------------------ a rack of modules

def ping(f, ring, bright=0.0, bend=0.0):  # a filter close to howling, hit with one click
    t = t_(min(3.0, ring * 6))
    x = np.sin(2 * np.pi * np.cumsum(f * (1 + bend * np.exp(-t / 0.03))) / SR) * np.exp(-t / ring)
    return x + bright * np.sin(2 * np.pi * f * 2.76 * t) * np.exp(-t / (ring * 0.35))


def gate_pluck(f, length, ratio=1.0, index=2.0):  # FM through a gate that closes the way a lamp fades: the top goes first
    t = t_(length * 5)
    lamp = np.exp(-t / length)
    return np.sin(2 * np.pi * f * t + index * lamp ** 2 * np.sin(2 * np.pi * f * ratio * t)) * lamp * np.clip(t / 0.001, 0, 1)


def folded(f, length, folds):
    t = t_(length * 4)
    env = np.exp(-t / length)
    return np.sin((0.4 + folds * env) * np.sin(2 * np.pi * f * t) * np.pi / 2 * 1.4) * env


def echo(x, time, back=0.45, times=6):
    n = int(time * SR)
    out = np.zeros(len(x) + n * times)
    y = x.copy()
    for k in range(times + 1):
        out[k * n:k * n + len(x)] += y * back ** k
        y = band(y, 150, 6000)
    return out


def sequence(notes, step, voice, tail=0.6):
    n = int(len(notes) * step * SR)
    out = np.zeros(n + int(tail * SR))
    for i, f in enumerate(notes):
        if f:
            y = voice(f)[: len(out) - int(i * step * SR)]
            out[int(i * step * SR):int(i * step * SR) + len(y)] += y
    out = out[: n + int(tail * SR)]
    return out * np.minimum(1, np.arange(len(out))[::-1] / (0.05 * SR))


def blips():
    d = OUT / "samples" / "BLIPS"
    t = t_(1.2)
    sh = lambda n, lo, hi: lo * (hi / lo) ** rng.uniform(0, 1, n)
    scale = [220 * 2 ** (k / 12) for k in (0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24)]
    one = {
        "PING LOW": ping(131, 0.22, 0.1), "PING MID": ping(523, 0.16, 0.15), "PING HIGH": ping(2093, 0.09, 0.1), "PING GLASS": ping(1568, 0.5, 0.5),
        "PING DROP": ping(196, 0.25, 0, 2.5), "WATER DROP": ping(880, 0.05, 0, -0.55), "PLUCK WOOD": gate_pluck(262, 0.07, 1.41, 2.5), "PLUCK BELL": gate_pluck(262, 0.3, 3.5, 2.2),
        "PLUCK BONGO": gate_pluck(131, 0.11, 0.5, 1.5), "PLUCK BUZZ": gate_pluck(131, 0.2, 1.0, 7), "FOLD LOW": folded(65.4, 0.35, 5), "FOLD MID": folded(262, 0.25, 4),
        "FOLD TICK": folded(1047, 0.03, 3), "ZAP DOWN": np.sin(2 * np.pi * np.cumsum(60 + 5200 * np.exp(-t / 0.045)) / SR) * np.exp(-t / 0.12),
        "ZAP UP": np.sin(2 * np.pi * np.cumsum(120 + 3800 * np.minimum(1, t / 0.16) ** 3) / SR) * np.where(t < 0.16, 1, np.exp(-(t - 0.16) / 0.012)),
        "ZAP DOUBLE": np.sin(2 * np.pi * np.cumsum(90 + 3000 * np.exp(-(t % 0.11) / 0.02)) / SR) * np.exp(-t / 0.1),
        "RING METAL": np.sin(2 * np.pi * 611 * t) * np.sin(2 * np.pi * 947 * t) * np.exp(-t / 0.22), "RING CLANG": np.sin(2 * np.pi * 233 * t) * np.sign(np.sin(2 * np.pi * 1009 * t)) * np.exp(-t / 0.16),
        "NOISE TICK": band(noise(4000), 3000, 9000) * np.exp(-np.arange(4000) / 260), "NOISE PUFF": band(noise(16000), 300, 1400) * np.exp(-np.arange(16000) / 2600) * np.minimum(1, np.arange(16000) / 500),
        "CHIRP": np.sin(2 * np.pi * np.cumsum(1400 + 900 * np.sin(2 * np.pi * 38 * t)) / SR) * np.exp(-t / 0.09),
        "BUBBLES": sum(np.roll(np.pad(ping(f, 0.03, 0, -0.4), (0, SR - len(ping(f, 0.03, 0, -0.4)))), int(a * SR)) for f, a in zip(sh(14, 400, 2400), np.sort(rng.uniform(0, 0.75, 14)))),
        "PING ECHO": echo(ping(659, 0.05, 0.2), 0.1875), "PLUCK ECHO": echo(gate_pluck(196, 0.08, 1.41, 3), 0.25),
        "RANDOM NOTES": sequence(sh(16, 200, 2400), 0.09, lambda f: ping(f, 0.05, 0.2)), "TALKING": sequence(sh(20, 250, 1500), 0.06, lambda f: gate_pluck(f, 0.05, 2, 3)),
    }
    for name, x in one.items():
        n = len(x)
        write(d / f"{name}.wav", x * np.minimum(1, np.arange(n)[::-1] / 220))
    # two bars each, at 120, to loop or slice
    six = 0.125
    for name, voice, seed in (("BLIP LOOP 120 A", lambda f: ping(f * 2, 0.07, 0.2), 4), ("BLIP LOOP 120 B", lambda f: gate_pluck(f, 0.09, 1.41, 2.4), 9), ("BLIP LOOP 120 C", lambda f: folded(f / 2, 0.12, 4), 12)):
        r = np.random.default_rng(seed)
        bar = [scale[r.integers(0, len(scale))] if r.random() < 0.62 else 0 for _ in range(16)]
        notes = bar + [n if r.random() < 0.8 else scale[r.integers(0, len(scale))] for n in bar]
        x = sequence(notes, six, voice, 1.0)
        n = int(32 * six * SR)
        y = x[:n].copy(); y[: len(x) - n] += x[n:]
        write(d / f"{name}.wav", y)


# ------------------------------------------------------------------ wavetables: 64 single waves of 2048, end to end

def table(name, wave_at):
    frames = []
    for k in range(64):
        x = wave_at(k / 63)
        x = x - x.mean()
        spec = np.fft.rfft(x)
        spec[700:] = 0
        x = np.fft.irfft(spec, 2048)
        frames.append(x / max(1e-9, np.abs(x).max()))
    write(OUT / "wavetables" / f"{name}.wav", np.concatenate(frames), 0.98)


def tables():
    p = np.arange(2048) / 2048
    s = lambda k, ph=0.0: np.sin(2 * np.pi * (k * p + ph))
    harm = lambda amps: sum(a * s(k + 1) for k, a in enumerate(amps) if abs(a) > 1e-5)
    table("SINE TO SAW", lambda m: harm([(1 / k) * np.exp(-(k - 1) * 6 * (1 - m) ** 3) for k in range(1, 300)]))
    table("SINE TO SQUARE", lambda m: harm([(k % 2) / k * np.exp(-(k - 1) * 6 * (1 - m) ** 3) for k in range(1, 300)]))
    table("FOLDER", lambda m: np.sin(np.pi / 2 * (0.6 + 7 * m) * s(1)) + 0.15 * s(1))
    table("FM ONE", lambda m: np.sin(2 * np.pi * p + 5 * m * s(1)))
    table("FM THREE", lambda m: np.sin(2 * np.pi * p + 4 * m * s(3)))
    table("SYNC", lambda m: (2 * ((p * (1 + 5 * m)) % 1) - 1) * np.minimum(1, (1 - p) * 12))
    def talk(m):  # a buzz through the three resonances of a mouth going OO, OH, AH, EH, EE
        v = np.array([[320, 800, 2300], [500, 900, 2500], [760, 1250, 2600], [570, 1850, 2500], [290, 2300, 3000]], float)
        at = m * 4; i = min(3, int(at)); f = v[i] + (v[i + 1] - v[i]) * (at - i)
        return harm([sum(g / (1 + ((k * 110 - c) / w) ** 2) for c, g, w in zip(f, (1, 0.6, 0.3), (60, 80, 120))) + 0.05 / k for k in range(1, 60)])
    table("TALKING", talk)
    def bars(m):  # nine organ bars pulled out one after another
        on = np.clip(m * 9 - np.arange(9), 0, 1); on[0] = 1
        return sum(a * s(h) for a, h in zip(on, (1, 3, 2, 4, 6, 8, 10, 12, 16)))
    table("ORGAN BARS", bars)
    r = np.random.default_rng(7)
    keys = r.uniform(-1, 1, (5, 40)) / np.arange(1, 41) ** 0.8
    def drift(m):
        at = m * 4; i = min(3, int(at)); w = at - i; w = w * w * (3 - 2 * w)
        return harm(keys[i] * (1 - w) + keys[i + 1] * w)
    table("DRIFTING", drift)
    table("CHIP", lambda m: np.round(harm([1, 0.5 * m, 0.33, 0.25 * m, 0.2]) * (8 - 6 * m)) + 0.01 * s(1))


# ------------------------------------------------------------------ tunings, as Scala files

def tunings():
    # The usual ones are inside MAGPIE already, on the TUNING knob. These are the ones that aren't.
    d = OUT / "tunings"
    d.mkdir(parents=True, exist_ok=True)
    def scl(name, about, notes):
        rows = "\n".join(f" {n}" if isinstance(n, str) else f" {n:.5f}" for n in notes)
        (d / f"{name}.scl").write_text(f"! {name}.scl\n!\n{about}\n {len(notes)}\n!\n{rows}\n")
    equal = lambda n, over=1200.0: [over * k / n for k in range(1, n + 1)]
    scl("MEANTONE", "Quarter comma meantone: sweet thirds, as keyboards had them four hundred years ago",
        [76.04900, 193.15686, 310.26471, 386.31371, 503.42157, 579.47057, 696.57843, 772.62743, 889.73529, 1006.84314, 1082.89214, "2/1"])
    scl("WELL TEMPERED", "Werckmeister's third: every key works, and each has its own colour",
        [90.22500, 192.18000, 294.13500, 390.22500, 498.04500, 588.27000, 696.09000, 792.18000, 888.27000, 996.09000, 1092.18000, "2/1"])
    scl("HARMONICS 8-16", "Eight notes straight out of the harmonic series", ["9/8", "10/8", "11/8", "12/8", "13/8", "14/8", "15/8", "2/1"])
    scl("SEVEN LIMIT", "Pure notes with sevenths in them: bluesy and still", ["21/20", "9/8", "7/6", "5/4", "4/3", "7/5", "3/2", "14/9", "5/3", "7/4", "15/8", "2/1"])
    scl("JUST MINOR", "Pure notes for a minor key", ["16/15", "9/8", "6/5", "5/4", "4/3", "64/45", "3/2", "8/5", "27/16", "16/9", "15/8", "2/1"])
    scl("5 EQUAL", "Five equal steps: open, a little like a gamelan", equal(5))
    scl("7 EQUAL", "Seven equal steps, neither major nor minor", equal(7))
    scl("10 EQUAL", "Ten equal steps: strange, but it settles", equal(10))
    scl("NINE TO A FIFTH", "Nine steps to a pure fifth, and never an octave: thirds are nearly pure", equal(9, 701.95500))
    scl("17 EQUAL", "Seventeen equal steps: sharp, lively fifths", equal(17))


if __name__ == "__main__":
    loops(); blips(); tables(); tunings()
    files = [f for f in OUT.rglob("*") if f.is_file()]
    print(f"make_sounds: {len(files)} files, {sum(f.stat().st_size for f in files) / 1e6:.1f} MB")
