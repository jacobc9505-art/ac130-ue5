"""
tune_vfx_ring_look.py  --  Lumen AC-130 Lighting, VFX look tuning (Jacob's picks, Atlas widget 2026-12-14)
Shockwave ring: bolder and darker against the pad (dark dusty ring instead of a faint bright one).
Only /Game/AC130/Materials/VFX/M_VFX_ShockwaveRing and Instances/MI_VFX_Shockwave_105mm, _40mm are modified.
IsRooted-safe: no node is deleted. The existing parameter nodes are reused, a new graph is built beside the old one and the
material outputs are rewired; old non-parameter nodes stay unconnected (not compiled).
The explosion, smoke and tracer masters/instances are only read back (25mm NVG puffs must not shift).

Run (UE 5.9, GPU path, start on Entry):
  UnrealEditor-Cmd.exe AC130.uproject /Engine/Maps/Entry -ExecutePythonScript=Tools/tune_vfx_ring_look.py -unattended -nop4 -nosplash
"""
import json
import math
import os
import traceback

import unreal

VFX_DIR = "/Game/AC130/Materials/VFX"
MI_DIR = VFX_DIR + "/Instances"
MAP_PATH = "/Game/AC130/Maps/L_AC130_TestRange"
SUN_LUX_DEFAULT = 100000.0
SUN = {"lux": SUN_LUX_DEFAULT, "source": "default"}

# ring look constants (baked in the master)
RING_BODY_POW = 0.5        # mask^0.5: flatter, fuller band core (band contrast) - geometry/width unchanged
RING_GAIN_DIV = 5.0        # opacity gain = EmissiveBoost / 5: 105mm (8.0) -> 1.6 (clamped), 40mm (5.0) -> 1.0, master (6.0) -> 1.2
OLD_RING_COLORS = {"MI_VFX_Shockwave_105mm": (1.0, 0.72, 0.38), "MI_VFX_Shockwave_40mm": (0.95, 0.78, 0.55)}
NEW_RING_COLORS = {"MI_VFX_Shockwave_105mm": (0.10, 0.085, 0.07), "MI_VFX_Shockwave_40mm": (0.16, 0.14, 0.115)}

RESULT = {"status": "FAIL", "errors": [], "master": {}, "instances": {}, "unchanged_check": {}, "sun": {}}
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


def close(a, b):
    return abs(a - b) < 1e-4


def vec_close(c, rgb):
    return close(c.r, rgb[0]) and close(c.g, rgb[1]) and close(c.b, rgb[2])


class Graph(object):
    def __init__(self, mat, reuse=None):
        self.mat = mat
        self.n = 0
        self.reuse = reuse or {}
        self.reused = []

    def node(self, cls, **props):
        self.n += 1
        x, y = 600 + 220 * (self.n % 12), -800 + 150 * (self.n // 12)     # to the right of the old graph
        e = mel.create_material_expression(self.mat, cls, x, y)
        need(e is not None, "create_material_expression failed for %s" % cls)
        for k, v in props.items():
            setp(e, k, v)
        return e

    def link(self, src, dst, inp=""):
        need(mel.connect_material_expressions(src, "", dst, inp),
             "connect %s -> %s.%s failed" % (src.get_name(), dst.get_name(), inp or "<first>"))

    def scalar(self, name, default):
        if name in self.reuse:
            e = self.reuse[name]
            setp(e, "default_value", float(default))
            self.reused.append(name)
            return e
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=float(default))

    def vector(self, name, rgb):
        col = unreal.LinearColor(r=rgb[0], g=rgb[1], b=rgb[2], a=1.0)
        if name in self.reuse:
            e = self.reuse[name]
            setp(e, "default_value", col)
            self.reused.append(name)
            return e
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=col)

    def c1(self, v):
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def c2(self, a, b):
        return self.node(unreal.MaterialExpressionConstant2Vector, r=float(a), g=float(b))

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

    def div(self, a, b):
        return self.bin(unreal.MaterialExpressionDivide, a, b)

    def dist(self, a, b):
        return self.bin(unreal.MaterialExpressionDistance, a, b)

    def unary(self, cls, src, **props):
        e = self.node(cls, **props)
        self.link(src, e)
        return e

    def one_minus(self, src):
        return self.unary(unreal.MaterialExpressionOneMinus, src)

    def absv(self, src):
        return self.unary(unreal.MaterialExpressionAbs, src)

    def clamp(self, src, lo=0.0, hi=1.0):
        return self.unary(unreal.MaterialExpressionClamp, src, min_default=float(lo), max_default=float(hi))

    def power(self, base, exponent):
        e = self.node(unreal.MaterialExpressionPower, const_exponent=float(exponent))
        self.link(base, e, "Base")
        return e

    def uv(self):
        return self.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)


