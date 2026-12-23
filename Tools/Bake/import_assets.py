"""Imports textures, models and sounds into /Game/Alpine and builds all materials.
   UnrealEditor-Cmd Alpine.uproject -run=pythonscript -script=Tools/Bake/import_assets.py
Set the environment variable ALPINE_ONLY to a list like "materials,models" to run just those steps."""
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
ONLY = os.environ.get("ALPINE_ONLY", "")
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty
CT = unreal.CustomMaterialOutputType


def log(*a):
    unreal.log("ALPINE " + " ".join(str(x) for x in a))


def struct(cls, **props):
    s = cls()
    for k, v in props.items():
        s.set_editor_property(k, v)
    return s


def run_import(files, dest, options=None):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.filename, t.destination_path = f, dest
        t.automated, t.replace_existing, t.save = True, True, False
        if options:
            t.options = options
        tasks.append(t)
    TOOLS.import_asset_tasks(tasks)


def listing(folder, ext):
    d = os.path.join(ROOT, folder)
    return [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith(ext)]


# ------------------------------------------------------------------ textures and sounds
def textures():
    files = listing("Tools/Art/out/textures", ".png")
    run_import(files, "/Game/Alpine/Textures")
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        tex = EAL.load_asset("/Game/Alpine/Textures/" + name)
        tex.set_editor_property("srgb", name.endswith("_D") or name in ("T_Puff", "T_Flake"))
        if name == "T_Groove_N" or name == "T_SnowMasks":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        elif name.endswith("_N"):
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        EAL.save_loaded_asset(tex)
    log("textures", len(files))


def sounds():
    files = listing("Tools/Audio/out", ".wav")
    run_import(files, "/Game/Alpine/Audio")
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        s = EAL.load_asset("/Game/Alpine/Audio/" + name)
        s.set_editor_property("looping", name in ("S_Wind", "S_Carve", "S_Skid", "S_Crowd", "S_Menu"))
        EAL.save_loaded_asset(s)
    log("sounds", len(files))


