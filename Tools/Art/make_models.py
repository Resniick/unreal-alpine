"""Builds every prop as a mesh and exports it to Tools/Art/out/models/*.fbx.
   blender --background --factory-startup --python Tools/Art/make_models.py
Conventions: metres, +X is forward/downhill, Z up. Material slot names become MI_<slot> in Unreal."""
import bpy, math, os, random, sys
from mathutils import Matrix, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out", "models")
os.makedirs(OUT, exist_ok=True)

PREVIEW = {  # only for the preview render; Unreal has its own materials
    "Needles": (0.03, 0.075, 0.045), "Bark": (0.09, 0.06, 0.04), "SnowCap": (0.9, 0.93, 0.97), "GateColor": (0.75, 0.03, 0.04),
    "White": (0.85, 0.85, 0.85), "Dark": (0.03, 0.03, 0.035), "Steel": (0.5, 0.52, 0.55), "SkiTop": (0.8, 0.09, 0.05),
    "SkiBase": (0.04, 0.04, 0.05), "Boot": (0.85, 0.85, 0.82), "Accent": (0.95, 0.35, 0.03), "Helmet": (0.85, 0.86, 0.88),
    "Lens": (0.9, 0.35, 0.05), "Wood": (0.25, 0.13, 0.06), "WoodDark": (0.09, 0.045, 0.025), "Window": (1.0, 0.6, 0.2),
    "Lamp": (1, 0.98, 0.9), "Net": (0.8, 0.05, 0.03), "Banner": (0.02, 0.08, 0.3), "Jacket": (0.1, 0.4, 0.7), "Pants": (0.05, 0.05, 0.08),
    "Skin": (0.6, 0.38, 0.28), "Hat": (0.8, 0.6, 0.05), "Rock": (0.2, 0.19, 0.18), "Glass": (0.05, 0.08, 0.1), "Cable": (0.03, 0.03, 0.03),
    "Rubber": (0.02, 0.02, 0.02)}


class Mesh:
    def __init__(self, name):
        self.name, self.v, self.f, self.m, self.uv, self.slots, self.smooth = name, [], [], [], [], [], []

    def slot(self, s):
        if s not in self.slots:
            self.slots.append(s)
        return self.slots.index(s)

    def add(self, verts, faces, mat, smooth=True, uvs=None):
        base, m = len(self.v), self.slot(mat)
        self.v += [tuple(p) for p in verts]
        for f in faces:
            self.f.append([base + i for i in f])
            self.m.append(m)
            self.smooth.append(smooth)
            self.uv.append([uvs[i] for i in f] if uvs else [(verts[i][0] + verts[i][1], verts[i][2]) for i in f])

    def box(self, c, s, mat, rot=None):
        c, h = Vector(c), Vector(s) / 2
        pts = [Vector((x * h.x, y * h.y, z * h.z)) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
        if rot:
            pts = [rot @ p for p in pts]
        self.add([c + p for p in pts], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)], mat, False)

    def loft(self, rings, mat, closed=True, caps=True, smooth=True):
        n, verts, faces = len(rings[0]), [p for r in rings for p in r], []
        for i in range(len(rings) - 1):
            for j in range(n if closed else n - 1):
                k = (j + 1) % n
                faces.append((i * n + j, i * n + k, (i + 1) * n + k, (i + 1) * n + j))
        if caps and closed:
            faces.append(tuple(reversed(range(n))))
            faces.append(tuple((len(rings) - 1) * n + j for j in range(n)))
        self.add(verts, faces, mat, smooth)

    def tube(self, pts, radii, mat, n=10, caps=True):
        pts = [Vector(p) for p in pts]
        if not hasattr(radii, "__len__"):
            radii = [radii] * len(pts)
        rings, side = [], None
        for i, p in enumerate(pts):
            d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
            if side is None:
                side = d.cross(Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))).normalized()
            side = (side - d * side.dot(d)).normalized()
            up = side.cross(d)
            rings.append([p + (side * math.cos(a) + up * math.sin(a)) * radii[i] for a in [2 * math.pi * k / n for k in range(n)]])
        self.loft(rings, mat, caps=caps)

    def blob(self, c, r, mat, seg=12, rings=8, bump=0.0, freq=2.0, cut=None, rot=None):
        """Ellipsoid, optionally lumpy. cut keeps only z above that fraction."""
        c, r, rows = Vector(c), Vector(r) if hasattr(r, "__len__") else Vector((r, r, r)), []
        lo = -math.pi / 2 if cut is None else math.asin(cut)
        for i in range(rings + 1):
            t = lo + (math.pi / 2 - lo) * i / rings
            row = []
            for j in range(seg):
                a = 2 * math.pi * j / seg
                d = Vector((math.cos(t) * math.cos(a), math.cos(t) * math.sin(a), math.sin(t)))
                k = 1 + bump * noise.noise(d * freq + c)
                p = Vector((d.x * r.x, d.y * r.y, d.z * r.z)) * k
                row.append(c + (rot @ p if rot else p))
            rows.append(row)
        self.loft(rows, mat)

    def text(self, s, size, at, mat, normal_x=-1, depth=0.02):
        cu = bpy.data.curves.new("t", "FONT")
        cu.body, cu.size, cu.extrude, cu.align_x, cu.align_y = s, size, depth, "CENTER", "CENTER"
        cu.resolution_u = 4
        ob = bpy.data.objects.new("t", cu)
        bpy.context.scene.collection.objects.link(ob)
        me = ob.to_mesh()
        # letters face -X (towards a skier coming down) or +X
        rot = Matrix.Rotation(math.pi / 2, 4, "X")
        rot = Matrix.Rotation(-math.pi / 2 if normal_x < 0 else math.pi / 2, 4, "Z") @ rot
        self.add([Vector(at) + rot @ v.co for v in me.vertices], [tuple(p.vertices) for p in me.polygons], mat, False)
        ob.to_mesh_clear()
        bpy.data.objects.remove(ob)

    def build(self):
        me = bpy.data.meshes.new(self.name)
        me.from_pydata(self.v, [], self.f)
        for s in self.slots:
            mat = bpy.data.materials.get(s) or bpy.data.materials.new(s)
            mat.use_nodes = True
            b = mat.node_tree.nodes.get("Principled BSDF")
            if b:
                b.inputs["Base Color"].default_value = (*PREVIEW[s], 1)
                b.inputs["Roughness"].default_value = 0.5
            me.materials.append(mat)
        uv = me.uv_layers.new(name="UVMap")
        for poly in me.polygons:
            poly.material_index, poly.use_smooth = self.m[poly.index], self.smooth[poly.index]
            for li, c in zip(poly.loop_indices, self.uv[poly.index]):
                uv.data[li].uv = c
        me.validate()
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob


def lerp(a, b, t):
    return a + (b - a) * t


# ---------------------------------------------------------------- trees
def spruce(name, seed, height, width, snow):
    R = random.Random(seed)
    m = Mesh(name)
    lean = Vector((R.uniform(-0.02, 0.02), R.uniform(-0.02, 0.02), 0))
    axis = lambda z: lean * z * z / height
    m.tube([axis(z) + Vector((0, 0, z)) for z in [height * i / 8 for i in range(9)]],
           [lerp(height * 0.017, 0.015, (i / 8) ** 0.8) for i in range(9)], "Bark", 7)
    z = height * 0.075
    while z < height * 0.985:
        t = z / height
        reach = width * (1 - t) ** 0.82 * R.uniform(0.86, 1.1) + 0.10
        count = max(4, int(lerp(10, 4.5, t)))
        phase = R.random() * 6.28
        for b in range(count):
            a = phase + 6.283 * b / count + R.uniform(-0.25, 0.25)
            L = reach * R.uniform(0.75, 1.12)
            out = Vector((math.cos(a), math.sin(a), 0))
            side = Vector((-out.y, out.x, 0))
            base = axis(z) + Vector((0, 0, z + R.uniform(-0.1, 0.1)))
            droop = lerp(0.52, -0.15, t) * R.uniform(0.8, 1.2)
            spine = lambda s: base + out * (L * s) + Vector((0, 0, -droop * L * s * (1.15 - 0.45 * s * s)))
            pairs = max(4, int(L * 6.5))
            verts, faces = [], []
            for i in range(pairs):  # needle twigs left and right of the branch
                s = (i + 0.5) / pairs
                w = L * 0.40 * (1 - s) ** 0.65 * (0.45 + 0.55 * min(1, s * 5)) + 0.05
                for sg in (-1, 1):
                    p = spine(max(0, s - 0.09))
                    q = spine(min(1, s + 0.10))
                    tip = spine(min(1.0, s + 0.17)) + side * (sg * w * R.uniform(0.8, 1.15)) + Vector((0, 0, -w * R.uniform(0.25, 0.6)))
                    k = len(verts)
                    mid = (p + q) / 2 + side * (sg * w * 0.5) + Vector((0, 0, 0.035))
                    verts += [p, q, tip, mid]
                    faces += [(k, k + 3, k + 1), (k, k + 2, k + 3), (k + 3, k + 2, k + 1)]
            k = len(verts)
            verts += [spine(0.86) - side * 0.05, spine(0.86) + side * 0.05, spine(1.09)]
            faces.append((k, k + 1, k + 2))
            m.add(verts, faces, "Needles", False)
            if R.random() < snow and L > 0.28:  # snow lying on the branch
                rows = 5
                verts, faces = [], []
                s0, s1, W = 0.14, R.uniform(0.80, 0.98), L * R.uniform(0.17, 0.27)
                for i in range(rows):
                    s = lerp(s0, s1, i / (rows - 1))
                    env = math.sin(math.pi * (0.10 + 0.84 * i / (rows - 1))) ** 0.6
                    c, ww, hh = spine(s) + Vector((0, 0, 0.02)), W * env * R.uniform(0.8, 1.15), 0.035 + 0.30 * W * env
                    verts += [c - side * ww + Vector((0, 0, -ww * 0.42)), c - side * ww * 0.55 + Vector((0, 0, hh * 0.72)), c + Vector((0, 0, hh)),
                              c + side * ww * 0.55 + Vector((0, 0, hh * 0.72)), c + side * ww + Vector((0, 0, -ww * 0.42))]
                for i in range(rows - 1):
                    for j in range(4):
                        faces.append((i * 5 + j, i * 5 + j + 1, i * 5 + j + 6, i * 5 + j + 5))
                faces.append((4, 3, 2, 1, 0))
                faces.append(tuple(range((rows - 1) * 5, rows * 5)))
                m.add(verts, faces, "SnowCap")
        z += lerp(0.44, 0.17, t) * (height / 11) ** 0.5
    top = axis(height) + Vector((0, 0, height))
    m.tube([top - Vector((0, 0, 0.35)), top + Vector((0, 0, 0.22))], [0.035, 0.008], "Needles", 5)
    m.blob(top - Vector((0, 0, 0.12)), (0.09, 0.09, 0.15), "SnowCap", 8, 5)
    m.blob((0, 0, -0.25), (width * 0.42, width * 0.42, 0.45), "SnowCap", 14, 5, 0.3, 1.5, 0.0)
    return m