def build_shockwave_dark(g):
    """Same geometry as 9a/9c: r = 2*dist(UV, .5), ring centre = Progress, width = RingWidth*(1-0.4*Progress), edge fade r->1.
    New: fuller band (mask^0.5), dark dusty sun-lit colour (RingColor albedo * SunLux/pi), opacity = mask_body * gain * (1 - Progress^2)."""
    progress = g.scalar("Progress", 0.25)
    width = g.scalar("RingWidth", 0.12)
    boost = g.scalar("EmissiveBoost", 6.0)
    color = g.vector("RingColor", (0.90, 0.70, 0.45))
    r = g.mul(g.dist(g.uv(), g.c2(0.5, 0.5)), k=2.0)
    w = g.mul(width, g.add(g.mul(progress, k=-0.4), k=1.0))
    ring = g.clamp(g.one_minus(g.div(g.absv(g.sub(r, progress)), w)))
    edge = g.clamp(g.mul(g.one_minus(r), k=8.0))
    ring_mask = g.mul(ring, edge)
    body = g.power(ring_mask, RING_BODY_POW)
    gain = g.div(boost, g.c1(RING_GAIN_DIV))
    fade = g.one_minus(g.mul(progress, progress))                                    # 1 - Progress^2
    opacity = g.clamp(g.mul(g.mul(body, gain), fade))
    emissive = g.mul(color, g.c1(SUN["lux"] / math.pi))                              # albedo lit by the map sun (like the smoke)
    return {"MP_EMISSIVE_COLOR": emissive, "MP_OPACITY": opacity}


def collect_params(mat):
    found, seen, stack = {}, set(), []
    for prop in ("MP_EMISSIVE_COLOR", "MP_OPACITY", "MP_OPACITY_MASK", "MP_BASE_COLOR"):
        try:
            n = mel.get_material_property_input_node(mat, getattr(unreal.MaterialProperty, prop))
        except Exception:  # noqa
            n = None
        if n is not None:
            stack.append(n)
    while stack:
        e = stack.pop()
        if e is None or e.get_name() in seen:
            continue
        seen.add(e.get_name())
        if isinstance(e, (unreal.MaterialExpressionScalarParameter, unreal.MaterialExpressionVectorParameter)):
            found.setdefault(str(e.get_editor_property("parameter_name")), e)
        for i in (mel.get_inputs_for_material_expression(mat, e) or []):
            if i is not None:
                stack.append(i)
    return found


def read_sun():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if eal.does_asset_exist(MAP_PATH) and les.load_level(MAP_PATH):
        suns = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.DirectionalLight)]
        if suns:
            lc = suns[0].get_component_by_class(unreal.DirectionalLightComponent)
            SUN.update({"lux": float(lc.get_editor_property("intensity")), "source": suns[0].get_actor_label()})
    else:
        warn("test range not loaded; sun default %.0f lux" % SUN_LUX_DEFAULT)
    RESULT["sun"] = dict(SUN)
    print("AC130_SCENE: sun %s" % json.dumps(SUN))


