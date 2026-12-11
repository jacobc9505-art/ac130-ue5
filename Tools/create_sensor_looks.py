"""
create_sensor_looks.py  --  Lumen AC-130 Lighting, Task 5 + 5b (sensor look OPTIONS, nothing locked)
Builds two parallel sensor look presets for Jacob to pick from:
  Option A  Clean Tactical  -> DA_SensorConfig_OptionA
  Option B  Gritty Military -> DA_SensorConfig_OptionB
Each covers Daylight / FLIR_WhiteHot / FLIR_BlackHot / NVG via post-process material instances.
Also flags the 4 GB_Veh_* boxes in L_AC130_TestRange for CustomDepth + stencil 1 (FLIR hot-target mask).
Idempotent and minimal-change: FLIR/NVG masters are rebuilt in place (same asset, same MI parents); the Daylight master/instances,
the two DataAssets and the map are only created when missing, otherwise verified and left untouched.
5b fixes: NVG Reinhard soft-knee (no clipping); FLIR background band [0.15,0.52] separated from hot-target band [0.90,1.00].

Run (UE 5.9, GPU path: materials cannot compile under -NullRHI; start on Entry so the startup map is not locked):
  UnrealEditor-Cmd.exe AC130.uproject /Engine/Maps/Entry -ExecutePythonScript=Tools/create_sensor_looks.py -unattended -nop4 -nosplash
"""
import json
import math
import os
import traceback

import unreal

MAT_DIR = "/Game/AC130/Materials/Sensors"
MI_DIR = MAT_DIR + "/Instances"
DATA_DIR = "/Game/AC130/Data"
MAP_PATH = "/Game/AC130/Maps/L_AC130_TestRange"
VEHICLE_LABELS = ["GB_Veh_1", "GB_Veh_2", "GB_Veh_3", "GB_Veh_4"]   # from Tools/create_test_range.py
HOT_STENCIL = 1
SCANLINES = 270.0   # lines per screen height (screen-space, resolution independent)

# ---- the two options (parameter sets) -----------------------------------------
INSTANCES = {
    # name: (parent, scalars, vectors)
    "MI_PP_Daylight_OptA": ("M_PP_AC130_DaylightOptics", {"Contrast": 1.02, "Saturation": 1.0, "VignetteStrength": 0.10}, {"TintColor": (1.0, 1.0, 1.0)}),
    "MI_PP_FLIR_WH_OptA": ("M_PP_AC130_FLIR", {"InvertPolarity": 0.0, "Contrast": 1.15, "HotBoost": 0.80, "ScanlineStrength": 0.04, "GrainStrength": 0.03, "VignetteStrength": 0.18}, {}),
    "MI_PP_FLIR_BH_OptA": ("M_PP_AC130_FLIR", {"InvertPolarity": 1.0, "Contrast": 1.15, "HotBoost": 0.80, "ScanlineStrength": 0.04, "GrainStrength": 0.03, "VignetteStrength": 0.18}, {}),
    "MI_PP_NVG_OptA": ("M_PP_AC130_NVG", {"Gain": 1.15, "Contrast": 1.15, "ScanlineStrength": 0.04, "GrainStrength": 0.03, "VignetteStrength": 0.25}, {"TintColor": (0.22, 1.0, 0.35)}),
    "MI_PP_Daylight_OptB": ("M_PP_AC130_DaylightOptics", {"Contrast": 1.22, "Saturation": 0.82, "VignetteStrength": 0.35}, {"TintColor": (1.05, 0.92, 0.76)}),
    "MI_PP_FLIR_WH_OptB": ("M_PP_AC130_FLIR", {"InvertPolarity": 0.0, "Contrast": 1.35, "HotBoost": 1.00, "ScanlineStrength": 0.14, "GrainStrength": 0.10, "VignetteStrength": 0.45}, {}),
    "MI_PP_FLIR_BH_OptB": ("M_PP_AC130_FLIR", {"InvertPolarity": 1.0, "Contrast": 1.35, "HotBoost": 1.00, "ScanlineStrength": 0.14, "GrainStrength": 0.10, "VignetteStrength": 0.45}, {}),
    "MI_PP_NVG_OptB": ("M_PP_AC130_NVG", {"Gain": 1.00, "Contrast": 1.35, "ScanlineStrength": 0.14, "GrainStrength": 0.10, "VignetteStrength": 0.55}, {"TintColor": (0.10, 0.85, 0.18)}),
}
CHANGED_MASTERS = ("M_PP_AC130_FLIR", "M_PP_AC130_NVG")   # 5b: only these graphs (and their instances) are rebuilt
CONFIGS = {
    "DA_SensorConfig_OptionA": [("Daylight", "Daylight", "MI_PP_Daylight_OptA"), ("FLIR_WhiteHot", "FLIR White Hot", "MI_PP_FLIR_WH_OptA"),
                                ("FLIR_BlackHot", "FLIR Black Hot", "MI_PP_FLIR_BH_OptA"), ("NVG", "NVG", "MI_PP_NVG_OptA")],
    "DA_SensorConfig_OptionB": [("Daylight", "Daylight", "MI_PP_Daylight_OptB"), ("FLIR_WhiteHot", "FLIR White Hot", "MI_PP_FLIR_WH_OptB"),
                                ("FLIR_BlackHot", "FLIR Black Hot", "MI_PP_FLIR_BH_OptB"), ("NVG", "NVG", "MI_PP_NVG_OptB")],
}

