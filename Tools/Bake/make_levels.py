"""Builds the three race levels: bakes the mountain, then places light, sky, fog and the course.

    powershell -File Tools\\ue-python.ps1 Tools\\Bake\\make_levels.py

Environment variables narrow it down:
    ALPINE_TRACKS=Sonnenhang,Nachtfalke   only these tracks
    ALPINE_KEEP_MESHES=1                  reuse the baked mountain, redo only the level (fast; use it to tune light)

Only actors placed by this script are replaced. Anything you add to a level yourself stays.
"""
import json
import os
import unreal

EAL = unreal.EditorAssetLibrary
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
KEEP = os.environ.get("ALPINE_KEEP_MESHES", "") != ""
ONLY = [t for t in os.environ.get("ALPINE_TRACKS", "").split(",") if t]
V, R, C = unreal.Vector, unreal.Rotator, unreal.LinearColor

LOOKS = {
    # Clear winter noon: strong side light so the groomed snow shows its texture.
    "Sonnenhang": dict(
        track=unreal.AlpineTrack.GIANT_SLALOM, night=False,
        sun=dict(pitch=-26, yaw=86, lux=12.0, kelvin=5600, angle=0.6),
        sky_light=1.0, exposure=-1.5, spray=(2.15, 2.25, 2.45), fog=dict(density=0.0015, falloff=0.018, color=(0.30, 0.46, 0.72), start=9000, opacity=0.86),
        clouds=dict(bottom=6.5, height=5, scale=0.35), rayleigh=1.0, mie=0.6,
        grade=dict(saturation=1.08, contrast=1.10, kelvin=6150, bloom=0.45, vignette=0.28)),
    # Golden hour: the sun hangs low over the valley, straight ahead.
    "Adlerhorst": dict(
        track=unreal.AlpineTrack.DOWNHILL, night=False,
        sun=dict(pitch=-10.5, yaw=147, lux=14.0, kelvin=4100, angle=1.0),
        sky_light=1.6, sky_tint=(1.42, 0.93, 1.06), exposure=-1.65, spray=(2.35, 2.0, 1.75), fog=dict(density=0.0018, falloff=0.012, color=(0.74, 0.40, 0.40), start=9000, opacity=0.8),
        clouds=dict(bottom=8.0, height=4, scale=0.45), rayleigh=1.0, mie=2.2,
        grade=dict(saturation=1.05, contrast=1.08, kelvin=6000, bloom=0.75, vignette=0.34)),
    # Night: a faint moon, and floodlights that do the real work.
    "Nachtfalke": dict(
        track=unreal.AlpineTrack.NIGHT_SLALOM, night=True,
        sun=dict(pitch=-42, yaw=-60, lux=0.10, kelvin=8500, angle=0.6),
        sky_light=1.6, exposure=-0.3, spray=(1.3, 1.45, 1.75), fog=dict(density=0.012, falloff=0.05, color=(0.010, 0.018, 0.045), start=0, opacity=0.9),
        clouds=None, rayleigh=1.0, mie=1.0,
        grade=dict(saturation=1.05, contrast=1.06, kelvin=6500, bloom=0.9, vignette=0.4)),
}


def log(*a):
    unreal.log("ALPINE " + " ".join(str(x) for x in a))


def props(obj, **values):
    for k, v in values.items():
        try:
            obj.set_editor_property(k, v)
        except Exception as e:
            unreal.log_error("ALPINE %s.%s: %s" % (obj.get_class().get_name(), k, str(e).splitlines()[0]))


levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def spawn(cls, label, where=None, rot=None, folder="Light"):
    a = unreal.AlpineBakeLibrary.place(cls, where or V(0, 0, 0), rot or R(0, 0, 0), label, folder)
    if not a:
        raise RuntimeError("could not place " + label)
    return a


def spawn_mesh(mesh, label, where, folder):
    a = spawn(unreal.StaticMeshActor, label, where, folder=folder)
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return a, c


def bake(key, look):
    note = "%s/Tools/Bake/out/%s.json" % (ROOT, key)
    folder = "/Game/Alpine/Mountains/" + key
    if KEEP and os.path.exists(note):
        with open(note) as f:
            return [(EAL.load_asset(p), V(*o)) for p, o in json.load(f)]
    chunks = unreal.AlpineBakeLibrary.bake_mountain(look["track"], folder, EAL.load_asset("/Game/Alpine/Materials/M_Snow"))
    out = [(c.get_editor_property("mesh"), c.get_editor_property("origin")) for c in chunks]
    os.makedirs(os.path.dirname(note), exist_ok=True)
    with open(note, "w") as f:
        json.dump([(m.get_path_name(), (o.x, o.y, o.z)) for m, o in out], f)
    log(key, "baked", len(out), "pieces,", sum(m.get_num_triangles(0) for m, _ in out), "fallback triangles")
    return out