EXPECT_OTHER = {
    # read-only checks: these must keep their values
    "MI_VFX_Explosion_105mm": ("M_VFX_ExplosionCore", {"Progress": 0.0, "EmissiveBoost": 25.0, "NoiseScale": 0.012},
                               {"CoreColor": (1.0, 0.96, 0.88), "MidColor": (1.0, 0.48, 0.10), "EdgeColor": (0.12, 0.05, 0.02)}),
    "MI_VFX_Explosion_40mm": ("M_VFX_ExplosionCore", {"Progress": 0.0, "EmissiveBoost": 18.0, "NoiseScale": 0.018},
                              {"CoreColor": (1.0, 0.82, 0.50), "MidColor": (1.0, 0.52, 0.12), "EdgeColor": (0.15, 0.06, 0.02)}),
    "MI_VFX_Explosion_25mm": ("M_VFX_ExplosionCore", {"Progress": 0.0, "EmissiveBoost": 14.0, "NoiseScale": 0.028},
                              {"CoreColor": (1.0, 0.95, 0.78), "MidColor": (1.0, 0.65, 0.22), "EdgeColor": (0.20, 0.08, 0.03)}),
    "MI_VFX_Smoke_Impact": ("M_VFX_SmokePlume", {"Progress": 0.0, "SmokeOpacity": 0.70, "ScrollSpeed": 0.25, "NoiseScale": 4.0},
                            {"SmokeColor": (0.42, 0.37, 0.30)}),
    "MI_VFX_Smoke_Wreck": ("M_VFX_SmokePlume", {"Progress": 0.0, "SmokeOpacity": 0.78, "ScrollSpeed": 0.45, "NoiseScale": 3.0},
                           {"SmokeColor": (0.08, 0.08, 0.085)}),
    "MI_VFX_Tracer_25mm": ("M_VFX_TracerStreak", {"EmissiveBoost": 18.0}, {"TracerColor": (1.0, 0.85, 0.60)}),
    "MI_VFX_Tracer_40mm": ("M_VFX_TracerStreak", {"EmissiveBoost": 22.0}, {"TracerColor": (1.0, 0.60, 0.20)}),
    "MI_VFX_Tracer_105mm": ("M_VFX_TracerStreak", {"EmissiveBoost": 28.0}, {"TracerColor": (1.0, 0.90, 0.65)}),
}
SHOCK_SCALARS = {"MI_VFX_Shockwave_105mm": {"Progress": 0.25, "RingWidth": 0.16, "EmissiveBoost": 8.0},
                 "MI_VFX_Shockwave_40mm": {"Progress": 0.25, "RingWidth": 0.08, "EmissiveBoost": 5.0}}


def read_mi(name):
    mi = unreal.load_asset(MI_DIR + "/" + name)
    need(mi is not None, "missing " + name)
    return mi


def check_unchanged():
    for name, (parent, scalars, vectors) in EXPECT_OTHER.items():
        mi = read_mi(name)
        need(mi.get_editor_property("parent").get_name() == parent, name + " parent changed")
        got = {}
        for p, v in scalars.items():
            b = mel.get_material_instance_scalar_parameter_value(mi, p)
            need(close(b, v), "%s.%s = %s, expected %s" % (name, p, b, v))
            got[p] = round(b, 4)
        for p, rgb in vectors.items():
            b = mel.get_material_instance_vector_parameter_value(mi, p)
            need(vec_close(b, rgb), "%s.%s changed" % (name, p))
            got[p] = [round(b.r, 4), round(b.g, 4), round(b.b, 4)]
        RESULT["unchanged_check"][name] = got
        print("AC130_KEEP: %s %s" % (name, json.dumps(got, sort_keys=True)))
    for m in ("M_VFX_ExplosionCore", "M_VFX_SmokePlume", "M_VFX_TracerStreak"):
        mat = unreal.load_asset(VFX_DIR + "/" + m)
        print("AC130_KEEP: %s blend=%s shading=%s nodes=%d" % (m, mat.get_editor_property("blend_mode"),
              mat.get_editor_property("shading_model"), mel.get_num_material_expressions(mat)))