RESULT = {"status": "FAIL", "errors": [], "masters": {}, "instances": {}, "configs": {}, "vehicles": {}}
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def say(msg):
    print("AC130_INFO: " + str(msg))


def warn(msg):
    unreal.log_warning("AC130_WARN: " + str(msg))


def need(cond, msg):
    if not cond:
        raise RuntimeError(msg)


def setp(obj, name, value):
    try:
        obj.set_editor_property(name, value)
    except Exception as exc:  # noqa
        raise RuntimeError("set_editor_property(%s) failed on %s: %s" % (name, obj, exc))


def enum_member(enum_cls, wanted_names, label):
    for n in wanted_names:
        if hasattr(enum_cls, n):
            return getattr(enum_cls, n)
    raise RuntimeError("no %s member among %s (have: %s)" % (label, wanted_names, [d for d in dir(enum_cls) if d.isupper()]))


def sensor_mode(name):
    norm = name.replace("_", "").upper()
    for d in dir(unreal.AC130SensorMode):
        if d.isupper() and d.replace("_", "") == norm:
            return getattr(unreal.AC130SensorMode, d)
    raise RuntimeError("AC130SensorMode has no member for %s: %s" % (name, dir(unreal.AC130SensorMode)))


def fresh(path):
    if eal.does_asset_exist(path):
        need(eal.delete_asset(path), "could not delete old " + path)