def build(key, look):
    path = "/Game/Alpine/Maps/L_" + key
    pieces = bake(key, look)
    if not (levels.load_level(path) if EAL.does_asset_exist(path) else levels.new_level(path)):
        raise RuntimeError("could not open " + path)
    unreal.AlpineBakeLibrary.clear_placed()

    for mesh, origin in pieces:
        a, c = spawn_mesh(mesh, mesh.get_name(), origin, "Mountain")

        if mesh.get_name().endswith("_Range"):
            props(c, cast_shadow=not look["night"], affect_distance_field_lighting=False)

    s = look["sun"]
    sun = spawn(unreal.DirectionalLight, "Moon" if look["night"] else "Sun", V(0, 0, 20000), R(0, s["pitch"], s["yaw"]))
    c = sun.get_component_by_class(unreal.DirectionalLightComponent)
    props(c, mobility=unreal.ComponentMobility.MOVABLE, intensity=s["lux"], use_temperature=True, temperature=s["kelvin"], light_source_angle=s["angle"],
          atmosphere_sun_light=True, dynamic_shadow_distance_movable_light=60000.0, cast_cloud_shadows=False, volumetric_scattering_intensity=1.0,
          light_shaft_override_direction=V(0, 0, 0), enable_light_shaft_bloom=False)

    sky = spawn(unreal.SkyAtmosphere, "Atmosphere")
    props(sky.get_component_by_class(unreal.SkyAtmosphereComponent), rayleigh_scattering_scale=0.0331 * look["rayleigh"], mie_scattering_scale=0.003996 * look["mie"],
          sky_luminance_factor=C(*look.get("sky_tint", (1, 1, 1)), 1))
    light = spawn(unreal.SkyLight, "Sky light", V(0, 0, 15000))
    props(light.get_component_by_class(unreal.SkyLightComponent), mobility=unreal.ComponentMobility.MOVABLE, real_time_capture=True, intensity=look["sky_light"], lower_hemisphere_is_black=False)

    f = look["fog"]
    fog = spawn(unreal.ExponentialHeightFog, "Haze", V(0, 0, 0))
    props(fog.get_component_by_class(unreal.ExponentialHeightFogComponent), fog_density=f["density"], fog_height_falloff=f["falloff"], fog_max_opacity=f["opacity"], fog_cutoff_distance=2000000.0, start_distance=f["start"],
          fog_inscattering_luminance=C(*f["color"], 1), enable_volumetric_fog=look["night"], volumetric_fog_scattering_distribution=0.45,
          volumetric_fog_albedo=unreal.Color(r=235, g=240, b=255, a=255), volumetric_fog_distance=9000.0, volumetric_fog_extinction_scale=1.4)

    if look["clouds"]:
        k = look["clouds"]
        cloud = spawn(unreal.VolumetricCloud, "Clouds")
        props(cloud.get_component_by_class(unreal.VolumetricCloudComponent), layer_bottom_altitude=k["bottom"], layer_height=k["height"], view_sample_count_scale=k["scale"], shadow_view_sample_count_scale=0.3, reflection_view_sample_count_scale_value=0.3)
    if look["night"]:
        dome, c = spawn_mesh(EAL.load_asset("/Engine/BasicShapes/Sphere"), "Stars", V(20000, 0, 0), "Light")
        dome.set_actor_scale3d(V(60000, 60000, 60000))
        c.set_material(0, EAL.load_asset("/Game/Alpine/Materials/M_NightSky"))
        props(c, cast_shadow=False, affect_distance_field_lighting=False)

    g = look["grade"]
    volume = spawn(unreal.PostProcessVolume, "Camera look")
    pp = unreal.PostProcessSettings()

    def look_at(**values):
        for k, v in values.items():
            props(pp, **{"override_" + k: True, k: v})
    look_at(auto_exposure_method=unreal.AutoExposureMethod.AEM_MANUAL, auto_exposure_apply_physical_camera_exposure=False, auto_exposure_bias=look["exposure"],
            color_saturation=unreal.Vector4(g["saturation"], g["saturation"], g["saturation"], 1), color_contrast=unreal.Vector4(g["contrast"], g["contrast"], g["contrast"], 1),
            white_temp=g["kelvin"], bloom_intensity=g["bloom"], vignette_intensity=g["vignette"], motion_blur_amount=0.32, motion_blur_max=3.0,
            local_exposure_highlight_contrast_scale=1.0, local_exposure_shadow_contrast_scale=0.8, lens_flare_intensity=0.0)
    props(volume, settings=pp, unbound=True)

    course = spawn(unreal.AlpineCourse, "Course", folder="")
    props(course, track_id=look["track"], night=look["night"], spray_color=C(*look["spray"], 1))
    course.rebuild()
    counts = {}
    for c in course.get_components_by_class(unreal.InstancedStaticMeshComponent):
        counts[c.static_mesh.get_name()] = c.get_instance_count()
    log(key, "course", counts)
    if not levels.save_current_level():
        raise RuntimeError("could not save " + path)
    log(key, "saved", path)


if not (KEEP and EAL.does_asset_exist("/Game/Alpine/Meshes/SM_Snowfall")):
    unreal.AlpineBakeLibrary.bake_snowfall("/Game/Alpine/Meshes", EAL.load_asset("/Game/Alpine/Materials/MI_SnowfallDay"), 2600)
for key, look in LOOKS.items():
    if not ONLY or key in ONLY:
        build(key, look)
