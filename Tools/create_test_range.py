"""
create_test_range.py  --  Lumen AC-130 Lighting, Task 2 + Task 3 (Pass 1 graybox polish)
Builds Content/AC130/Maps/L_AC130_TestRange.umap : NEUTRAL GRAYBOX ONLY.
Plain matte neutral-gray materials only, no stylised lighting, no thermal/NVG, no art-direction calls.

Run (UE 5.9). The map is the project's EditorStartupMap, so open a different map at launch or the umap is file-locked:
  UnrealEditor-Cmd.exe AC130.uproject /Engine/Maps/Entry -ExecutePythonScript=Tools/create_test_range.py -unattended -nop4 -nosplash -NullRHI

Units: Unreal cm. BasicShapes/Cube = 100^3 cm centred on pivot, Plane = 100x100 cm.
Orbit geometry comes from Source/AC130 AAC130GunshipPawn defaults:
  radius 100000 cm, altitude 100000 cm, angle starts at 0 deg, FOV 60 (min 10 / max 90),
  orbit centre (0,0,0), camera looks at centre.
"""
import json
import math
import os
import traceback

import unreal

MAP_DIR = "/Game/AC130/Maps"
MAP_NAME = "L_AC130_TestRange"
MAP_PATH = MAP_DIR + "/" + MAP_NAME
GAMEMODE_PATH = "/Script/AC130.AC130GameMode"
CUBE = "/Engine/BasicShapes/Cube.Cube"
PLANE = "/Engine/BasicShapes/Plane.Plane"

# ---- orbit defaults mirrored from C++ (AC130OrbitDefaults) -------------------
ORBIT_RADIUS = 100000.0
ORBIT_ALT = 100000.0
DEFAULT_FOV = 60.0
MIN_FOV = 10.0

# ---- ground ------------------------------------------------------------------
# Requested ~1 km x 1 km. The real orbit camera sits 1 km out and pitches -45 deg with a
# 60 deg FOV, so its view reaches ~3.7 km past the origin: a 1 km plane would show void.
# So: 6 km x 6 km plane + a 1 km x 1 km reference square marked on it.
GROUND_SIZE_CM = 600000.0
REF_SQUARE_CM = 100000.0

# ---- neutral daylight + fixed exposure ---------------------------------------
SUN_LUX = 100000.0               # physical clear-day sun, consistent with fixed EV100 below
# Pass 1 polish: sun azimuth moved to cross-light all four bookmarks.
# Horizontal travel dir for Yaw=115 is (-0.42, +0.91): ~65 deg off the X axis seen by cams 01/03 and ~70 deg off cam 04's 45 deg sightline.
# (Yaw=-115 would travel almost exactly against cam 04's view, i.e. backlight it, so +115 is used.)
SUN_ROT = (-42.0, 115.0, 0.0)    # pitch, yaw, roll
# AEM_MANUAL with physical camera: EV100 = log2(N^2 / t * 100 / ISO).
# Pass 0 was f/16, 1/100 s, ISO 100 = EV100 14.64. Pass 1: +1.75 stops brighter = EV100 12.89, done by shutter 1/29.68 s.
# (auto_exposure_bias stays 0 so the stops are not double counted.)
EXPOSURE_STOPS_BRIGHTER = 1.75
FSTOP, ISO = 16.0, 100.0
SHUTTER_DENOM = 100.0 / (2.0 ** EXPOSURE_STOPS_BRIGHTER)
EXPOSURE_BIAS = 0.0
EV100 = math.log(FSTOP * FSTOP * SHUTTER_DENOM * 100.0 / ISO, 2)

# ---- neutral matte materials (linear BaseColor) -------------------------------
MAT_DIR = "/Game/AC130/Materials/Graybox"
MASTER = "M_Graybox_Matte"
GRAYS = {   # instance name -> linear gray
    "MI_Graybox_Ground": 0.13,
    "MI_Graybox_RefStrip": 0.22,
    "MI_Graybox_Pad": 0.24,
    "MI_Graybox_Wall": 0.34,
    "MI_Graybox_Building": 0.54,
    "MI_Graybox_Mast": 0.70,
    "MI_Graybox_Vehicle": 0.06,
}

RESULT = {"status": "FAIL", "errors": [], "bookmarks": [], "materials": {}, "assignments": {}, "actors": 0, "ev100": EV100, "shutter_denom": SHUTTER_DENOM, "sun_rot_pyr": list(SUN_ROT)}


def say(msg):
    print("AC130_INFO: " + str(msg))


