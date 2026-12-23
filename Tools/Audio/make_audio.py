"""Synthesises every sound. Run with Blender's Python (needs numpy):
   blender --background --factory-startup --python Tools/Audio/make_audio.py"""
import os, wave
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
os.makedirs(OUT, exist_ok=True)
SR = 48000
rng = np.random.default_rng(42)


def save(name, x, peak=0.8):
    x = x - x.mean()
    if not np.isfinite(x).all() or np.abs(x).max() < 1e-6:
        raise SystemExit("ERROR: %s is silent or broken and was not saved" % name)
    x = x / np.abs(x).max() * peak
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    print("sound", name, round(len(x) / SR, 2), "s")


def t(sec):
    return np.arange(int(sec * SR)) / SR


def shaped(sec, gain, lowest=1):
    """Noise with an arbitrary spectrum. Circular, so it loops without a seam."""
    n = int(sec * SR)
    f = np.fft.rfftfreq(n, 1 / SR)
    spec = np.fft.rfft(rng.standard_normal(n)) * gain(np.maximum(f, lowest))
    x = np.fft.irfft(spec, n)
    return x / x.std()


def band(lo, hi, slope=2):
    return lambda f: 1 / (1 + (lo / f) ** (2 * slope)) / (1 + (f / hi) ** (2 * slope))


def wobble(sec, rate, depth):
    """Slow random loudness that also loops."""
    m = shaped(sec, lambda f: (f < rate).astype(float), lowest=0.1)  # wobbles can be slower than 1 Hz
    return np.exp(depth * m)


def ring(freqs, amps, decays, sec):
    x = t(sec)
    return sum(a * np.sin(2 * np.pi * f * x + i) * np.exp(-x / d) for i, (f, a, d) in enumerate(zip(freqs, amps, decays)))


def pad_to(x, n):
    return np.pad(x, (0, max(0, n - len(x))))[:n]


# Loops
save("S_Wind", shaped(8, band(90, 520, 1)) * wobble(8, 0.7, 0.28) + 0.35 * shaped(8, band(700, 2600, 1)) * wobble(8, 1.3, 0.4), 0.6)
save("S_Carve", shaped(4, band(1800, 7500, 1)) * wobble(4, 26, 0.35) + 0.5 * shaped(4, band(250, 900, 1)) * wobble(4, 12, 0.4), 0.55)
save("S_Skid", shaped(4, band(700, 5200, 1)) * wobble(4, 45, 0.6) + 0.8 * shaped(4, band(120, 420, 1)) * wobble(4, 30, 0.5), 0.6)

# One shots
x = t(0.34)
save("S_GatePass", shaped(0.34, band(500, 3800, 1)) * np.sin(np.pi * np.clip(x / 0.34, 0, 1)) ** 2 * 0.35 + 1.6 * ring([1318, 2637, 3955], [1, .35, .12], [.10, .06, .04], 0.34) * np.clip(x * 400, 0, 1), 0.5)
x = t(0.28)
save("S_PoleHit", shaped(0.28, band(300, 4200, 1)) * np.exp(-x / 0.018) * 1.5 + ring([212, 455, 980, 1630], [2.2, 1.4, .8, .4], [.05, .035, .02, .012], 0.28), 0.8)
x = t(0.5)
save("S_Miss", (np.sign(np.sin(2 * np.pi * 155 * x)) * .5 + np.sign(np.sin(2 * np.pi * 164 * x)) * .5) * np.exp(-x / .16) * np.clip(x * 200, 0, 1), 0.35)
for name, f, d in (("S_BeepLow", 880, .16), ("S_BeepHigh", 1760, .55)):
    x = t(d)
    save(name, (np.sin(2 * np.pi * f * x) + .25 * np.sin(4 * np.pi * f * x)) * np.clip(x * 300, 0, 1) * np.clip((d - x) * 60, 0, 1), 0.5)