class Graph(object):
    """Tiny helper around MaterialEditingLibrary so the graphs read like the formulas."""

    def __init__(self, mat):
        self.mat = mat
        self.n = 0

    def node(self, cls, **props):
        self.n += 1
        x, y = -2400 + 220 * (self.n % 10), -600 + 160 * (self.n // 10)
        e = mel.create_material_expression(self.mat, cls, x, y)
        need(e is not None, "create_material_expression failed for %s" % cls)
        for k, v in props.items():
            setp(e, k, v)
        return e

    def link(self, src, dst, inp=""):
        need(mel.connect_material_expressions(src, "", dst, inp),
             "connect %s -> %s.%s failed" % (src.get_name(), dst.get_name(), inp or "<first>"))

    def scalar(self, name, default):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=float(default))

    def vector(self, name, rgb):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name,
                         default_value=unreal.LinearColor(r=rgb[0], g=rgb[1], b=rgb[2], a=1.0))

    def c2(self, a, b):
        return self.node(unreal.MaterialExpressionConstant2Vector, r=float(a), g=float(b))

    def c3(self, a, b, c):
        return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(r=a, g=b, b=c, a=1.0))

    def scene(self, ppi):
        return self.node(unreal.MaterialExpressionSceneTexture, scene_texture_id=ppi)

    def mask(self, src, r=False, g=False, b=False, a=False):
        e = self.node(unreal.MaterialExpressionComponentMask, r=r, g=g, b=b, a=a)
        self.link(src, e)
        return e

    def bin(self, cls, a, b=None, const_b=None):
        e = self.node(cls)
        self.link(a, e, "A")
        if b is not None:
            self.link(b, e, "B")
        else:
            setp(e, "const_b", float(const_b))
        return e

    def mul(self, a, b=None, k=None):
        return self.bin(unreal.MaterialExpressionMultiply, a, b, k)

    def add(self, a, b=None, k=None):
        return self.bin(unreal.MaterialExpressionAdd, a, b, k)

    def sub(self, a, b=None, k=None):
        return self.bin(unreal.MaterialExpressionSubtract, a, b, k)

    def dot(self, a, b):
        return self.bin(unreal.MaterialExpressionDotProduct, a, b)

    def dist(self, a, b):
        return self.bin(unreal.MaterialExpressionDistance, a, b)

    def unary(self, cls, src, **props):
        e = self.node(cls, **props)
        self.link(src, e)
        return e

    def clamp(self, src, lo, hi):
        return self.unary(unreal.MaterialExpressionClamp, src, min_default=float(lo), max_default=float(hi))

    def clamp01(self, src):
        return self.clamp(src, 0.0, 1.0)

    def div(self, a, b):
        return self.bin(unreal.MaterialExpressionDivide, a, b)

    def lerp(self, a, b, alpha):
        e = self.node(unreal.MaterialExpressionLinearInterpolate)
        self.link(a, e, "A")
        self.link(b, e, "B")
        self.link(alpha, e, "Alpha")
        return e

    # ---- shared sensor building blocks (all deterministic, screen-space) ------
    def uv(self):
        return self.node(unreal.MaterialExpressionScreenPosition)          # first output = ViewportUV

    def scene_rgb(self, ppi_input0):
        return self.mask(self.scene(ppi_input0), r=True, g=True, b=True)

    def luminance(self, rgb):
        return self.dot(rgb, self.c3(0.299, 0.587, 0.114))

    def contrast(self, x, c, pivot=0.5, hi=1.0):                               # clamp((x-pivot)*C+pivot, 0, hi)
        return self.clamp(self.add(self.mul(self.sub(x, k=pivot), c), k=pivot), 0.0, hi)

    def scanline_factor(self, uv, strength):                                   # 1 - S*(0.5+0.5*sin(2*pi*N*y))
        y = self.mask(uv, g=True)
        s = self.unary(unreal.MaterialExpressionSine, self.mul(y, k=SCANLINES), period=1.0)
        return self.unary(unreal.MaterialExpressionOneMinus, self.mul(self.add(self.mul(s, k=0.5), k=0.5), strength))

    def grain(self, uv, strength):                                             # S*(frac(sin(dot(uv,(12.9898,78.233)))*43758.5453)-0.5)
        s = self.unary(unreal.MaterialExpressionSine, self.dot(uv, self.c2(12.9898, 78.233)), period=2.0 * math.pi)
        fr = self.unary(unreal.MaterialExpressionFrac, self.mul(s, k=43758.5453))
        return self.mul(self.sub(fr, k=0.5), strength)

    def vignette_factor(self, uv, strength):                                   # 1 - S*2*d^2, d = |uv-(0.5,0.5)| (corners -> 1-S)
        d = self.dist(uv, self.c2(0.5, 0.5))
        return self.unary(unreal.MaterialExpressionOneMinus, self.mul(self.mul(self.mul(d, d), k=2.0), strength))