def rock(name, seed, size):
    m = Mesh(name)
    off = Vector((seed * 3.1, seed * 1.7, 0))
    n, seg = 22, 30
    rows, snow = [], []
    for i in range(n + 1):
        t = -math.pi / 2 + math.pi * i / n
        row = []
        for j in range(seg):
            a = 2 * math.pi * j / seg
            d = Vector((math.cos(t) * math.cos(a), math.cos(t) * math.sin(a), math.sin(t)))
            k = 1 + 0.55 * noise.noise(d * 1.1 + off) + 0.25 * abs(noise.noise(d * 2.7 + off)) + 0.08 * noise.noise(d * 7 + off)
            row.append(Vector((d.x * size[0], d.y * size[1], d.z * size[2])) * k)
        rows.append(row)
    m.loft(rows, "Rock", smooth=False)
    top = int(n * 0.66)
    cap = [[p * 1.0 + Vector((0, 0, 0.05 + 0.12 * (i / (n - top)))) for p in row] for i, row in enumerate(rows[top:])]
    cap[0] = [p - Vector((0, 0, 0.12)) for p in cap[0]]
    m.loft(cap, "SnowCap")
    return m


# ---------------------------------------------------------------- course
def slalom_pole(m, x=0.0, y=0.0, h=1.8, mat="GateColor"):
    m.tube([(x, y, -0.2), (x, y, 0.06)], 0.022, "Dark", 8)
    m.tube([(x, y, 0.05), (x, y, 0.12)], [0.026, 0.019], "Rubber", 10)
    m.tube([(x, y, 0.11), (x, y, h - 0.02), (x, y, h)], [0.0165, 0.0165, 0.010], mat, 10)


def gate_slalom():
    m = Mesh("SM_GatePole")
    slalom_pole(m)
    m.tube([(0, 0, 1.36), (0, 0, 1.52)], 0.0172, "White", 10, False)
    return m


def gate_panel(name, w, h0, h1, tag):
    """Two poles with a cloth panel, origin at the pole nearest the skier's line (y=0), panel towards -Y in Blender (+Y in Unreal)."""
    m = Mesh(name)
    slalom_pole(m, 0, 0, h1 + 0.1)
    slalom_pole(m, 0, -w, h1 + 0.1)
    nx, nz = 12, 8
    for side in (-1, 1):
        verts, uvs = [], []
        for i in range(nz + 1):
            for j in range(nx + 1):
                u, v = j / nx, i / nz
                belly = 0.055 * math.sin(math.pi * u) * (0.6 + 0.4 * math.sin(math.pi * v)) + 0.008 * math.sin(u * 17 + v * 5)
                verts.append((belly + side * 0.004, -u * w, lerp(h0, h1, v)))
                uvs.append((u, v))
        for i in range(nz):
            band = "White" if i in (3, 4) else "GateColor"
            faces = []
            for j in range(nx):
                a = i * (nx + 1) + j
                f = (a, a + 1, a + nx + 2, a + nx + 1)
                faces.append(f if side < 0 else tuple(reversed(f)))
            m.add(verts, faces, band, True, uvs)
    m.text(tag, (h1 - h0) * 0.2, (0.030, -w / 2, (h0 + h1) / 2), "Dark", -1, 0.004)
    return m


def net():
    m = Mesh("SM_Net")
    L, H = 4.0, 1.9
    for x in (0.0, 2.0):
        m.tube([(x, 0, -0.4), (x, 0, H + 0.08)], 0.018, "White", 6)
    for z in (0.12, H):
        m.tube([(0, 0, z), (L / 2, 0.02, z - 0.03), (L, 0, z)], 0.008, "Dark", 4)
    n = 8
    verts = [(L * i / n, 0.05 * math.sin(math.pi * i / n * 2), z) for z in (0.1, H) for i in range(n + 1)]
    uvs = [(L * i / n / 0.5, v) for v in (0, H / 0.5) for i in range(n + 1)]
    m.add(verts, [(i, i + 1, i + n + 2, i + n + 1) for i in range(n)], "Net", True, uvs)
    return m