def warn(msg):
    unreal.log_warning("AC130_WARN: " + str(msg))


def need(cond, msg):
    if not cond:
        raise RuntimeError(msg)


def setp(obj, name, value, required=True):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as exc:  # noqa
        if required:
            raise RuntimeError("set_editor_property(%s) failed on %s: %s" % (name, obj.get_name() if hasattr(obj, "get_name") else obj, exc))
        warn("optional property %s not set: %s" % (name, exc))
        return False


def vec(x, y, z):
    return unreal.Vector(x=float(x), y=float(y), z=float(z))


def rot(pitch, yaw, roll=0.0):
    return unreal.Rotator(roll=float(roll), pitch=float(pitch), yaw=float(yaw))


def look_at(loc, target=(0.0, 0.0, 0.0)):
    dx, dy, dz = target[0] - loc[0], target[1] - loc[1], target[2] - loc[2]
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    return pitch, yaw


def main():
    say("engine version: %s" % unreal.SystemLibrary.get_engine_version())
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    need(les and eas and ues, "editor subsystems unavailable")

    content_dir = unreal.Paths.project_content_dir()
    maps_disk = os.path.join(content_dir, "AC130", "Maps")
    os.makedirs(maps_disk, exist_ok=True)
    umap_disk = os.path.join(maps_disk, MAP_NAME + ".umap")
    if os.path.exists(umap_disk):
        say("removing previous generated map " + umap_disk)
        os.remove(umap_disk)

    # ---- assets / classes (fail early) ---------------------------------------
    cube = unreal.load_asset(CUBE)
    plane = unreal.load_asset(PLANE)
    need(cube is not None, "could not load " + CUBE)
    need(plane is not None, "could not load " + PLANE)
    gm_class = None
    try:
        gm_class = unreal.load_class(None, GAMEMODE_PATH)
    except Exception as exc:  # noqa
        warn("load_class failed: %s" % exc)
    if gm_class is None and hasattr(unreal, "AC130GameMode"):
        gm_class = unreal.AC130GameMode.static_class()
    need(gm_class is not None, "could not load GameMode class " + GAMEMODE_PATH + " (is the AC130 module built?)")
    say("GameMode class: %s" % gm_class.get_name())

    # ---- materials (before the level; saved on their own) ------------------------
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary
    at = unreal.AssetToolsHelpers.get_asset_tools()
    eal.make_directory(MAT_DIR)
    master_path = MAT_DIR + "/" + MASTER
    if eal.does_asset_exist(master_path):
        need(eal.delete_asset(master_path), "could not delete old " + master_path)
    master = at.create_asset(MASTER, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    need(master is not None, "could not create " + master_path)
    col = mel.create_material_expression(master, unreal.MaterialExpressionVectorParameter, -600, -200)
    setp(col, "parameter_name", "BaseColor")
    setp(col, "default_value", unreal.LinearColor(r=0.5, g=0.5, b=0.5, a=1.0))
    need(mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR), "BaseColor connect failed")
    for yy, (prop, val) in enumerate(((unreal.MaterialProperty.MP_ROUGHNESS, 0.9),
                                      (unreal.MaterialProperty.MP_METALLIC, 0.0),
                                      (unreal.MaterialProperty.MP_SPECULAR, 0.1))):
        k = mel.create_material_expression(master, unreal.MaterialExpressionConstant, -600, 100 + 150 * yy)
        setp(k, "r", val)
        need(mel.connect_material_property(k, "", prop), "connect failed for %s" % prop)
    mel.recompile_material(master)
    need(eal.save_asset(master_path, False), "save failed " + master_path)
    say("master material saved: " + master_path + " (BaseColor param, Roughness 0.9, Metallic 0.0, Specular 0.1)")
    mis = {}
    for mi_name, g in GRAYS.items():
        mp = MAT_DIR + "/" + mi_name
        if eal.does_asset_exist(mp):
            need(eal.delete_asset(mp), "could not delete old " + mp)
        mi = at.create_asset(mi_name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        need(mi is not None, "could not create " + mp)
        try:
            mel.set_material_instance_parent(mi, master)
        except Exception as exc:  # noqa
            warn("set_material_instance_parent: %s -> using parent property" % exc)
            setp(mi, "parent", master)
        mel.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(r=g, g=g, b=g, a=1.0))
        try:
            mel.update_material_instance(mi)
        except Exception as exc:  # noqa
            warn("update_material_instance: %s" % exc)
        try:
            back = mel.get_material_instance_vector_parameter_value(mi, "BaseColor")
            ok_rb = abs(back.r - g) < 1e-4
        except Exception as exc:  # noqa
            warn("readback unavailable: %s" % exc)
            ok_rb = True
        need(ok_rb, "BaseColor readback mismatch on " + mi_name)
        need(eal.save_asset(mp, False), "save failed " + mp)
        mis[mi_name] = mi
        RESULT["materials"][mi_name] = g
        say("material instance saved: %s BaseColor linear %.2f" % (mp, g))

    # ---- new level ------------------------------------------------------------
    need(les.new_level(MAP_PATH), "new_level(%s) returned False" % MAP_PATH)
    say("new level created: " + MAP_PATH)

    # purge anything the new-level template dropped in (keep brush / world settings)
    purge = (unreal.DirectionalLight, unreal.SkyLight, unreal.SkyAtmosphere, unreal.PostProcessVolume,
             unreal.ExponentialHeightFog, unreal.StaticMeshActor, unreal.CameraActor)
    for a in eas.get_all_level_actors():
        if isinstance(a, purge):
            say("purging template actor " + a.get_name())
            eas.destroy_actor(a)

    def spawn(cls, loc, rotator=None, label=None, folder=None):
        a = eas.spawn_actor_from_class(cls, loc, rotator or rot(0, 0, 0))
        need(a is not None, "spawn failed for %s" % cls)
        if label:
            a.set_actor_label(label)
        if folder:
            try:
                a.set_folder_path(folder)
            except Exception as exc:  # noqa
                warn("folder path: %s" % exc)
        return a

    def mesh_actor(label, mesh, location_cm, scale, yaw=0.0, folder="Graybox", mat="MI_Graybox_Building"):
        a = spawn(unreal.StaticMeshActor, vec(*location_cm), rot(0, yaw, 0), label, folder)
        comp = a.static_mesh_component
        comp.set_static_mesh(mesh)
        try:
            comp.set_mobility(unreal.ComponentMobility.STATIC)
        except Exception as exc:  # noqa
            warn("mobility: %s" % exc)
        a.set_actor_scale3d(vec(*scale))
        comp.set_material(0, mis[mat])
        need(comp.get_material(0) is not None and comp.get_material(0).get_name() == mat, "material assign failed on " + label)
        RESULT["assignments"][label] = mat
        return a

    def box(label, cx_m, cy_m, size_x_m, size_y_m, h_m, yaw=0.0, folder="Graybox", mat="MI_Graybox_Building"):
        # Cube is 1 m on a side, centred on its pivot -> scale == metres, centre Z = h/2 so bottom sits on Z=0
        return mesh_actor(label, cube, (cx_m * 100.0, cy_m * 100.0, h_m * 50.0), (size_x_m, size_y_m, h_m), yaw, folder, mat)

    # ---- ground + reference square -------------------------------------------
    s = GROUND_SIZE_CM / 100.0
    mesh_actor("GB_Ground_6km", plane, (0, 0, 0), (s, s, 1.0), 0.0, "Graybox/Ground", "MI_Graybox_Ground")
    half = REF_SQUARE_CM / 2.0 / 100.0   # metres
    for lab, cx, cy, sx, sy in (("N", 0, half, 1000, 10), ("S", 0, -half, 1000, 10),
                                ("E", half, 0, 10, 1000), ("W", -half, 0, 10, 1000)):
        box("GB_Ref1km_" + lab, cx, cy, sx, sy, 0.3, 0.0, "Graybox/Ground", "MI_Graybox_RefStrip")

    # ---- compound (metres) ----------------------------------------------------
    box("GB_Pad_Courtyard", 0, 0, 20, 20, 0.3, 0, "Graybox/Compound", "MI_Graybox_Pad")
    box("GB_Mast_Origin", 0, 0, 1, 1, 15, 0, "Graybox/Compound", "MI_Graybox_Mast")
    box("GB_Wall_N", 0, 40, 100, 1, 3, 0, "Graybox/Compound", "MI_Graybox_Wall")
    box("GB_Wall_S", 0, -40, 100, 1, 3, 0, "Graybox/Compound", "MI_Graybox_Wall")
    box("GB_Wall_E", 50, 0, 1, 80, 3, 0, "Graybox/Compound", "MI_Graybox_Wall")
    box("GB_Wall_W", -50, 0, 1, 80, 3, 0, "Graybox/Compound", "MI_Graybox_Wall")
    box("GB_Bldg_A_8m", -25, 15, 20, 12, 8, 0, "Graybox/Buildings", "MI_Graybox_Building")
    box("GB_Bldg_B_10m", 20, 22, 15, 15, 10, 0, "Graybox/Buildings", "MI_Graybox_Building")
    box("GB_Bldg_C_4m", -20, -25, 25, 10, 4, 0, "Graybox/Buildings", "MI_Graybox_Building")
    box("GB_Bldg_D_6m", 28, -18, 12, 12, 6, 0, "Graybox/Buildings", "MI_Graybox_Building")
    box("GB_Bldg_E_7m", 38, 6, 10, 8, 7, 0, "Graybox/Buildings", "MI_Graybox_Building")
    box("GB_Veh_1", 15, -28, 5, 2.5, 2, 0, "Graybox/Vehicles", "MI_Graybox_Vehicle")
    box("GB_Veh_2", -8, 30, 5, 2.5, 2, 90, "Graybox/Vehicles", "MI_Graybox_Vehicle")
    box("GB_Veh_3", 40, -32, 5, 2.5, 2, 30, "Graybox/Vehicles", "MI_Graybox_Vehicle")
    box("GB_Veh_4", -42, 2, 5, 2.5, 2, 0, "Graybox/Vehicles", "MI_Graybox_Vehicle")

    # ---- neutral daylight -----------------------------------------------------
    sun = spawn(unreal.DirectionalLight, vec(0, 0, 50000), rot(*SUN_ROT), "Sun_Neutral", "Lighting")
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    need(sc is not None, "no DirectionalLightComponent")
    try:
        sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    except Exception as exc:  # noqa
        warn("sun mobility: %s" % exc)
    sr = sun.get_actor_rotation()
    say("sun actor rotation read back: P=%.3f Y=%.3f R=%.3f" % (sr.pitch, sr.yaw, sr.roll))
    setp(sc, "intensity", SUN_LUX)
    setp(sc, "light_color", unreal.Color(r=255, g=255, b=255, a=255))
    setp(sc, "atmosphere_sun_light", True)
    setp(sc, "atmosphere_sun_light_index", 0, False)
    setp(sc, "dynamic_shadow_distance_movable_light", 300000.0, False)  # shadows must reach the 1.4 km orbit range

    spawn(unreal.SkyAtmosphere, vec(0, 0, 0), None, "SkyAtmosphere", "Lighting")
    sky = spawn(unreal.SkyLight, vec(0, 0, 20000), None, "SkyLight_RealTime", "Lighting")
    skc = sky.get_component_by_class(unreal.SkyLightComponent)
    need(skc is not None, "no SkyLightComponent")
    setp(skc, "real_time_capture", True)
    try:
        skc.recapture_sky()
    except Exception as exc:  # noqa
        warn("recapture_sky: %s" % exc)

    ppv = spawn(unreal.PostProcessVolume, vec(0, 0, 0), None, "PPV_Neutral_FixedExposure", "Lighting")
    setp(ppv, "unbound", True)
    setp(ppv, "enabled", True, False)
    st = ppv.get_editor_property("settings")
    setp(st, "override_auto_exposure_method", True)
    setp(st, "auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    setp(st, "override_auto_exposure_bias", True)
    setp(st, "auto_exposure_bias", EXPOSURE_BIAS)
    setp(st, "override_auto_exposure_apply_physical_camera_exposure", True, False)
    setp(st, "auto_exposure_apply_physical_camera_exposure", True, False)
    setp(st, "override_camera_iso", True)
    setp(st, "camera_iso", ISO)
    setp(st, "override_camera_shutter_speed", True)
    setp(st, "camera_shutter_speed", SHUTTER_DENOM)
    setp(st, "override_depth_of_field_fstop", True)
    setp(st, "depth_of_field_fstop", FSTOP)
    # belt and braces: if anything flips the method to histogram, min == max pins EV100 anyway
    setp(st, "override_auto_exposure_min_brightness", True, False)
    setp(st, "auto_exposure_min_brightness", EV100, False)
    setp(st, "override_auto_exposure_max_brightness", True, False)
    setp(st, "auto_exposure_max_brightness", EV100, False)
    setp(st, "override_motion_blur_amount", True)
    setp(st, "motion_blur_amount", 0.0)
    setp(st, "override_vignette_intensity", True, False)
    setp(st, "vignette_intensity", 0.0, False)
    ppv.set_editor_property("settings", st)
    say("PPV exposure: AEM_MANUAL f/%.0f 1/%.2fs ISO %.0f -> EV100 %.2f (+%.2f stops vs pass 0), bias %.1f, motion blur 0, vignette 0" % (FSTOP, SHUTTER_DENOM, ISO, EV100, EXPOSURE_STOPS_BRIGHTER, EXPOSURE_BIAS))
    say("sun rotation P=%.1f Y=%.1f R=%.1f" % SUN_ROT)

    # ---- world settings -------------------------------------------------------
    world = ues.get_editor_world()
    ws = world.get_world_settings()
    setp(ws, "default_game_mode", gm_class)
    got = ws.get_editor_property("default_game_mode")
    need(got is not None and "AC130GameMode" in got.get_path_name(), "GameMode override did not stick: %s" % got)
    say("World Settings GameMode Override = " + got.get_path_name())

    # ---- camera bookmarks -----------------------------------------------------
    marks = [
        ("AC130_CamBookmark_01_OrbitHigh", (ORBIT_RADIUS, 0.0, ORBIT_ALT), 38.0),
        ("AC130_CamBookmark_02_OrbitZoomed", (ORBIT_RADIUS, 0.0, ORBIT_ALT), 12.0),
        ("AC130_CamBookmark_03_OrbitOpposite", (-ORBIT_RADIUS, 0.0, ORBIT_ALT), 38.0),
        ("AC130_CamBookmark_04_Overview", (-60000.0, -60000.0, 60000.0), 45.0),
    ]
    for name, loc, fov in marks:
        need(fov >= MIN_FOV, "FOV below game MinFOV")
        pitch, yaw = look_at(loc)
        cam = spawn(unreal.CameraActor, vec(*loc), rot(pitch, yaw, 0.0), name, "CaptureBookmarks")
        cc = cam.get_component_by_class(unreal.CameraComponent)
        need(cc is not None, "no CameraComponent on " + name)
        setp(cc, "field_of_view", float(fov))
        setp(cc, "aspect_ratio", 16.0 / 9.0, False)
        setp(cc, "constrain_aspect_ratio", True, False)
        try:
            cam.tags = [unreal.Name("AC130_CamBookmark")]
        except Exception as exc:  # noqa
            warn("tag: %s" % exc)
        l, r = cam.get_actor_location(), cam.get_actor_rotation()
        rec = {"name": cam.get_actor_label(), "location_cm": [l.x, l.y, l.z],
               "rotation_pry_deg": [r.pitch, r.yaw, r.roll], "fov_deg": cc.get_editor_property("field_of_view")}
        RESULT["bookmarks"].append(rec)
        print("AC130_BOOKMARK: %s | Loc(X=%.1f Y=%.1f Z=%.1f) | Rot(P=%.3f Y=%.3f R=%.3f) | FOV=%.1f" %
              (rec["name"], l.x, l.y, l.z, r.pitch, r.yaw, r.roll, rec["fov_deg"]))

    # ---- verify + save --------------------------------------------------------
    allact = eas.get_all_level_actors()
    RESULT["actors"] = len(allact)
    for cls in (unreal.DirectionalLight, unreal.SkyLight, unreal.SkyAtmosphere, unreal.PostProcessVolume):
        n = len([a for a in allact if isinstance(a, cls)])
        need(n == 1, "expected exactly 1 %s, found %d" % (cls.__name__, n))
    need(len([a for a in allact if isinstance(a, unreal.CameraActor)]) == 4, "expected 4 CameraActors")
    say("level actors: %d" % len(allact))

    need(les.save_current_level(), "save_current_level() returned False")
    need(os.path.exists(umap_disk), "umap not on disk after save: " + umap_disk)
    size = os.path.getsize(umap_disk)
    need(size > 0, "umap is empty")
    say("saved %s (%d bytes)" % (umap_disk, size))
    RESULT["umap_bytes"] = size
    RESULT["status"] = "OK"


def finish():
    try:
        out = os.path.join(unreal.Paths.project_saved_dir(), "AC130_TestRange_result.json")
        with open(out, "w") as fh:
            json.dump(RESULT, fh, indent=2)
    except Exception as exc:  # noqa
        unreal.log_error("AC130_ERROR: could not write result json: %s" % exc)
    print("AC130_RESULT: " + RESULT["status"])
    try:
        w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        unreal.SystemLibrary.execute_console_command(w, "QUIT_EDITOR")
    except Exception as exc:  # noqa
        warn("quit request failed (runner will time out and kill): %s" % exc)


try:
    main()
except Exception as exc:  # noqa
    RESULT["errors"].append(str(exc))
    unreal.log_error("AC130_ERROR: %s" % exc)
    unreal.log_error(traceback.format_exc())
finally:
    finish()