def main():
    say("engine version: %s" % unreal.SystemLibrary.get_engine_version())
    read_sun()
    check_unchanged()

    # ---- record the shockwave instances BEFORE
    before = {}
    for name in SHOCK_SCALARS:
        mi = read_mi(name)
        c = mel.get_material_instance_vector_parameter_value(mi, "RingColor")
        before[name] = {"RingColor": [round(c.r, 4), round(c.g, 4), round(c.b, 4)],
                        "scalars": {p: round(mel.get_material_instance_scalar_parameter_value(mi, p), 4) for p in SHOCK_SCALARS[name]}}
    print("AC130_BEFORE: %s" % json.dumps(before, sort_keys=True))

    # ---- master: patch in place
    path = VFX_DIR + "/M_VFX_ShockwaveRing"
    mat = unreal.load_asset(path)
    need(mat is not None, "missing " + path)
    nodes_before = mel.get_num_material_expressions(mat)
    reuse = collect_params(mat)
    need(sorted(reuse) == ["EmissiveBoost", "Progress", "RingColor", "RingWidth"], "unexpected shockwave params %s" % sorted(reuse))
    say("master %s: patching in place (%d nodes, reusing %s)" % (path, nodes_before, sorted(reuse)))
    g = Graph(mat, reuse)
    outs = build_shockwave_dark(g)
    for prop, node in outs.items():
        need(mel.connect_material_property(node, "", getattr(unreal.MaterialProperty, prop)), "connect %s failed" % prop)
    mel.recompile_material(mat)
    need(eal.save_asset(path, False), "save failed " + path)
    mat = unreal.load_asset(path)
    need(mat.get_editor_property("blend_mode") == unreal.BlendMode.BLEND_TRANSLUCENT, "blend mode changed")
    need(mat.get_editor_property("shading_model") == unreal.MaterialShadingModel.MSM_UNLIT, "shading model changed")
    need(mat.get_editor_property("two_sided") is True, "two_sided changed")
    s_names = sorted(str(p) for p in mel.get_scalar_parameter_names(mat))
    v_names = sorted(str(p) for p in mel.get_vector_parameter_names(mat))
    need(s_names == ["EmissiveBoost", "Progress", "RingWidth"] and v_names == ["RingColor"], "param names changed: %s %s" % (s_names, v_names))
    RESULT["master"] = {"nodes_before": nodes_before, "nodes_after": mel.get_num_material_expressions(mat), "nodes_added": g.n,
                        "params_reused": sorted(g.reused), "blend_mode": str(mat.get_editor_property("blend_mode")),
                        "shading_model": str(mat.get_editor_property("shading_model")),
                        "graph": "opacity = clamp((ring_mask^%s) * (EmissiveBoost/%s) * (1-Progress^2)); emissive = RingColor * %s/pi" % (
                            RING_BODY_POW, RING_GAIN_DIV, SUN["lux"])}
    print("AC130_MASTER: %s %s" % (path, json.dumps(RESULT["master"], sort_keys=True)))

    # ---- instances: dark dusty RingColor; scalars unchanged
    for name, scalars in SHOCK_SCALARS.items():
        ipath = MI_DIR + "/" + name
        mi = unreal.load_asset(ipath)
        rgb = NEW_RING_COLORS[name]
        need(mel.set_material_instance_vector_parameter_value(mi, "RingColor", unreal.LinearColor(r=rgb[0], g=rgb[1], b=rgb[2], a=1.0)),
             name + ": RingColor not on parent")
        mel.update_material_instance(mi)
        need(eal.save_asset(ipath, False), "save failed " + ipath)
        mi = unreal.load_asset(ipath)
        need(mi.get_editor_property("parent").get_name() == "M_VFX_ShockwaveRing", name + " parent")
        c = mel.get_material_instance_vector_parameter_value(mi, "RingColor")
        need(vec_close(c, rgb), name + " RingColor readback mismatch")
        got = {"RingColor": [round(c.r, 4), round(c.g, 4), round(c.b, 4)]}
        for p, v in scalars.items():
            b = mel.get_material_instance_scalar_parameter_value(mi, p)
            need(close(b, v), "%s.%s = %s, expected unchanged %s" % (name, p, b, v))
            got[p] = round(b, 4)
        RESULT["instances"][ipath] = {"before": before[name], "after": got}
        print("AC130_MI: %s before %s after %s" % (ipath, json.dumps(before[name], sort_keys=True), json.dumps(got, sort_keys=True)))

    check_unchanged()
    RESULT["status"] = "OK"


def finish():
    try:
        with open(os.path.join(unreal.Paths.project_saved_dir(), "AC130_VFX_result.json"), "w") as fh:
            json.dump(RESULT, fh, indent=2)
    except Exception as exc:  # noqa
        unreal.log_error("AC130_ERROR: could not write result json: %s" % exc)
    print("AC130_RESULT: " + RESULT["status"])
    try:
        w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        unreal.SystemLibrary.execute_console_command(w, "QUIT_EDITOR")
    except Exception as exc:  # noqa
        warn("quit request failed: %s" % exc)


try:
    main()
except Exception as exc:  # noqa
    RESULT["errors"].append(str(exc))
    unreal.log_error("AC130_ERROR: %s" % exc)
    unreal.log_error(traceback.format_exc())
finally:
    finish()