x = t(0.5)
save("S_Land", np.sin(2 * np.pi * (75 * x - 60 * x * x)) * np.exp(-x / .09) * 2 + shaped(0.5, band(200, 2400, 1)) * np.exp(-x / .07) * .5, 0.8)
x = t(1.4)
save("S_Crash", np.sin(2 * np.pi * 52 * x) * np.exp(-x / .12) * 2.5 + shaped(1.4, band(150, 3200, 1)) * (np.exp(-x / .10) + .4 * np.exp(-x / .5)) + pad_to(np.concatenate([np.zeros(9000), ring([180, 390, 720], [1, .8, .5], [.10, .07, .04], .5)]), len(x)), 0.85)
x = t(0.09)
save("S_UiMove", np.sin(2 * np.pi * 620 * x) * np.exp(-x / .018) * np.clip(x * 900, 0, 1), 0.3)
x = t(0.22)
save("S_UiSelect", (np.sin(2 * np.pi * 784 * x) + np.where(x > .06, np.sin(2 * np.pi * 1175 * x), 0)) * np.exp(-x / .06) * np.clip(x * 900, 0, 1), 0.4)


def bell(f):  # cowbell: two clashing square-ish partials
    x = t(0.55)
    b = np.tanh(3 * np.sin(2 * np.pi * f * x)) + np.tanh(3 * np.sin(2 * np.pi * f * 1.483 * x))
    return b * (np.exp(-x / .035) + .35 * np.exp(-x / .16)) * np.clip(x * 1500, 0, 1)


n = 9 * SR
crowd = np.zeros(n)
for person in range(11):  # each ringing their own bell at their own pace
    f, gap, vol, at = rng.uniform(430, 860), rng.uniform(.16, .30), rng.uniform(.25, 1), rng.random()
    b = bell(f) * vol
    while at < 9:
        k = (int(at * SR) + np.arange(len(b))) % n
        crowd[k] += b * rng.uniform(.5, 1)
        at += gap * rng.uniform(.85, 1.2) + (rng.uniform(.5, 1.6) if rng.random() < .08 else 0)
voices = sum(shaped(9, band(c * .85, c * 1.15, 3)) * wobble(9, 2.2, .7) for c in (420, 610, 830, 1150, 1750))
save("S_Crowd", crowd / crowd.std() * .55 + voices / voices.std() * .8, 0.7)

# Finish fanfare: rising major chord on soft brass.
fan = np.zeros(int(2.6 * SR))
for f, at, d in ((392, 0, .22), (523.25, .16, .22), (659.25, .32, .22), (783.99, .48, 1.9), (523.25, .48, 1.9), (1046.5, .50, 1.9)):
    x = t(d)
    tone = sum(np.sin(2 * np.pi * f * k * x + .3 * np.sin(2 * np.pi * 5 * x) * (x > .3)) / k ** 1.4 for k in range(1, 8))
    note = tone * np.clip(x * 40, 0, 1) * np.exp(-x / (d * .5)) * np.clip((d - x) * 20, 0, 1)
    fan[int(at * SR):int(at * SR) + len(note)] += note
save("S_Finish", fan, 0.6)

# Menu music: slow pad with a plucked zither line, 24 s loop.
L = 24
mus = np.zeros(L * SR)
chords = [(146.83, 220.0, 293.66, 369.99), (123.47, 185.0, 246.94, 369.99), (98.0, 196.0, 246.94, 293.66), (110.0, 220.0, 277.18, 329.63)]
for i, ch in enumerate(chords):
    x = t(8)
    env = np.sin(np.pi * np.clip(x / 8, 0, 1)) ** 1.2
    for f in ch:
        for det in (-.35, 0, .4):
            note = (np.sin(2 * np.pi * (f + det) * x) + .3 * np.sin(4 * np.pi * (f + det) * x) + .1 * np.sin(6 * np.pi * (f + det) * x)) * env * .16
            k = (int(i * 6 * SR) + np.arange(len(note))) % len(mus)
            mus[k] += note
scale = [587.33, 659.25, 739.99, 880.0, 987.77, 1174.66]
for beat in range(48):
    if rng.random() < .62:
        f = scale[rng.integers(0, 6)] * (.5 if rng.random() < .3 else 1)
        x = t(2.2)
        p = sum(np.sin(2 * np.pi * f * h * (1 + .0002 * h * h) * x) * np.exp(-x * (1.6 + h * 1.5)) / h for h in range(1, 7)) * np.clip(x * 800, 0, 1) * .22
        for echo, g in ((0, 1), (.375, .35), (.75, .14)):
            k = (int((beat * .5 + echo) * SR) + np.arange(len(p))) % len(mus)
            mus[k] += p * g
save("S_Menu", mus, 0.55)