def make_master(name, builder, rebuild):
    path = MAT_DIR + "/" + name
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mat = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if mat is not None and not rebuild:
        count = mel.get_num_material_expressions(mat)
        need(count > 0, name + " exists but has no expressions")
        RESULT["masters"][path] = {"expressions": count, "status": "kept unchanged"}
        say("master kept unchanged %s (%d expressions)" % (path, count))
        return mat
    if mat is not None:
        mel.delete_all_material_expressions(mat)          # rebuild graph in place: same asset, instances keep their parent
        say("master %s: cleared graph for rebuild" % path)
    else:
        mat = at.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
        need(mat is not None, "could not create " + path)
    setp(mat, "material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    setp(mat, "blendable_location", enum_member(unreal.BlendableLocation,
         ["BL_SCENE_COLOR_AFTER_TONEMAPPING", "BL_AFTER_TONEMAPPING"], "BlendableLocation after-tonemapping"))
    g = Graph(mat)
    ppi0 = enum_member(unreal.SceneTextureId, ["PPI_POST_PROCESS_INPUT0"], "SceneTextureId PostProcessInput0")
    out = builder(g, ppi0)
    need(mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR), "emissive connect failed on " + name)
    mel.recompile_material(mat)
    count = mel.get_num_material_expressions(mat)
    need(count > 0, name + " has no expressions")
    need(eal.save_asset(path, False), "save failed " + path)
    try:
        params = sorted([str(p) for p in mel.get_scalar_parameter_names(mat)] + [str(p) for p in mel.get_vector_parameter_names(mat)])
    except Exception as exc:  # noqa
        warn("parameter name listing unavailable: %s" % exc)
        params = []
    RESULT["masters"][path] = {"expressions": count, "params": params, "status": "rebuilt"}
    say("master saved %s: %d expressions, params %s" % (path, count, params))
    return mat


def build_flir(g, ppi0):
    # 5b: background thermal band [0.15, 0.52], hot-target band [0.90, 1.00], then polarity, scanlines, grain, vignette
    uv = g.uv()
    lum = g.luminance(g.scene_rgb(ppi0))
    bg_c = g.contrast(lum, g.scalar("Contrast", 1.0))                                   # clamp((lum-0.5)*C+0.5, 0, 1)
    bg = g.add(g.mul(bg_c, k=0.37), k=0.15)                                              # 0.15 + bg_c*0.37
    stencil_id = enum_member(unreal.SceneTextureId, ["PPI_CUSTOM_STENCIL"], "SceneTextureId CustomStencil")
    hot_mask = g.clamp01(g.mask(g.scene(stencil_id), r=True))
    hot = g.clamp(g.add(g.mul(g.mul(lum, k=0.10), g.scalar("HotBoost", 1.0)), k=0.90), 0.90, 1.0)   # clamp(0.90 + lum*0.10*HotBoost, 0.90, 1)
    val = g.lerp(bg, hot, hot_mask)
    val = g.lerp(val, g.unary(unreal.MaterialExpressionOneMinus, val), g.scalar("InvertPolarity", 0.0))
    val = g.mul(val, g.scanline_factor(uv, g.scalar("ScanlineStrength", 0.0)))
    val = g.clamp01(g.add(val, g.grain(uv, g.scalar("GrainStrength", 0.0))))
    return g.mul(val, g.vignette_factor(uv, g.scalar("VignetteStrength", 0.0)))


def build_nvg(g, ppi0):
    # 5b: Reinhard soft knee lum/(lum+0.55) -> Gain -> contrast about 0.45 (max 0.96) -> TintColor -> scanlines, grain, vignette
    uv = g.uv()
    lum = g.luminance(g.scene_rgb(ppi0))
    comp = g.div(lum, g.add(lum, k=0.55))
    val = g.mul(comp, g.scalar("Gain", 1.0))
    val = g.contrast(val, g.scalar("Contrast", 1.0), pivot=0.45, hi=0.96)
    val = g.mul(val, g.vector("TintColor", (1.0, 1.0, 1.0)))
    val = g.mul(val, g.scanline_factor(uv, g.scalar("ScanlineStrength", 0.0)))
    val = g.clamp01(g.mul(val, g.add(g.grain(uv, g.scalar("GrainStrength", 0.0)), k=1.0)))   # multiplicative grain keeps the phosphor hue
    return g.mul(val, g.vignette_factor(uv, g.scalar("VignetteStrength", 0.0)))


