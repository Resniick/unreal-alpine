"""Generates every texture the game uses. Run with Blender's Python (it ships numpy):
   blender --background --factory-startup --python Tools/Art/make_textures.py"""
import os, struct, zlib
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out", "textures")
os.makedirs(OUT, exist_ok=True)


def save(name, img):
    """img: float array 0..1, (h, w, 3 or 4)."""
    a = (np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)
    h, w, c = a.shape
    raw = np.concatenate([np.zeros((h, 1), np.uint8), a.reshape(h, w * c)], axis=1).tobytes()
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    with open(os.path.join(OUT, name + ".png"), "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6 if c == 4 else 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
    print("texture", name, w, h)


def noise(n, cells, seed, cells_y=None):
    """Tileable gradient noise, roughly -1..1."""
    cy = cells_y or cells
    ang = np.random.default_rng(seed).random((cy, cells)) * 2 * np.pi
    gx, gy = np.cos(ang), np.sin(ang)
    x = np.arange(n) * cells / n
    y = np.arange(n) * cy / n
    X, Y = np.meshgrid(x, y)
    xi, yi = X.astype(int), Y.astype(int)
    fx, fy = X - xi, Y - yi
    fade = lambda t: t * t * t * (t * (t * 6 - 15) + 10)
    def dot(ox, oy):
        ix, iy = (xi + ox) % cells, (yi + oy) % cy
        return gx[iy, ix] * (fx - ox) + gy[iy, ix] * (fy - oy)
    u, v = fade(fx), fade(fy)
    top = dot(0, 0) * (1 - u) + dot(1, 0) * u
    bot = dot(0, 1) * (1 - u) + dot(1, 1) * u
    return (top * (1 - v) + bot * v) * 1.5


def fbm(n, cells, octaves, seed, gain=0.5, ridged=False):
    out, amp, total = np.zeros((n, n)), 1.0, 0.0
    for o in range(octaves):
        if cells * 2 ** o > n // 2:
            break
        v = noise(n, cells * 2 ** o, seed + o)
        out += amp * (1 - 2 * np.abs(v) if ridged else v)
        total += amp
        amp *= gain
    return out / total


def unit(a):
    return (a - a.min()) / (a.max() - a.min())


def normal(height, strength):
    """Height in texels to an Unreal (DirectX, green down) normal map."""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5 * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5 * strength
    inv = 1 / np.sqrt(dx * dx + dy * dy + 1)
    return np.stack([-dx * inv * 0.5 + 0.5, -dy * inv * 0.5 + 0.5, inv * 0.5 + 0.5], -1)


N = 1024
V, U = np.meshgrid(np.arange(N) / N, np.arange(N) / N, indexing="ij")

# Groomed corduroy: ridges run along V. The tile covers 2.4 m, so 40 ridges are 6 cm apart.
wobble = fbm(N, 3, 3, 11) * 0.006
ridge = 0.5 + 0.5 * np.cos((U + wobble) * 2 * np.pi * 40)
ridge = ridge ** 0.7
crumble = unit(fbm(N, 24, 4, 21))
cord = ridge * (0.55 + 0.45 * np.clip(crumble * 1.6 - 0.2, 0, 1)) * 5 + fbm(N, 64, 3, 31) * 1.6
save("T_Corduroy_N", normal(cord, 0.55))

# Powder: soft wind-packed lumps with fine grain.
powder = fbm(N, 4, 7, 41, 0.52) * 60 + fbm(N, 96, 2, 51) * 1.2
save("T_Powder_N", normal(powder, 0.5))

# Ski tracks crossing the piste: pairs of grooves swinging downhill (tile covers 14 m).
tracks = np.zeros((N, N))
rng = np.random.default_rng(7)
for i in range(13):
    x0, amp, ph, waves = rng.random(), rng.uniform(0.02, 0.13), rng.random() * 2 * np.pi, rng.integers(1, 4)
    depth, ski = rng.uniform(0.35, 1.0), rng.uniform(0.014, 0.022)
    line = x0 + amp * np.sin(V * 2 * np.pi * waves + ph)
    for side in (-1, 1):
        d = np.abs((U - line - side * ski + 0.5) % 1 - 0.5) * N
        w = 3.2
        groove = np.exp(-(d / w) ** 4)
        berm = np.exp(-((d - w * 2) / 2.0) ** 2) * 0.5
        tracks += depth * (berm - groove)
tracks += fbm(N, 48, 3, 71) * 0.18
save("T_SkiTracks_N", normal(tracks * 3.0, 0.6))

# Packed masks. R: broad variation, G: grain, B: sparkle seeds (random tilt), A: mid blotches.
rng = np.random.default_rng(3)
glint = rng.random((N, N))
glint = np.where(rng.random((N, N)) > 0.985, glint, 0)
save("T_SnowMasks", np.stack([unit(fbm(N, 3, 5, 81)), unit(fbm(N, 128, 2, 91)), glint, unit(fbm(N, 12, 5, 101))], -1))

# Rock: tilted strata broken by ridged cracks.
warp = fbm(N, 4, 5, 111) * 0.12
strata = unit(np.sin((V * 9 + U * 2 + warp * 9) * 2 * np.pi) * 0.5 + np.sin((V * 23 + U * 5 + warp * 20) * 2 * np.pi) * 0.25)
cracks = unit(fbm(N, 5, 7, 121, 0.55, True))
rock = unit(cracks * 0.7 + strata * 0.45 + unit(fbm(N, 16, 5, 131)) * 0.25)
tone = 0.17 + 0.25 * rock
warm = unit(fbm(N, 6, 4, 141))
save("T_Rock_D", np.stack([tone * (1.02 + 0.10 * warm), tone * (1.0 + 0.03 * warm), tone * (1.02 - 0.06 * warm)], -1))
save("T_Rock_N", normal(rock * 60, 0.5))

# Snow puff sprite: soft disc eaten by noise. Alpha carries the shape.
P = 256
v, u = np.meshgrid(np.linspace(-1, 1, P), np.linspace(-1, 1, P), indexing="ij")
r = np.sqrt(u * u + v * v)
billow = unit(fbm(P, 4, 5, 151))
puff = np.clip(1 - r, 0, 1) ** 1.3 * np.clip(billow * 1.7 - 0.25 + (1 - r) * 0.3, 0, 1)
puff *= np.clip((1 - r) * 6, 0, 1)
save("T_Puff", np.stack([np.ones_like(puff)] * 3 + [puff], -1))
flake = np.clip(1 - r * 1.2, 0, 1) ** 2
save("T_Flake", np.stack([np.ones_like(flake)] * 3 + [flake], -1))

# Ski trail groove, laid along V: pressed centre, raised edges.
G = 128
u = np.linspace(-1, 1, G)[None, :].repeat(G, 0)
groove = np.exp(-(u / 0.55) ** 6)
alpha = np.clip((1 - np.abs(u)) * 5, 0, 1) * (0.35 + 0.65 * groove)
h = (-groove + np.exp(-((np.abs(u) - 0.75) / 0.15) ** 2) * 0.6) * 9 + noise(G, 16, 161) * 0.6
save("T_Groove_N", np.concatenate([normal(h, 0.9), alpha[..., None]], -1))