# ------------------------------------------------------------------ material helpers
class Mat:
    def __init__(self, name, **props):
        path = "/Game/Alpine/Materials/" + name
        if EAL.does_asset_exist(path):
            self.m = EAL.load_asset(path)
            MEL.delete_all_material_expressions(self.m)
        else:
            self.m = TOOLS.create_asset(name, "/Game/Alpine/Materials", unreal.Material, unreal.MaterialFactoryNew())
        for k, v in props.items():
            self.m.set_editor_property(k, v)
        self.y = 0

    def node(self, cls, **props):
        self.y += 90
        n = MEL.create_material_expression(self.m, getattr(unreal, "MaterialExpression" + cls), -900, self.y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def tex(self, name, kind=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR):
        return self.node("TextureObject", texture=EAL.load_asset("/Game/Alpine/Textures/" + name), sampler_type=kind)

    def scalar(self, name, v):
        return self.node("ScalarParameter", parameter_name=name, default_value=v)

    def color(self, name, c):
        return self.node("VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*c))

    def per_vertex(self, cls):
        """A value that only exists in the vertex shader, handed on to the pixels."""
        carry = self.node("VertexInterpolator")
        if not MEL.connect_material_expressions(self.node(cls), "", carry, ""):
            unreal.log_error("ALPINE could not interpolate " + cls)
        return carry

    def custom(self, code, inputs, out=CT.CMOT_FLOAT3, extra=()):
        n = self.node("Custom", code=code, output_type=out)
        n.set_editor_property("inputs", [struct(unreal.CustomInput, input_name=k) for k in inputs])
        n.set_editor_property("additional_outputs", [struct(unreal.CustomOutput, output_name=k, output_type=t) for k, t in extra])
        for k, src in inputs.items():
            node, pin = src if isinstance(src, tuple) else (src, "")
            if not MEL.connect_material_expressions(node, pin, n, k):
                unreal.log_error("ALPINE could not connect %s.%s" % (self.m.get_name(), k))
        return n

    def out(self, node, prop, pin=""):
        if not MEL.connect_material_property(node, pin, prop):
            unreal.log_error("ALPINE could not connect %s to %s" % (self.m.get_name(), prop))

    def done(self):
        MEL.layout_material_expressions(self.m)
        MEL.recompile_material(self.m)
        EAL.save_loaded_asset(self.m)
        log("material", self.m.get_name())
        return self.m


NORMAL_KIND = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
HELPERS = """
#define TAP(T, uv, s) Texture2DSampleGrad(T, T##Sampler, uv, DX.xy * (s), DY.xy * (s))
#define TAPS(T, uv, s) Texture2DSampleGrad(T, T##Sampler, uv, DX.yx * (s), DY.yx * (s))
"""

SNOW = HELPERS + """
float3 P = LWCToFloat(WP);
float3 C = LWCToFloat(Cam);
float3 N0 = normalize(Nrm);
float piste = VC.r, wear = VC.g, forest = VC.b, far = VA;
float dist = length(P - C);
float3 V = (C - P) / max(dist, 1);

float4 big = TAP(Masks, P.xy / 9000, 1.0 / 9000);
float4 mid = TAP(Masks, P.xy / 1300, 1.0 / 1300);

// groomed piste: corduroy, machine lanes and other people's tracks
float lanePos = P.y / 520 + (big.a - 0.5) * 0.12;
float lane = floor(lanePos), lf = frac(lanePos);
float seam = smoothstep(0.05, 0.0, min(lf, 1 - lf));
float2 cord = TAPS(Cord, P.yx / 420, 1.0 / 420).rg * 2 - 1;
float2 trk = TAPS(Tracks, P.yx / 1400, 1.0 / 1400).rg * 2 - 1;
float2 trk2 = TAPS(Tracks, P.yx / 900 + 0.37, 1.0 / 900).rg * 2 - 1;
float skied = saturate(0.25 + wear * 0.9 + (mid.r - 0.5) * 1.2);
float2 onPiste = cord.yx * 1.6 * saturate(1 - wear * 1.1) * saturate(1.15 - skied * 0.5) + trk.yx * 1.25 * skied + trk2.yx * 1.0 * wear;
onPiste += (TAP(Powder, P.xy / 700, 1.0 / 700).rg * 2 - 1) * 0.12;
onPiste.y += seam * 0.25 * (lf < 0.5 ? 1 : -1);

// untouched snow beside it
float2 offPiste = (TAP(Powder, P.xy / 420, 1.0 / 420).rg * 2 - 1) * 0.30 + (TAP(Powder, P.xy / 2600, 1.0 / 2600).rg * 2 - 1) * 0.55;
float2 farBumps = (TAP(RockN, P.xy / 30000, 1.0 / 30000).rg * 2 - 1) * 0.6 + (TAP(RockN, P.yx / 8200, 1.0 / 8200).gr * 2 - 1) * 0.35;
offPiste = lerp(offPiste, farBumps, far);
float3 N = normalize(N0 + float3(lerp(offPiste, onPiste, piste), 0));

float3 snow = float3(0.82, 0.855, 0.90) * lerp(1, 0.94 + 0.12 * big.r, 0.7);
float laneTint = frac(lane * 0.5) > 0.25 ? 1.03 : 0.95;
float3 groomed = snow * laneTint * (1 - 0.10 * seam) * (0.93 + 0.10 * mid.g) * (0.90 + 0.16 * big.a);
groomed = lerp(groomed, float3(0.50, 0.63, 0.80) * (0.88 + 0.24 * mid.r), wear * 0.75);
float3 col = lerp(snow, groomed, piste);
Rough = lerp(0.82, lerp(0.62, 0.30 + 0.25 * mid.r, wear), piste);
Spec = 0.35;

// sparkle: single crystals that catch the light from one angle only
float seed = TAP(Masks, P.xy / 210, 1.0 / 210).b;
float glint = seed > 0.02 ? step(0.955, frac(seed * 41 + dot(V, float3(23, 29, 19)))) : 0;
glint *= saturate(1 - dist / 2600);
Rough = lerp(Rough, 0.12, glint);
Spec = lerp(Spec, 1.0, glint);

// rock where it is too steep for snow to stay
float2 turned = float2(P.x * 0.82 + P.y * 0.57, P.y * 0.82 - P.x * 0.57);
float n1 = TAP(Masks, turned / 37000, 1.0 / 37000).a, n2 = TAP(Masks, P.yx / 131000, 1.0 / 131000).a, n3 = TAP(Masks, turned / 410000, 1.0 / 410000).a;
float side = abs(N0.x) > abs(N0.y) ? P.y : P.x;
float bands = TAP(Masks, float2(side / 210000, P.z / 27000), 1.0 / 60000).a;
float gully = TAP(Masks, float2(side / 34000, P.z / 150000), 1.0 / 50000).a * 0.6 + TAP(Masks, float2(side / 9000, P.z / 52000), 1.0 / 14000).a * 0.4;
float slope = 1 - N0.z;
float broken = (mid.r - 0.5) * 0.10 * (1 - far) + (big.a - 0.5) * 0.16 + (n1 - 0.5) * 0.06 + (n2 - 0.5) * 0.05 + ((gully - 0.5) * 0.30 + (bands - 0.5) * 0.12) * far;
float rockAmt = smoothstep(lerp(0.30, 0.19, far), lerp(0.42, 0.28, far), slope + broken) * (1 - piste);
if (rockAmt > 0.001)
{
	float s = lerp(900.0, 16000.0, far);
	float w = saturate((abs(N0.x) - abs(N0.y)) * 3 + 0.5);
	float2 ux = P.yz / s, uy = P.xz / s;
	float3 rc = lerp(Texture2DSampleGrad(RockD, RockDSampler, uy, DX.xz / s, DY.xz / s).rgb, Texture2DSampleGrad(RockD, RockDSampler, ux, DX.yz / s, DY.yz / s).rgb, w);
	float3 rn = lerp(Texture2DSampleGrad(RockN, RockNSampler, uy, DX.xz / s, DY.xz / s).rgb, Texture2DSampleGrad(RockN, RockNSampler, ux, DX.yz / s, DY.yz / s).rgb, w);
	float ledge = smoothstep(0.50, 0.66, rn.g + N0.z * 0.12); // snow caught on ledges
	rc = lerp(rc * float3(1.06, 1.0, 0.93) * lerp(0.8, 0.30, far) * (0.6 + 0.8 * n1), snow, ledge * lerp(0.8, 0.30, far));
	col = lerp(col, rc, rockAmt);
	N = normalize(N + float3((rn.r - 0.5) * lerp(0, 1, 1 - w), (rn.r - 0.5) * w, rn.g - 0.5) * rockAmt * lerp(0.9, 1.7, far));
	Rough = lerp(Rough, 0.86, rockAmt);
}

// distant forest, too far away for real trees
if (forest > 0.01)
{
	float stand = TAP(Masks, P.xy / 21000, 1.0 / 21000).r * 0.55 + TAP(Masks, P.xy / 4200, 1.0 / 4200).a * 0.45;
	// single trees at the edges of a stand, closed forest inside it
	float crown = TAP(Masks, P.xy / 7000, 1.0 / 7000).a * 0.6 + TAP(Masks, turned / 2600, 1.0 / 2600).a * 0.4;
	float f = smoothstep(0.22, 0.72, forest * 1.05 + (stand - 0.5) * 0.5 + (crown - 0.5) * 1.9) * smoothstep(0.0, 0.15, forest);
	col = lerp(col, lerp(float3(0.014, 0.026, 0.026), float3(0.13, 0.155, 0.18), smoothstep(0.54, 0.80, crown)) * (0.35 + 1.3 * n1) + float3(0.05, 0.06, 0.07) * smoothstep(0.45, 0.75, n2) * smoothstep(0.4, 0.7, n1), f * 0.96);
	N = normalize(N + float3(n1 - 0.5, crown - 0.5, 0) * 0.5 * f);
	Rough = lerp(Rough, 0.95, f);
	N = normalize(lerp(N, N0, f * 0.5));
}
NormalWS = N;
return col;
"""

SUIT = """
// p: bind-pose position, centimetres. x to the left, y forward, z up.
float3 p = P;
float ax = abs(p.x);
float3 navy = float3(0.010, 0.022, 0.075), red = float3(0.62, 0.012, 0.018), white = float3(0.80, 0.80, 0.82), black = float3(0.012, 0.012, 0.014), gold = float3(0.95, 0.36, 0.02);
float3 c = navy;
float arm = smoothstep(17, 19, ax) * step(85, p.z);
float torso = step(98, p.z) * (1 - arm);
float chevron = p.z + ax * 0.75;
if (torso > 0.5)
{
	c = red;
	if (chevron > 121 && chevron < 129) c = white;
	if (chevron > 131.5 && chevron < 134) c = gold;
	if (chevron < 118) c = navy;
	if (chevron > 116.2 && chevron < 118) c = white;
	if (ax > 13.5 && p.z < 128) c = black;
}
if (arm > 0.5)
{
	float along = ax * 0.8 - (p.z - 140) * 0.6;
	c = along < 31 ? red : navy;
	if (along > 31 && along < 34.5) c = white;
	if (along > 36 && along < 37.2) c = gold;
	if (along > 62) c = black;
}
if (p.z < 98)
{
	float side = p.x > 0 ? N.x : -N.x;
	if (side > 0.80) c = red;
	if (side > 0.72 && side <= 0.80) c = white;
	if (p.z < 60 && p.z > 47 && N.y > 0.2) c = black;
}
if (p.z > 150 && ax < 14) c = black;
Rough = 0.52;
return c;
"""


def materials():
    # ---- the mountain
    m = Mat("M_Snow", tangent_space_normal=False, used_with_nanite=True)
    wp = m.node("WorldPosition")
    n = m.custom(SNOW, {
        "WP": wp, "Cam": m.node("CameraPositionWS"), "Nrm": m.node("VertexNormalWS"), "VC": (m.node("VertexColor"), ""), "VA": (m.node("VertexColor"), "A"),
        "DX": m.custom("return ddx(LWCToFloat(WP));", {"WP": wp}), "DY": m.custom("return ddy(LWCToFloat(WP));", {"WP": wp}),
        "Cord": m.tex("T_Corduroy_N", NORMAL_KIND), "Tracks": m.tex("T_SkiTracks_N", NORMAL_KIND), "Powder": m.tex("T_Powder_N", NORMAL_KIND),
        "Masks": m.tex("T_SnowMasks"), "RockD": m.tex("T_Rock_D", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR), "RockN": m.tex("T_Rock_N", NORMAL_KIND),
    }, extra=[("NormalWS", CT.CMOT_FLOAT3), ("Rough", CT.CMOT_FLOAT1), ("Spec", CT.CMOT_FLOAT1)])
    m.out(n, MP.MP_BASE_COLOR, "return")
    m.out(n, MP.MP_NORMAL, "NormalWS")
    m.out(n, MP.MP_ROUGHNESS, "Rough")
    m.out(n, MP.MP_SPECULAR, "Spec")
    m.done()

    # ---- props share one simple surface
    m = Mat("M_Prop", used_with_nanite=True, used_with_instanced_static_meshes=True)
    m.out(m.color("Color", (0.5, 0.5, 0.5, 1)), MP.MP_BASE_COLOR)
    m.out(m.scalar("Roughness", 0.5), MP.MP_ROUGHNESS)
    m.out(m.scalar("Metallic", 0), MP.MP_METALLIC)
    glow = m.custom("return C.rgb * G;", {"C": m.color("GlowColor", (1, 1, 1, 1)), "G": m.scalar("Glow", 0)})
    m.out(glow, MP.MP_EMISSIVE_COLOR)
    prop = m.done()

    m = Mat("M_PropCloth", two_sided=True, used_with_nanite=True, used_with_instanced_static_meshes=True)
    pick = m.custom("""
float3 pal[9] = { float3(.62,.03,.03), float3(.02,.10,.42), float3(.85,.42,.02), float3(.03,.28,.20), float3(.70,.70,.72), float3(.03,.03,.04), float3(.45,.05,.28), float3(.04,.35,.55), float3(.78,.62,.05) };
return lerp(C.rgb, pal[(int)(frac(R * 7.31 + S) * 8.99)], Vary);""", {"C": m.color("Color", (0.5, 0.5, 0.5, 1)), "R": m.node("PerInstanceRandom"), "S": m.scalar("Shift", 0), "Vary": m.scalar("Vary", 0)})
    m.out(pick, MP.MP_BASE_COLOR)
    m.out(m.scalar("Roughness", 0.75), MP.MP_ROUGHNESS)
    cloth = m.done()

    m = Mat("M_Needles", two_sided=True, used_with_nanite=True, used_with_instanced_static_meshes=True)
    tint = m.custom("return lerp(float3(0.016,0.040,0.024), float3(0.034,0.062,0.030), R) * (0.75 + 0.5 * frac(R * 5.7));", {"R": m.node("PerInstanceRandom")})
    dusted = m.custom("return lerp(Tint, float3(0.74, 0.79, 0.86), smoothstep(0.38, 0.80, N.z + (R - 0.5) * 0.25) * Snow);", {"Tint": tint, "N": m.node("PixelNormalWS"), "R": m.node("PerInstanceRandom"), "Snow": m.scalar("Snow", 0.85)})
    m.out(dusted, MP.MP_BASE_COLOR)
    m.out(m.scalar("Roughness", 0.8), MP.MP_ROUGHNESS)
    m.out(m.scalar("Specular", 0.2), MP.MP_SPECULAR)
    needles = m.done()

    m = Mat("M_SnowCap", used_with_nanite=True, used_with_instanced_static_meshes=True)
    m.out(m.color("Color", (0.82, 0.86, 0.91, 1)), MP.MP_BASE_COLOR)
    m.out(m.scalar("Roughness", 0.8), MP.MP_ROUGHNESS)
    m.out(m.scalar("Specular", 0.3), MP.MP_SPECULAR)
    cap = m.done()

    m = Mat("M_Net", two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED, used_with_instanced_static_meshes=True)
    mesh = m.custom("""
float2 q = abs(frac(UV * 5) - 0.5);
float thread = 0.10;
float solid = max(smoothstep(0.5 - thread, 0.5 - thread + 0.02, q.x), smoothstep(0.5 - thread, 0.5 - thread + 0.02, q.y));
float d = length(LWCToFloat(WP) - LWCToFloat(Cam));
float cover = lerp(solid, 0.36, saturate((d - 700) / 1200));
float2 px = Parameters.SvPosition.xy + View.StateFrameIndexMod8 * float2(5.588, 3.11);
return cover - frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715)))) + 0.5;""", {"UV": m.node("TextureCoordinate"), "WP": m.node("WorldPosition"), "Cam": m.node("CameraPositionWS")}, CT.CMOT_FLOAT1)
    m.out(mesh, MP.MP_OPACITY_MASK)
    m.out(m.color("Color", (0.72, 0.03, 0.015, 1)), MP.MP_BASE_COLOR)
    m.out(m.scalar("Roughness", 0.7), MP.MP_ROUGHNESS)
    net = m.done()

    # ---- skier
    m = Mat("M_RaceSuit", used_with_skeletal_mesh=True)
    n = m.custom(SUIT, {"P": m.per_vertex("PreSkinnedPosition"), "N": m.per_vertex("PreSkinnedNormal")}, extra=[("Rough", CT.CMOT_FLOAT1)])
    m.out(n, MP.MP_BASE_COLOR, "return")
    m.out(n, MP.MP_ROUGHNESS, "Rough")
    m.done()

    # Dithered, not translucent: the ghost keeps its own motion vectors, or the upscaler smears it into the snow behind.
    m = Mat("M_Ghost", blend_mode=unreal.BlendMode.BLEND_MASKED, dither_opacity_mask=True, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, used_with_skeletal_mesh=True)
    fres = m.custom("float f = pow(1 - saturate(dot(normalize(N), normalize(V))), 2.2); Alpha = saturate((0.72 + 0.28 * f) * O * saturate((D - 150) / 350)); return lerp(C.rgb, float3(0.10, 0.55, 1.0), f * 0.7) * (0.8 + 0.9 * f) * B;",
                    {"N": m.node("PixelNormalWS"), "V": m.node("CameraVectorWS"), "D": m.node("PixelDepth"), "C": m.color("Color", (0.012, 0.16, 0.85, 1)), "B": m.scalar("Brightness", 1.4), "O": m.scalar("Opacity", 1)},
                    extra=[("Alpha", CT.CMOT_FLOAT1)])
    m.out(fres, MP.MP_EMISSIVE_COLOR, "return")
    m.out(fres, MP.MP_OPACITY_MASK, "Alpha")
    m.done()

    # ---- effects
    soft = unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL
    m = Mat("M_SnowPuff", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, used_with_instanced_static_meshes=True)
    puff = m.node("TextureSample", texture=EAL.load_asset("/Game/Alpine/Textures/T_Puff"))
    data = m.node("PerInstanceCustomData", data_index=0, const_default_value=1.0)
    fade = m.node("DepthFade", fade_distance_default=30.0)
    MEL.connect_material_expressions(m.custom("return saturate(A * D * 0.85);", {"A": (puff, "A"), "D": data}, CT.CMOT_FLOAT1), "", fade, "Opacity")
    m.out(fade, MP.MP_OPACITY)
    m.out(m.color("Color", (2.2, 2.25, 2.35, 1)), MP.MP_EMISSIVE_COLOR)
    m.done()

    m = Mat("M_SkiGroove", blend_mode=unreal.BlendMode.BLEND_MASKED)
    g = m.custom("""
float4 t = Texture2DSample(T, TSampler, UV);
float2 xy = t.rg * 2 - 1;
Nrm = float3(xy, sqrt(saturate(1 - dot(xy, xy))));
float2 px = Parameters.SvPosition.xy + View.StateFrameIndexMod8 * float2(5.588, 3.11);
Mask = t.a * A - frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715)))) + 0.5;
return lerp(float3(0.80, 0.84, 0.90), float3(0.56, 0.66, 0.79), t.a);""",
                 {"T": m.tex("T_Groove_N"), "UV": m.node("TextureCoordinate"), "A": (m.node("VertexColor"), "A")}, extra=[("Nrm", CT.CMOT_FLOAT3), ("Mask", CT.CMOT_FLOAT1)])
    m.out(g, MP.MP_BASE_COLOR, "return")
    m.out(g, MP.MP_NORMAL, "Nrm")
    m.out(g, MP.MP_OPACITY_MASK, "Mask")
    m.out(m.scalar("Roughness", 0.45), MP.MP_ROUGHNESS)
    m.done()

    # Flakes live in a box that wraps around the camera. UV1 and UV2 hold each flake's home position and a random number.
    m = Mat("M_Snowfall", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True, translucency_lighting_mode=soft)
    wpo = m.custom("""
float3 C = LWCToFloat(Cam);
float size = 2600;
float3 home = float3(A.x, A.y, B.x);
float3 drift = Wind.xyz * T + float3(sin(T * 1.3 + B.y * 40), cos(T * 1.1 + B.y * 57), 0) * 22;
float3 rel = (frac(home + (drift - C) / size) - 0.5) * size;
float2 q = UV - 0.5;
float s = Size * (0.6 + 0.8 * B.y);
float3 right = float3(View.ViewToTranslatedWorld[0].xyz), up = float3(View.ViewToTranslatedWorld[1].xyz);
return C + rel + (right * q.x + up * q.y) * s - LWCToFloat(WP);""",
                   {"Cam": m.node("CameraPositionWS"), "WP": m.node("WorldPosition"), "T": m.node("Time"), "UV": m.node("TextureCoordinate", coordinate_index=0),
                    "A": m.node("TextureCoordinate", coordinate_index=1), "B": m.node("TextureCoordinate", coordinate_index=2),
                    "Wind": m.color("Wind", (160, 60, -130, 0)), "Size": m.scalar("Size", 3.0)})
    m.out(wpo, MP.MP_WORLD_POSITION_OFFSET)
    m.out(m.custom("return pow(saturate(1.05 - 2 * length(UV - 0.5)), 1.2) * O * saturate((D - 60) / 200) * saturate((1300 - D) / 400);", {"UV": m.node("TextureCoordinate", coordinate_index=0), "O": m.scalar("Opacity", 0.7), "D": m.node("PixelDepth")}, CT.CMOT_FLOAT1), MP.MP_OPACITY)
    m.out(m.color("Color", (0.95, 0.97, 1, 1)), MP.MP_BASE_COLOR)
    fall = m.done()

    m = Mat("M_NightSky", shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, is_sky=True)
    sky = m.custom("""
float3 d = -normalize(V);
float up = saturate(d.z);
float3 c = lerp(float3(0.020, 0.036, 0.075), float3(0.0022, 0.0045, 0.014), pow(up, 0.45));
c += float3(0.030, 0.026, 0.030) * exp(-up * 14); // glow of the valley
float3 g = d * 150;
float3 cell = floor(g);
float h = frac(sin(dot(cell, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float3 o = frac(float3(h * 91.7, h * 47.3, h * 23.1)) * 0.6 + 0.2;
float star = smoothstep(0.16, 0.0, length(frac(g) - o)) * step(0.962, h) * smoothstep(0.02, 0.25, up);
c += star * lerp(float3(0.7, 0.8, 1), float3(1, 0.9, 0.75), frac(h * 311)) * (0.15 + 1.3 * pow(frac(h * 173), 4));
return c * B;""", {"V": m.node("CameraVectorWS"), "B": m.scalar("Brightness", 1.0)})
    m.out(sky, MP.MP_EMISSIVE_COLOR)
    m.done()

    # ---- one instance per material slot used by the models
    def inst(name, parent, color=None, vectors=None, **scalars):
        path = "/Game/Alpine/Materials/MI_" + name
        mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset("MI_" + name, "/Game/Alpine/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, parent)
        if color:
            MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*color, 1))
        for k, v in (vectors or {}).items():
            MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
        for k, v in scalars.items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        MEL.update_material_instance(mi)
        EAL.save_loaded_asset(mi)

    inst("Needles", needles); inst("SnowCap", cap); inst("Net", net)
    inst("Bark", prop, (0.055, 0.036, 0.024), Roughness=0.9)
    inst("GateRed", cloth, (0.70, 0.012, 0.014), Roughness=0.55)
    inst("GateBlue", cloth, (0.012, 0.075, 0.62), Roughness=0.55)
    inst("GateColor", cloth, (0.70, 0.012, 0.014), Roughness=0.55)
    inst("White", prop, (0.80, 0.80, 0.80), Roughness=0.5)
    inst("Dark", prop, (0.014, 0.014, 0.016), Roughness=0.45)
    inst("Rubber", prop, (0.02, 0.02, 0.02), Roughness=0.8)
    inst("Cable", prop, (0.02, 0.02, 0.02), Roughness=0.6)
    inst("Steel", prop, (0.42, 0.44, 0.47), Roughness=0.38, Metallic=0.9)
    inst("SkiTop", prop, (0.70, 0.02, 0.015), Roughness=0.18)
    inst("SkiBase", prop, (0.02, 0.02, 0.025), Roughness=0.3)
    inst("Boot", prop, (0.78, 0.79, 0.80), Roughness=0.22)
    inst("Accent", prop, (0.90, 0.24, 0.012), Roughness=0.35)
    inst("Helmet", prop, (0.80, 0.81, 0.83), Roughness=0.12)
    inst("Lens", prop, (0.75, 0.20, 0.03), Roughness=0.06, Metallic=1.0)
    inst("Wood", prop, (0.17, 0.082, 0.036), Roughness=0.8)
    inst("WoodDark", prop, (0.055, 0.027, 0.014), Roughness=0.8)
    inst("Window", prop, (0.10, 0.07, 0.04), {"GlowColor": (1.0, 0.52, 0.16, 1)}, Roughness=0.2, Glow=1.2)
    inst("Lamp", prop, (0.9, 0.9, 0.9), {"GlowColor": (0.86, 0.93, 1.0, 1)}, Roughness=0.3, Glow=0.0)
    inst("LampOn", prop, (0.9, 0.9, 0.9), {"GlowColor": (0.86, 0.93, 1.0, 1)}, Roughness=0.3, Glow=60.0)
    inst("Banner", prop, (0.008, 0.045, 0.24), Roughness=0.5)
    inst("Rock", prop, (0.13, 0.12, 0.115), Roughness=0.9)
    inst("Glass", prop, (0.02, 0.035, 0.05), Roughness=0.05, Metallic=0.6)
    inst("Skin", prop, (0.52, 0.30, 0.21), Roughness=0.6)
    inst("Pants", cloth, (0.03, 0.03, 0.05), Roughness=0.8)
    inst("Jacket", cloth, (0.1, 0.3, 0.6), Vary=1.0, Roughness=0.7)
    inst("Hat", cloth, (0.6, 0.4, 0.05), Vary=1.0, Shift=0.41, Roughness=0.9)
    inst("SnowfallNight", fall, None, {"Wind": (120, 90, -165, 0)}, Size=3.6, Opacity=0.85)
    inst("SnowfallDay", fall, None, {"Wind": (260, 120, -45, 0)}, Size=2.0, Opacity=0.35)


# ------------------------------------------------------------------ models
def models():
    ui = unreal.FbxImportUI()
    ui.import_mesh, ui.import_as_skeletal, ui.import_materials, ui.import_textures, ui.import_animations = True, False, False, False, False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = ui.static_mesh_import_data
    d.combine_meshes, d.auto_generate_collision, d.generate_lightmap_u_vs, d.remove_degenerates = True, False, False, False
    files = listing("Tools/Art/out/models", ".fbx")
    run_import(files, "/Game/Alpine/Meshes", ui)
    no_nanite = ("SM_Ski", "SM_Boot", "SM_SkiPole", "SM_Helmet", "SM_GatePole", "SM_GatePanelGS", "SM_GatePanelDH", "SM_Net", "SM_AdBoard", "SM_Flag")
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        mesh = EAL.load_asset("/Game/Alpine/Meshes/" + name)
        if not mesh:
            unreal.log_error("ALPINE missing mesh " + name)
            continue
        slots = []
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            slot = str(sm.get_editor_property("material_slot_name"))
            slots.append(slot)
            mi = EAL.load_asset("/Game/Alpine/Materials/MI_" + slot) if EAL.does_asset_exist("/Game/Alpine/Materials/MI_" + slot) else None
            if mi:
                mesh.set_material(i, mi)
            else:
                unreal.log_error("ALPINE %s has unknown material slot %s" % (name, slot))
        unreal.AlpineBakeLibrary.set_nanite(mesh, name not in no_nanite)
        EAL.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        log("mesh", name, slots, "min", [round(v) for v in (b.min.x, b.min.y, b.min.z)], "max", [round(v) for v in (b.max.x, b.max.y, b.max.z)])


for step in (textures, sounds, materials, models):
    if not ONLY or step.__name__ in ONLY.split(","):
        step()
log("import finished")