def build_daylight(g, ppi0):
    uv = g.uv()
    rgb = g.scene_rgb(ppi0)
    desat = g.node(unreal.MaterialExpressionDesaturation)
    g.link(rgb, desat)
    g.link(g.unary(unreal.MaterialExpressionOneMinus, g.scalar("Saturation", 1.0)), desat, "Fraction")
    val = g.contrast(desat, g.scalar("Contrast", 1.0))
    val = g.mul(val, g.vector("TintColor", (1.0, 1.0, 1.0)))
    return g.mul(val, g.vignette_factor(uv, g.scalar("VignetteStrength", 0.0)))


def main():
    say("engine version: %s" % unreal.SystemLibrary.get_engine_version())
    need(hasattr(unreal, "AC130SensorConfig") and hasattr(unreal, "AC130SensorProfile") and hasattr(unreal, "AC130SensorMode"),
         "AC130 sensor C++ types not exposed to Python (is AC130Editor built?)")
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for d in (MAT_DIR, MI_DIR, DATA_DIR):
        eal.make_directory(d)

    # ---- 1. masters (FLIR + NVG rebuilt in place; Daylight kept if present) ----
    masters = {
        "M_PP_AC130_FLIR": make_master("M_PP_AC130_FLIR", build_flir, True),
        "M_PP_AC130_NVG": make_master("M_PP_AC130_NVG", build_nvg, True),
        "M_PP_AC130_DaylightOptics": make_master("M_PP_AC130_DaylightOptics", build_daylight, False),
    }

    # ---- 2. instances (instances of rebuilt masters are re-set; others verified only) ----
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mis = {}
    for name, (parent, scalars, vectors) in INSTANCES.items():
        path = MI_DIR + "/" + name
        exists = eal.does_asset_exist(path)
        touch = (parent in CHANGED_MASTERS) or not exists
        if exists:
            mi = unreal.load_asset(path)
        else:
            mi = at.create_asset(name, MI_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            need(mi is not None, "could not create " + path)
        if touch:
            mel.set_material_instance_parent(mi, masters[parent])
            for p, v in scalars.items():
                need(mel.set_material_instance_scalar_parameter_value(mi, p, float(v)), "%s: scalar %s not on parent" % (name, p))
            for p, rgb in vectors.items():
                need(mel.set_material_instance_vector_parameter_value(mi, p, unreal.LinearColor(r=rgb[0], g=rgb[1], b=rgb[2], a=1.0)),
                     "%s: vector %s not on parent" % (name, p))
            mel.update_material_instance(mi)
            need(eal.save_asset(path, False), "save failed " + path)
            mi = unreal.load_asset(path)
        need(mi.get_editor_property("parent").get_name() == parent, name + " parent readback mismatch")
        got = {}
        for p, v in scalars.items():
            b = mel.get_material_instance_scalar_parameter_value(mi, p)
            need(abs(b - v) < 1e-4, "%s.%s readback %s != %s" % (name, p, b, v))
            got[p] = round(b, 4)
        for p, rgb in vectors.items():
            b = mel.get_material_instance_vector_parameter_value(mi, p)
            need(abs(b.r - rgb[0]) < 1e-4 and abs(b.g - rgb[1]) < 1e-4 and abs(b.b - rgb[2]) < 1e-4, "%s.%s vector readback mismatch" % (name, p))
            got[p] = [round(b.r, 4), round(b.g, 4), round(b.b, 4)]
        mis[name] = mi
        RESULT["instances"][path] = {"parent": parent, "params": got, "status": "updated" if touch else "kept unchanged"}
        print("AC130_MI: %s (parent %s, %s) %s" % (path, parent, "updated" if touch else "kept unchanged", json.dumps(got, sort_keys=True)))

    # ---- 3. data assets (created only if missing; always verified) ----------------
    for cfg_name, rows in CONFIGS.items():
        path = DATA_DIR + "/" + cfg_name
        status = "kept unchanged"
        if not eal.does_asset_exist(path):
            status = "created"
            fac = unreal.DataAssetFactory()
            try:
                fac.set_editor_property("data_asset_class", unreal.AC130SensorConfig)
            except Exception as exc:  # noqa
                warn("DataAssetFactory.data_asset_class: %s" % exc)
            cfg = at.create_asset(cfg_name, DATA_DIR, unreal.AC130SensorConfig, fac)
            need(cfg is not None and isinstance(cfg, unreal.AC130SensorConfig), "could not create " + path)
            profiles = []
            for mode_name, display, mi_name in rows:
                p = unreal.AC130SensorProfile()
                setp(p, "mode", sensor_mode(mode_name))
                setp(p, "display_name", unreal.Text(display))
                setp(p, "post_process_material", mis[mi_name])
                setp(p, "exposure_bias_offset", 0.0)
                profiles.append(p)
            setp(cfg, "profiles", profiles)
            need(eal.save_asset(path, False), "save failed " + path)
        cfg = unreal.load_asset(path)
        back = cfg.get_editor_property("profiles")
        need(len(back) == 4, "%s has %d profiles" % (cfg_name, len(back)))
        rec = []
        for (mode_name, display, mi_name), p in zip(rows, back):
            m = p.get_editor_property("post_process_material")
            need(m is not None and m.get_name() == mi_name, "%s %s material readback mismatch" % (cfg_name, mode_name))
            need(p.get_editor_property("mode") == sensor_mode(mode_name), "%s %s mode readback mismatch" % (cfg_name, mode_name))
            rec.append({"mode": str(p.get_editor_property("mode")), "post_process_material": m.get_path_name()})
        RESULT["configs"][path] = {"status": status, "profiles": rec}
        print("AC130_CONFIG: %s (%s) %s" % (path, status, json.dumps(rec)))

    # ---- 4. vehicle hot-target stencil: verify (fix + save only if something is missing) -------
    need(les.load_level(MAP_PATH), "load_level(%s) failed" % MAP_PATH)
    vehicles = [a for a in eas.get_all_level_actors()
                if isinstance(a, unreal.StaticMeshActor) and a.get_actor_label() in VEHICLE_LABELS]
    need(len(vehicles) == 4, "expected 4 vehicle actors %s, found %d" % (VEHICLE_LABELS, len(vehicles)))
    dirty = False
    for a in sorted(vehicles, key=lambda x: x.get_actor_label()):
        c = a.static_mesh_component
        if not (c.get_editor_property("render_custom_depth") is True and c.get_editor_property("custom_depth_stencil_value") == HOT_STENCIL):
            c.set_render_custom_depth(True)
            c.set_custom_depth_stencil_value(HOT_STENCIL)
            dirty = True
        rd, sv = c.get_editor_property("render_custom_depth"), c.get_editor_property("custom_depth_stencil_value")
        need(rd is True and sv == HOT_STENCIL, "%s custom depth readback %s/%s" % (a.get_actor_label(), rd, sv))
        RESULT["vehicles"][a.get_actor_label()] = {"render_custom_depth": rd, "stencil": sv}
        say("%s: render_custom_depth=%s stencil=%d" % (a.get_actor_label(), rd, sv))
    if dirty:
        need(les.save_current_level(), "save_current_level() returned False")
        say("map had missing stencil flags: fixed and saved " + MAP_PATH)
    else:
        say("map stencil flags intact; map NOT re-saved")
    RESULT["status"] = "OK"


def finish():
    try:
        out = os.path.join(unreal.Paths.project_saved_dir(), "AC130_SensorLooks_result.json")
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