def ad_fence():
    m = Mesh("SM_AdBoard")
    m.box((0, 0, 0.5), (3.9, 0.05, 0.95), "Banner")
    m.box((0, 0, 0.985), (3.96, 0.08, 0.04), "White")
    m.box((0, 0, 0.02), (3.96, 0.08, 0.04), "White")
    for x in (-1.9, 1.9):
        m.box((x, 0, 0.45), (0.06, 0.10, 1.1), "Steel")
    return m


def truss(m, a, b, w=0.35, step=0.5):
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    s = d.cross(Vector((1, 0, 0))).normalized() * (w / 2)
    u = Vector((w / 2, 0, 0))
    c = [s + u, s - u, -s - u, -s + u]
    for k in c:
        m.tube([a + k, b + k], 0.025, "Steel", 6)
    n = max(1, round((b - a).length / step))
    for i in range(n):
        p, q = a + (b - a) * (i / n), a + (b - a) * ((i + 1) / n)
        for k in range(4):
            m.tube([p + c[k], q + c[(k + 1) % 4]], 0.012, "Steel", 4, False)


def finish_arch(half):
    m = Mesh("SM_FinishArch")
    H = 6.2
    for y in (-half, half):
        truss(m, (0, y, -1), (0, y, H))
        m.blob((0, y, 0), (1.0, 1.0, 0.55), "SnowCap", 14, 5, 0.3, 1.5, 0.0)
        for i in range(3):
            m.box((-0.35, y, 1.0 + i * 1.7), (0.10, 0.95, 1.55), ("GateColor", "White", "GateColor")[i])
    truss(m, (0, -half, H), (0, half, H))
    m.box((-0.24, 0, H), (0.06, half * 1.9, 1.35), "Banner")
    m.box((0.24, 0, H), (0.06, half * 1.9, 1.35), "Banner")
    m.box((-0.24, 0, H + 0.72), (0.10, half * 1.92, 0.07), "White")
    m.box((-0.24, 0, H - 0.72), (0.10, half * 1.92, 0.07), "White")
    m.text("FINISH", 1.35, (-0.28, 0, H - 0.02), "White", -1)
    m.text("FINISH", 1.35, (0.28, 0, H - 0.02), "White", 1)
    n = int(half * 3)
    for i in range(n):
        for j in range(2):
            if (i + j) % 2 == 0:
                for s in (-1, 1):
                    y = s * (half * 0.93 - (i % 6) * 0.22)
                    if i < 6:
                        m.box((-0.285, y, H + 0.42 - i // 6 * 0.22 - j * 0.22), (0.02, 0.22, 0.22), "Dark")
    m.box((0, 0, H + 0.95), (0.55, half * 1.9, 0.14), "SnowCap")
    return m


def start_hut():
    m = Mesh("SM_StartHut")
    # open towards +X, skier stands at the origin
    for y in (-2.0, 2.0):
        for i in range(9):
            m.box((-1.9, y, 0.18 + i * 0.32), (3.9, 0.16, 0.30), "Wood" if i % 2 else "WoodDark")
        for x in (-3.8, 0.0):
            m.box((x, y, 1.5), (0.24, 0.26, 3.4), "WoodDark")
    for i in range(9):
        m.box((-3.8, 0, 0.18 + i * 0.32), (0.16, 4.0, 0.30), "Wood" if i % 2 else "WoodDark")
    m.box((-1.9, 0, -0.10), (4.3, 4.4, 0.16), "WoodDark")
    for s in (-1, 1):  # pitched roof with deep snow
        r = Matrix.Rotation(-s * 0.42, 3, "X")
        m.box((-1.8, s * 1.32, 3.42), (5.4, 3.0, 0.12), "WoodDark", r)
        m.box((-1.8, s * 1.32, 3.67), (5.3, 2.95, 0.36), "SnowCap", r)
    m.blob((-1.8, 0, 4.13), (2.68, 0.5, 0.26), "SnowCap", 16, 6)
    m.box((0.42, 0, 3.55), (0.08, 3.3, 0.62), "Banner")
    m.text("START", 0.5, (0.48, 0, 3.54), "White", 1)
    m.text("START", 0.5, (0.37, 0, 3.54), "White", -1)
    for y in (-0.62, 0.62):  # start posts
        m.tube([(0.55, y, -0.2), (0.55, y, 0.75)], 0.045, "Accent", 10)
    for y in (-2.0, 2.0):
        m.blob((-2, y * 1.25, 0), (2.4, 0.9, 0.7), "SnowCap", 14, 5, 0.4, 1.3, 0.0)
    return m


def chalet():
    m = Mesh("SM_Chalet")
    m.box((0, 0, 1.1), (10, 8, 2.6), "White")
    for i in range(10):
        m.box((0, 0, 2.55 + i * 0.3), (10.3, 8.3, 0.28), "Wood" if i % 3 else "WoodDark")
    for y in (-4.1, 4.1):  # gables
        for i in range(8):
            m.box((0, y, 5.5 + i * 0.3), (10.0 * (1 - i / 8.6), 0.16, 0.29), "Wood" if i % 3 else "WoodDark")
    for s in (-1, 1):
        r = Matrix.Rotation(-s * 0.46, 3, "Y")
        m.box((-s * -2.85, 0, 6.62), (7.3, 10.6, 0.2), "WoodDark", Matrix.Rotation(s * 0.46, 3, "Y"))
        m.box((s * 2.78, 0, 6.98), (7.1, 10.5, 0.55), "SnowCap", Matrix.Rotation(s * 0.46, 3, "Y"))
    m.blob((0, 0, 8.45), (0.9, 5.25, 0.35), "SnowCap", 16, 6)
    m.box((0, -4.9, 2.6), (10.4, 1.5, 0.14), "WoodDark")  # balcony
    m.box((0, -5.6, 3.55), (10.4, 0.08, 0.12), "WoodDark")
    for i in range(27):
        m.box((-5.1 + i * 0.392, -5.6, 3.05), (0.16, 0.05, 0.9), "Wood")
    for y, sy in ((-4.02, -1), (4.02, 1)):
        for z, k in ((1.2, 4), (3.7, 4), (6.1, 2)):
            for i in range(k):
                x = (i - (k - 1) / 2) * 2.3
                m.box((x, y + sy * 0.14, z), (0.95, 0.08, 1.05), "Window")
                m.box((x, y + sy * 0.17, z), (0.06, 0.08, 1.05), "WoodDark")
                m.box((x, y + sy * 0.17, z), (0.95, 0.08, 0.06), "WoodDark")
                for e in (-0.72, 0.72):
                    m.box((x + e, y + sy * 0.16, z), (0.4, 0.07, 1.1), "Accent")
    for x, sx in ((-5.02, -1), (5.02, 1)):
        for z in (1.2, 3.7):
            for i in range(3):
                m.box((x + sx * 0.14, (i - 1) * 2.4, z), (0.08, 0.95, 1.05), "Window")
    m.box((2.2, 1.5, 8.6), (0.9, 0.9, 1.9), "White")
    m.box((2.2, 1.5, 9.65), (1.0, 1.0, 0.25), "SnowCap")
    m.blob((0, 0, 0), (7.4, 6.4, 0.9), "SnowCap", 24, 5, 0.25, 1.2, 0.0)
    return m


def floodlight():
    m = Mesh("SM_Floodlight")
    m.tube([(0, 0, -1), (0, 0, 6), (0, 0, 13)], [0.17, 0.13, 0.09], "Steel", 12)
    m.box((0, 0, 12.9), (0.16, 2.7, 0.14), "Steel")
    r = Matrix.Rotation(0.75, 3, "Y")
    for y in (-1.05, -0.35, 0.35, 1.05):
        for z in (12.55, 13.25):
            m.box((0.18, y, z), (0.24, 0.60, 0.52), "Dark", r)
            m.box(Vector((0.18, y, z)) + r @ Vector((0.125, 0, 0)), (0.02, 0.52, 0.44), "Lamp", r)
    m.blob((0, 0, 0), (0.9, 0.9, 0.4), "SnowCap", 12, 5, 0.3, 1.5, 0.0)
    return m


def lift_pylon():
    m = Mesh("SM_LiftPylon")
    m.tube([(0, 0, -2), (0, 0, 6), (0, 0, 12.5)], [0.42, 0.34, 0.24], "Steel", 16)
    m.box((0, 0, 12.5), (0.34, 6.4, 0.34), "Steel")
    for y in (-3.0, 3.0):
        m.box((0, y, 12.75), (2.6, 0.12, 0.16), "Dark")
        for i in range(6):
            m.tube([((i - 2.5) * 0.45, y - 0.07, 12.92), ((i - 2.5) * 0.45, y + 0.07, 12.92)], 0.16, "Rubber", 10)
    m.box((0, 0, 12.75), (0.5, 6.4, 0.16), "SnowCap")
    m.blob((0, 0, 0), (1.5, 1.5, 0.6), "SnowCap", 14, 5, 0.3, 1.5, 0.0)
    return m


def gondola():
    m = Mesh("SM_Gondola")  # origin on the cable
    m.tube([(0, 0, 0), (0, 0.10, -0.4), (0, 0.10, -1.7)], 0.05, "Steel", 8)
    m.box((0, 0, 0), (0.6, 0.12, 0.14), "Dark")
    prof = [(-1.05, 0.72), (-0.82, 1.0), (0.82, 1.0), (1.05, 0.72)]
    def ring(z, sx, sy):
        pts = []
        for k in range(20):
            a = 2 * math.pi * k / 20
            c, s = math.cos(a), math.sin(a)
            pts.append(Vector((math.copysign(abs(c) ** 0.45, c) * sx, math.copysign(abs(s) ** 0.45, s) * sy, z)))
        return pts
    m.loft([ring(-4.05, 0.85, 0.7), ring(-3.95, 1.02, 0.86), ring(-3.05, 1.1, 0.95)], "GateColor")
    m.loft([ring(-3.05, 1.09, 0.94), ring(-2.0, 1.0, 0.86)], "Glass")
    m.loft([ring(-2.02, 1.03, 0.89), ring(-1.8, 0.95, 0.8), ring(-1.7, 0.6, 0.5)], "White")
    m.loft([ring(-1.80, 0.93, 0.78), ring(-1.66, 0.8, 0.66), ring(-1.60, 0.4, 0.3)], "SnowCap")
    return m


def spectator(name, seed, arms):
    m, R = Mesh(name), random.Random(seed)
    for s in (-1, 1):
        m.tube([(0.02, s * 0.11, 0.0), (0, s * 0.11, 0.45), (0, s * 0.09, 0.88)], [0.075, 0.085, 0.11], "Pants", 9)
        m.blob((0.06, s * 0.11, 0.05), (0.15, 0.07, 0.08), "Dark", 8, 6)
        sh = Vector((0, s * 0.21, 1.38))
        if arms == "up":
            el, ha = Vector((0.12, s * 0.42, 1.62)), Vector((0.14, s * R.uniform(0.28, 0.5), 1.98))
        elif arms == "clap":
            el, ha = Vector((0.17, s * 0.32, 1.16)), Vector((0.40, s * 0.05, 1.30))
        else:
            el, ha = Vector((0.0, s * 0.33, 1.10)), Vector((0.16, s * 0.24, 0.92))
        m.tube([sh, el, ha], [0.085, 0.075, 0.055], "Jacket", 8)
        m.blob(ha, 0.062, "Dark", 7, 5)
    rows = []
    for z, rx, ry in ((0.80, 0.15, 0.20), (0.86, 0.185, 0.235), (1.05, 0.17, 0.215), (1.28, 0.18, 0.245), (1.42, 0.14, 0.20), (1.50, 0.075, 0.09)):
        rows.append([Vector((math.cos(a) * rx, math.sin(a) * ry, z)) for a in [6.283 * k / 14 for k in range(14)]])
    m.loft(rows, "Jacket")
    m.blob((0.01, 0, 1.64), (0.098, 0.082, 0.118), "Skin", 12, 9)
    m.blob((-0.005, 0, 1.665), (0.112, 0.098, 0.115), "Hat", 12, 6, cut=0.05)
    m.blob((-0.005, 0, 1.80), 0.035, "White", 7, 5)
    m.tube([(0, 0, 1.47), (0, 0, 1.55)], [0.10, 0.085], "Hat", 10)
    return m


def flag():
    m = Mesh("SM_Flag")
    m.tube([(0, 0, -0.5), (0, 0, 5.2)], [0.035, 0.022], "White", 8)
    n = 14
    for side in (0, 1):
        verts = [(0.03 + 0.85 * i / n, 0.07 * math.sin(i * 0.8) * i / n + side * 0.004, z) for z in (2.0, 5.05) for i in range(n + 1)]
        faces = [(i, i + 1, i + n + 2, i + n + 1) for i in range(n)]
        m.add(verts, [tuple(reversed(f)) for f in faces] if side else faces, "GateColor")
    return m


# ---------------------------------------------------------------- racer's equipment
def ski():
    m = Mesh("SM_Ski")  # origin under the boot centre, sole at z=0
    n, L0, L1, rows = 44, -0.86, 1.02, []
    for i in range(n + 1):
        t = i / n
        x = lerp(L0, L1, t)
        waist = 0.0335 + 0.018 * abs((t - 0.45) / 0.55) ** 2.0
        if t > 0.93: waist *= math.sqrt(max(0.02, 1 - ((t - 0.93) / 0.07) ** 2))
        if t < 0.03: waist *= 0.75 + 0.25 * t / 0.03
        z = 0.145 * max(0, (t - 0.86) / 0.14) ** 2.0 + 0.012 * max(0, (0.05 - t) / 0.05) ** 2
        th = 0.017 * (1 - 0.55 * abs(2 * t - 0.95) ** 2)
        rows.append((x, waist, z, max(0.005, th)))
    m.loft([[(x, -w, z), (x, w, z), (x, w, z + 0.004), (x, -w, z + 0.004)] for x, w, z, th in rows], "Steel", smooth=False)
    m.loft([[(x, -w * 0.985, z + 0.004), (x, w * 0.985, z + 0.004), (x, w * 0.86, z + th), (x, -w * 0.86, z + th)] for x, w, z, th in rows], "SkiTop", smooth=False)
    seg = [r for r in rows if 0.30 < r[0] < 0.80]
    m.loft([[(x, -w * 0.6, z + th + .0008), (x, w * 0.6, z + th + .0008), (x, w * 0.6, z + th + .0014), (x, -w * 0.6, z + th + .0014)] for x, w, z, th in seg], "White", smooth=False)
    m.box((0.0, 0, 0.026), (0.52, 0.062, 0.020), "Dark")
    m.box((0.185, 0, 0.055), (0.13, 0.066, 0.05), "Accent")
    m.box((-0.195, 0, 0.065), (0.12, 0.066, 0.07), "Accent")
    m.box((-0.165, 0, 0.115), (0.05, 0.05, 0.05), "Dark")
    return m


def boot():
    m = Mesh("SM_Boot")  # origin at sole centre
    def ring(c, a, b, tilt=0.0, n=16):
        out = []
        for k in range(n):
            t = 6.283 * k / n
            cx, sy = math.cos(t), math.sin(t)
            p = Vector((math.copysign(abs(cx) ** 0.75, cx) * a, math.copysign(abs(sy) ** 0.8, sy) * b, 0))
            out.append(Vector(c) + Matrix.Rotation(tilt, 3, "Y") @ p)
        return out
    m.loft([ring((0, 0, 0.0), 0.158, 0.036), ring((0, 0, 0.03), 0.158, 0.036)], "Dark", smooth=False)
    m.loft([ring((0.0, 0, 0.028), 0.155, 0.050), ring((0.0, 0, 0.055), 0.155, 0.055), ring((-0.012, 0, 0.09), 0.135, 0.055, 0.12), ring((-0.045, 0, 0.13), 0.093, 0.053, 0.24)], "Boot")
    m.loft([ring((-0.045, 0, 0.115), 0.092, 0.058, 0.24), ring((-0.040, 0, 0.20), 0.079, 0.060, 0.26), ring((-0.022, 0, 0.30), 0.081, 0.065, 0.28), ring((-0.006, 0, 0.36), 0.082, 0.066, 0.30)], "Boot")
    m.loft([ring((-0.006, 0, 0.352), 0.074, 0.058, 0.30), ring((0.0, 0, 0.385), 0.072, 0.057, 0.30)], "Dark")
    for c, w in (((0.075, 0, 0.088), 0.10), ((0.02, 0, 0.125), 0.105), ((0.045, 0, 0.215), 0.118), ((0.062, 0, 0.295), 0.126)):
        m.box(c, (0.030, w, 0.017), "Accent", Matrix.Rotation(0.35, 3, "Y"))
    m.tube([(0.070, -0.052, 0.345), (0.081, 0, 0.342), (0.070, 0.052, 0.345)], 0.011, "Dark", 6)
    return m


def ski_pole():
    m = Mesh("SM_SkiPole")  # origin in the fist, shaft goes down and sweeps back (-X) like a racing pole
    pts = [(0, 0, 0.06), (0, 0, -0.06), (0.035, 0, -0.25), (0.03, 0, -0.42), (-0.10, 0, -0.68), (-0.30, 0, -0.98), (-0.40, 0, -1.12)]
    dense = []
    for i in range(len(pts) - 1):
        p0, p1, p2, p3 = [Vector(pts[max(0, min(len(pts) - 1, i + k))]) for k in (-1, 0, 1, 2)]
        for k in range(5):
            t = k / 5
            dense.append(0.5 * ((2 * p1) + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
    dense.append(Vector(pts[-1]))
    m.tube(dense, [lerp(0.0095, 0.0055, i / len(dense)) for i in range(len(dense))], "SkiTop", 8)
    m.tube([(0, 0, -0.075), (0, 0, -0.03), (0, 0, 0.055), (0, 0, 0.075)], [0.014, 0.0165, 0.0165, 0.020], "Dark", 10)
    d = (dense[-1] - dense[-3]).normalized()
    m.tube([dense[-1] - d * 0.085, dense[-1] - d * 0.05], [0.012, 0.034], "Dark", 10)
    m.tube([dense[-1], dense[-1] + d * 0.02], [0.005, 0.002], "Steel", 6)
    m.box((0.034, 0, 0.0), (0.012, 0.075, 0.105), "Boot")
    return m


def helmet():
    m = Mesh("SM_Helmet")  # origin at the head's centre, looking along +X
    n, seg = 16, 32
    def shell(sc, z0, mat, open_face, lift=0.0):
        rows = []
        for i in range(n + 1):
            row = []
            for j in range(seg):
                a = 2 * math.pi * j / seg
                front = max(0, math.cos(a))
                low = lerp(z0, 0.30, min(1, front * 2.2)) if open_face else z0
                t = lerp(low, 1.0, i / n) * math.pi / 2
                rx, ry, rz = 0.136, 0.112, 0.128
                back = 1 + 0.05 * max(0, -math.cos(a))
                row.append(Vector((math.cos(t) * math.cos(a) * rx * back, math.cos(t) * math.sin(a) * ry, math.sin(t) * rz + lift)) * sc)
            rows.append(row)
        m.loft(rows, mat, caps=False)
    shell(1.0, -0.62, "Helmet", True, 0.012)
    shell(0.93, -0.60, "Dark", True, 0.012)
    m.tube([(0.128, -0.055, 0.058), (0.140, 0, 0.062), (0.128, 0.055, 0.058)], 0.009, "Dark", 6)
    # ridge stripe and vents
    pts = []
    for i in range(15):
        t = lerp(0.50, 2.55, i / 14)
        pts.append((math.cos(t) * 0.1385 * (1.0 if t < 1.57 else 1.05), 0, math.sin(t) * 0.130 + 0.012))
    m.tube(pts, 0.010, "Accent", 6)
    for s in (-1, 1):
        pts2 = [(p[0] * 0.93, s * 0.052, p[2] * 0.945 + 0.002) for p in pts[1:-1]]
        m.tube(pts2, 0.006, "SkiTop", 6)
        m.blob((0.0, s * 0.108, -0.025), (0.045, 0.014, 0.050), "Dark", 12, 8)
    # goggles
    rows_l, rows_f = [], []
    for i in range(7):
        z = lerp(-0.040, 0.038, i / 6)
        bulge = 0.012 * (1 - (2 * i / 6 - 1) ** 2)
        rows_l.append([Vector(((0.121 + bulge) * math.cos(a), 0.098 * math.sin(a), z + 0.004)) for a in [lerp(-1.02, 1.02, k / 16) for k in range(17)]])
    m.loft(rows_l, "Lens", closed=False)
    for edge in (rows_l[0], rows_l[-1]):
        m.tube(edge, 0.0085, "Dark", 6)
    m.tube([rows_l[i][0] for i in range(7)], 0.0085, "Dark", 6)
    m.tube([rows_l[i][-1] for i in range(7)], 0.0085, "Dark", 6)
    # lower face: neck warmer
    m.loft([[Vector((0.02 + math.cos(a) * rx, math.sin(a) * ry, z)) for a in [6.283 * k / 20 for k in range(20)]]
            for z, rx, ry in ((-0.155, 0.062, 0.064), (-0.105, 0.079, 0.072), (-0.055, 0.092, 0.079), (-0.03, 0.095, 0.082))], "Dark")
    return m


MODELS = {
    "trees": lambda: [spruce("SM_Spruce_A", 1, 13.5, 2.7, 0.93), spruce("SM_Spruce_B", 2, 9.5, 2.1, 0.96), spruce("SM_Spruce_C", 3, 17.0, 3.0, 0.88), spruce("SM_Spruce_D", 4, 5.0, 1.35, 0.98)],
    "rocks": lambda: [rock("SM_Rock_A", 1, (2.2, 1.6, 1.5)), rock("SM_Rock_B", 2, (3.6, 2.4, 2.8))],
    "course": lambda: [gate_slalom(), gate_panel("SM_GatePanelGS", 0.75, 1.05, 1.60, "ALPINE"), gate_panel("SM_GatePanelDH", 1.3, 0.95, 1.65, "ALPINE"), net(), ad_fence(), finish_arch(9.0), start_hut(), flag()],
    "resort": lambda: [chalet(), floodlight(), lift_pylon(), gondola(), spectator("SM_Fan_A", 1, "up"), spectator("SM_Fan_B", 2, "clap"), spectator("SM_Fan_C", 3, "down")],
    "gear": lambda: [ski(), boot(), ski_pole(), helmet()],
}


def preview(name, objs):
    """Contact sheet, so mistakes show before anything reaches Unreal."""
    sc = bpy.context.scene
    x = 0
    for o in objs:
        w = max(o.dimensions.x, o.dimensions.y) * 1.1
        o.rotation_euler.z = math.radians(-125 if name == "gear" else 200 if name == "course" else 25)
        o.location.x = x + w / 2
        x += w
    bpy.context.view_layer.update()
    h = max(o.dimensions.z for o in objs)
    lowest = min((o.matrix_world @ Vector(c)).z for o in objs for c in o.bound_box)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    cam.data.type, cam.data.ortho_scale = "ORTHO", max(x, h * 1.9) * 1.02
    cam.location, cam.rotation_euler = (x / 2, -100, lowest + h / 2 + 18), (math.radians(80), 0, 0)
    cam.data.clip_end = 500
    sc.camera = cam
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 3.5, (0.8, 0.3, -0.5)
    sc.collection.objects.link(sun)
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    bg = sc.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value, bg.inputs[1].default_value = (0.35, 0.48, 0.65, 1), 0.9
    sc.render.resolution_x, sc.render.resolution_y = 1500, 800
    sc.render.filepath = os.path.join(HERE, "out", "preview_" + name + ".png")
    sc.view_settings.view_transform = "Standard"
    bpy.ops.render.render(write_still=True)


args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else list(MODELS)
for group in args:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    objs = []
    for mesh in MODELS[group]():
        ob = mesh.build()
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        if mesh.name not in ("SM_Net",):
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="SELECT")
            if not mesh.name.startswith(("SM_Spruce", "SM_Flag", "SM_GatePanel")):
                bpy.ops.mesh.normals_make_consistent(inside=False)
            bpy.ops.object.mode_set(mode="OBJECT")
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, mesh.name + ".fbx"), use_selection=True, object_types={"MESH"},
                                 mesh_smooth_type="FACE", add_leaf_bones=False, bake_anim=False)
        print("MODEL", mesh.name, "tris", sum(len(p.vertices) - 2 for p in ob.data.polygons), "size", tuple(round(d, 2) for d in ob.dimensions))
        objs.append(ob)
    preview(group, objs)
