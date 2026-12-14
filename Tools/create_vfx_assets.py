"""
create_vfx_assets.py  --  Lumen AC-130 Lighting, Task 9a (VFX master materials + instances; options, nothing locked)
Builds 4 texture-free, ALU-only VFX masters + 10 instances under /Game/AC130/Materials/VFX:
  M_VFX_ExplosionCore  (Masked, Unlit, two-sided, clip 0.33)  -> MI_VFX_Explosion_105mm / _40mm / _25mm
  M_VFX_ShockwaveRing  (Translucent, Unlit, two-sided)        -> MI_VFX_Shockwave_105mm / _40mm
  M_VFX_SmokePlume     (Translucent, Unlit, two-sided)        -> MI_VFX_Smoke_Impact / _Wreck
  M_VFX_TracerStreak   (Masked, Unlit, two-sided, clip 0.15)  -> MI_VFX_Tracer_25mm / _40mm / _105mm
Masked blend on the explosion + tracer keeps CustomDepth/stencil 1 clean for M_PP_AC130_FLIR.
Noise = deterministic domain-warped multi-octave sine turbulence (no textures, no MaterialExpressionNoise).
Idempotent: existing VFX assets are deleted and recreated. Touches nothing outside /Game/AC130/Materials/VFX.

Run (UE 5.9, GPU path; materials cannot compile under -NullRHI):
  UnrealEditor-Cmd.exe AC130.uproject /Engine/Maps/Entry -ExecutePythonScript=Tools/create_vfx_assets.py -unattended -nop4 -nosplash
"""
import json
import math
import os
import traceback

import unreal

VFX_DIR = "/Game/AC130/Materials/VFX"
MI_DIR = VFX_DIR + "/Instances"
TAU = 2.0 * math.pi

RESULT = {"status": "FAIL", "errors": [], "masters": {}, "instances": {}}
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


class Graph(object):
    """Thin MaterialEditingLibrary wrapper so graphs read like the formulas (same helper as create_sensor_looks.py)."""

    def __init__(self, mat):
        self.mat = mat
        self.n = 0

    def node(self, cls, **props):
        self.n += 1
        x, y = -3000 + 220 * (self.n % 12), -800 + 150 * (self.n // 12)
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

    def c1(self, v):
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def c2(self, a, b):
        return self.node(unreal.MaterialExpressionConstant2Vector, r=float(a), g=float(b))

    def c3(self, a, b, c):
        return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(r=a, g=b, b=c, a=1.0))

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

    def dot(self, a, b):
        return self.bin(unreal.MaterialExpressionDotProduct, a, b)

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

    def sin(self, src):                                                       # radians
        return self.unary(unreal.MaterialExpressionSine, src, period=TAU)

    def clamp(self, src, lo=0.0, hi=1.0):
        return self.unary(unreal.MaterialExpressionClamp, src, min_default=float(lo), max_default=float(hi))

    def lerp(self, a, b, alpha):
        e = self.node(unreal.MaterialExpressionLinearInterpolate)
        self.link(a, e, "A")
        self.link(b, e, "B")
        self.link(alpha, e, "Alpha")
        return e

    def uv(self):
        return self.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)

    def time(self):
        return self.node(unreal.MaterialExpressionTime)

    def turbulence(self, p, dirs, t):
        """Deterministic 3-octave domain-warped sine turbulence in [0,1].
        n1 = sin(dot(p,d1) + 1.0t); n2 = sin(dot(2.03p,d2) + 1.7n1 - 1.3t); n3 = sin(dot(4.01p,d3) + 1.3n2 + 2.1t)
        turb = 0.5 + 0.5*(0.5n1 + 0.3n2 + 0.2n3)"""
        d1, d2, d3 = dirs
        n1 = self.sin(self.add(self.dot(p, d1), self.mul(t, k=1.0)))
        n2 = self.sin(self.add(self.add(self.dot(self.mul(p, k=2.03), d2), self.mul(n1, k=1.7)), self.mul(t, k=-1.3)))
        n3 = self.sin(self.add(self.add(self.dot(self.mul(p, k=4.01), d3), self.mul(n2, k=1.3)), self.mul(t, k=2.1)))
        s = self.add(self.add(self.mul(n1, k=0.5), self.mul(n2, k=0.3)), self.mul(n3, k=0.2))
        return self.add(self.mul(s, k=0.5), k=0.5)


# ---- graphs ----------------------------------------------------------------------
def build_explosion(g):
    progress = g.scalar("Progress", 0.0)
    boost = g.scalar("EmissiveBoost", 20.0)
    nscale = g.scalar("NoiseScale", 0.015)
    core = g.vector("CoreColor", (1.0, 0.92, 0.75))
    mid = g.vector("MidColor", (1.0, 0.42, 0.08))
    edge_c = g.vector("EdgeColor", (0.10, 0.04, 0.02))
    # object-local position (stable per explosion actor) * NoiseScale, animated by Time
    local = g.sub(g.node(unreal.MaterialExpressionWorldPosition), g.node(unreal.MaterialExpressionObjectPositionWS))
    p = g.mul(local, nscale)
    t = g.time()
    turb = g.turbulence(p, (g.c3(1.7, 9.2, 4.1), g.c3(-6.3, 2.9, 7.7), g.c3(5.1, -8.3, 3.3)), t)
    # radial falloff: Fresnel (0 facing camera / centre -> 1 silhouette edge)
    fres = g.node(unreal.MaterialExpressionFresnel)
    try:
        setp(fres, "exponent", 2.0)
    except RuntimeError as exc:
        warn("Fresnel exponent left at default: %s" % exc)
    r = g.clamp(g.mul(fres, k=1.5))
    # heat = clamp(1 - 0.85r + 0.6(turb-0.5)); colour ramp Edge -> Mid -> Core
    heat = g.clamp(g.add(g.add(g.mul(r, k=-0.85), k=1.0), g.mul(g.sub(turb, k=0.5), k=0.6)))
    col = g.lerp(edge_c, mid, g.clamp(g.mul(heat, k=2.0)))
    col = g.lerp(col, core, g.clamp(g.sub(g.mul(heat, k=2.0), k=1.0)))
    fade = g.add(g.mul(progress, k=-0.65), k=1.0)                                     # 1 - 0.65*Progress
    emissive = g.mul(g.mul(col, boost), fade)
    # erosion: clamp(0.5turb + 0.5(1-r) + 0.5 - 1.6Progress); >=0.5 at P=0 (all visible), <=-0.1 at P=1 (gone)
    m = g.add(g.add(g.mul(turb, k=0.5), g.mul(g.one_minus(r), k=0.5)), k=0.5)
    opacity_mask = g.clamp(g.sub(m, g.mul(progress, k=1.6)))
    return {"MP_EMISSIVE_COLOR": emissive, "MP_OPACITY_MASK": opacity_mask}


def build_shockwave(g):
    progress = g.scalar("Progress", 0.25)
    width = g.scalar("RingWidth", 0.12)
    boost = g.scalar("EmissiveBoost", 6.0)
    color = g.vector("RingColor", (0.90, 0.70, 0.45))
    r = g.mul(g.dist(g.uv(), g.c2(0.5, 0.5)), k=2.0)                                  # 0 centre -> 1 disc edge
    w = g.mul(width, g.add(g.mul(progress, k=-0.4), k=1.0))                          # thins 40% as it expands
    ring = g.clamp(g.one_minus(g.div(g.absv(g.sub(r, progress)), w)))                # 1 at r == Progress
    edge = g.clamp(g.mul(g.one_minus(r), k=8.0))                                     # soft fade as r -> 1
    ring_mask = g.mul(ring, edge)
    emissive = g.mul(g.mul(color, boost), ring_mask)
    opacity = g.clamp(g.mul(ring_mask, g.one_minus(progress)))
    return {"MP_EMISSIVE_COLOR": emissive, "MP_OPACITY": opacity}


def build_smoke(g):
    opac = g.scalar("SmokeOpacity", 0.65)
    speed = g.scalar("ScrollSpeed", 0.35)
    nscale = g.scalar("NoiseScale", 4.0)
    progress = g.scalar("Progress", 0.0)
    color = g.vector("SmokeColor", (0.35, 0.33, 0.30))
    uv = g.uv()
    t = g.time()
    pan = g.mul(g.c2(0.0, 1.0), g.mul(t, speed))                                     # +V pan = pattern rises on screen
    p = g.mul(g.add(uv, pan), nscale)
    noise_val = g.turbulence(p, (g.c2(1.7, 9.2), g.c2(-6.3, 2.9), g.c2(5.1, -8.3)), g.mul(t, k=0.35))
    density = g.clamp(g.mul(g.sub(noise_val, k=0.25), k=1.6))
    radial = g.clamp(g.one_minus(g.mul(g.dist(uv, g.c2(0.5, 0.5)), k=2.0)))
    y = g.mask(uv, g=True)
    vfade = g.mul(g.clamp(g.mul(y, k=4.0)), g.clamp(g.mul(g.one_minus(y), k=4.0)))
    emissive = g.mul(color, g.add(g.mul(noise_val, k=0.35), k=0.65))
    opacity = g.clamp(g.mul(g.mul(g.mul(g.mul(density, radial), vfade), opac), g.one_minus(progress)))
    return {"MP_EMISSIVE_COLOR": emissive, "MP_OPACITY": opacity}


def build_tracer(g):
    boost = g.scalar("EmissiveBoost", 20.0)
    color = g.vector("TracerColor", (1.0, 0.75, 0.40))
    uv = g.uv()
    v_grad = g.mask(uv, g=True)                                                       # 1 bright nose -> 0 tail
    u = g.mask(uv, r=True)
    u_taper = g.clamp(g.one_minus(g.mul(g.mul(g.absv(g.sub(u, k=0.5)), k=2.0), g.one_minus(v_grad))))
    emissive = g.mul(g.mul(color, boost), g.add(g.mul(v_grad, k=0.75), k=0.25))
    return {"MP_EMISSIVE_COLOR": emissive, "MP_OPACITY_MASK": g.mul(v_grad, u_taper)}


MASTERS = {
    # name: (builder, blend, clip or None, scalars{name: default}, vectors{name: default})
    "M_VFX_ExplosionCore": (build_explosion, "BLEND_MASKED", 0.33,
                            {"Progress": 0.0, "EmissiveBoost": 20.0, "NoiseScale": 0.015},
                            {"CoreColor": (1.0, 0.92, 0.75), "MidColor": (1.0, 0.42, 0.08), "EdgeColor": (0.10, 0.04, 0.02)}),
    "M_VFX_ShockwaveRing": (build_shockwave, "BLEND_TRANSLUCENT", None,
                            {"Progress": 0.25, "RingWidth": 0.12, "EmissiveBoost": 6.0}, {"RingColor": (0.90, 0.70, 0.45)}),
    "M_VFX_SmokePlume": (build_smoke, "BLEND_TRANSLUCENT", None,
                         {"SmokeOpacity": 0.65, "ScrollSpeed": 0.35, "NoiseScale": 4.0, "Progress": 0.0}, {"SmokeColor": (0.35, 0.33, 0.30)}),
    "M_VFX_TracerStreak": (build_tracer, "BLEND_MASKED", 0.15, {"EmissiveBoost": 20.0}, {"TracerColor": (1.0, 0.75, 0.40)}),
}

INSTANCES = {
    # name: (parent, scalars, vectors)
    "MI_VFX_Explosion_105mm": ("M_VFX_ExplosionCore", {"Progress": 0.0, "EmissiveBoost": 25.0, "NoiseScale": 0.012},
                               {"CoreColor": (1.0, 0.96, 0.88), "MidColor": (1.0, 0.48, 0.10), "EdgeColor": (0.12, 0.05, 0.02)}),
    "MI_VFX_Explosion_40mm": ("M_VFX_ExplosionCore", {"Progress": 0.0, "EmissiveBoost": 18.0, "NoiseScale": 0.018},
                              {"CoreColor": (1.0, 0.82, 0.50), "MidColor": (1.0, 0.52, 0.12), "EdgeColor": (0.15, 0.06, 0.02)}),
    "MI_VFX_Explosion_25mm": ("M_VFX_ExplosionCore", {"Progress": 0.0, "EmissiveBoost": 14.0, "NoiseScale": 0.028},
                              {"CoreColor": (1.0, 0.95, 0.78), "MidColor": (1.0, 0.65, 0.22), "EdgeColor": (0.20, 0.08, 0.03)}),
    "MI_VFX_Shockwave_105mm": ("M_VFX_ShockwaveRing", {"Progress": 0.25, "RingWidth": 0.16, "EmissiveBoost": 8.0},
                               {"RingColor": (1.0, 0.72, 0.38)}),
    "MI_VFX_Shockwave_40mm": ("M_VFX_ShockwaveRing", {"Progress": 0.25, "RingWidth": 0.08, "EmissiveBoost": 5.0},
                              {"RingColor": (0.95, 0.78, 0.55)}),
    "MI_VFX_Smoke_Impact": ("M_VFX_SmokePlume", {"Progress": 0.0, "SmokeOpacity": 0.70, "ScrollSpeed": 0.25, "NoiseScale": 4.0},
                            {"SmokeColor": (0.42, 0.37, 0.30)}),
    "MI_VFX_Smoke_Wreck": ("M_VFX_SmokePlume", {"Progress": 0.0, "SmokeOpacity": 0.78, "ScrollSpeed": 0.45, "NoiseScale": 3.0},
                           {"SmokeColor": (0.08, 0.08, 0.085)}),
    "MI_VFX_Tracer_25mm": ("M_VFX_TracerStreak", {"EmissiveBoost": 18.0}, {"TracerColor": (1.0, 0.85, 0.60)}),
    "MI_VFX_Tracer_40mm": ("M_VFX_TracerStreak", {"EmissiveBoost": 22.0}, {"TracerColor": (1.0, 0.60, 0.20)}),
    "MI_VFX_Tracer_105mm": ("M_VFX_TracerStreak", {"EmissiveBoost": 28.0}, {"TracerColor": (1.0, 0.90, 0.65)}),
}


def close(a, b):
    return abs(a - b) < 1e-4


def vec_close(c, rgb):
    return close(c.r, rgb[0]) and close(c.g, rgb[1]) and close(c.b, rgb[2])


def fresh(path):
    if eal.does_asset_exist(path):
        need(eal.delete_asset(path), "could not delete old " + path)
        say("deleted old " + path)


def make_master(name, spec):
    builder, blend, clip, scalars, vectors = spec
    path = VFX_DIR + "/" + name
    fresh(path)
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mat = at.create_asset(name, VFX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    need(mat is not None, "could not create " + path)
    setp(mat, "material_domain", unreal.MaterialDomain.MD_SURFACE)
    setp(mat, "blend_mode", getattr(unreal.BlendMode, blend))
    setp(mat, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(mat, "two_sided", True)
    if clip is not None:
        setp(mat, "opacity_mask_clip_value", float(clip))
    outs = builder(Graph(mat))
    for prop, node in outs.items():
        need(mel.connect_material_property(node, "", getattr(unreal.MaterialProperty, prop)), "%s: connect %s failed" % (name, prop))
    mel.recompile_material(mat)
    need(eal.save_asset(path, False), "save failed " + path)
    mat = unreal.load_asset(path)
    # ---- readback: settings, exact parameter name sets, defaults
    need(mat.get_editor_property("blend_mode") == getattr(unreal.BlendMode, blend), name + " blend_mode readback")
    need(mat.get_editor_property("shading_model") == unreal.MaterialShadingModel.MSM_UNLIT, name + " shading_model readback")
    need(mat.get_editor_property("two_sided") is True, name + " two_sided readback")
    if clip is not None:
        need(close(mat.get_editor_property("opacity_mask_clip_value"), clip), name + " clip readback")
    s_names = sorted(str(p) for p in mel.get_scalar_parameter_names(mat))
    v_names = sorted(str(p) for p in mel.get_vector_parameter_names(mat))
    need(s_names == sorted(scalars), "%s scalar names %s != %s" % (name, s_names, sorted(scalars)))
    need(v_names == sorted(vectors), "%s vector names %s != %s" % (name, v_names, sorted(vectors)))
    for p, v in scalars.items():
        b = mel.get_material_default_scalar_parameter_value(mat, p)
        need(close(b, v), "%s default %s = %s != %s" % (name, p, b, v))
    for p, rgb in vectors.items():
        need(vec_close(mel.get_material_default_vector_parameter_value(mat, p), rgb), "%s default %s mismatch" % (name, p))
    count = mel.get_num_material_expressions(mat)
    rec = {"blend_mode": blend, "shading_model": "MSM_UNLIT", "two_sided": True, "opacity_mask_clip_value": clip,
           "expressions": count, "scalars": scalars, "vectors": {k: list(v) for k, v in vectors.items()}, "outputs": sorted(outs)}
    RESULT["masters"][path] = rec
    print("AC130_MASTER: %s %s" % (path, json.dumps(rec, sort_keys=True)))
    return mat


def make_instance(name, parent, mat, scalars, vectors, master_spec):
    path = MI_DIR + "/" + name
    fresh(path)
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mi = at.create_asset(name, MI_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    need(mi is not None, "could not create " + path)
    mel.set_material_instance_parent(mi, mat)
    for p, v in scalars.items():
        need(p in master_spec[3], "%s: %s is not a master scalar" % (name, p))
        need(mel.set_material_instance_scalar_parameter_value(mi, p, float(v)), "%s: scalar %s not on parent" % (name, p))
    for p, rgb in vectors.items():
        need(p in master_spec[4], "%s: %s is not a master vector" % (name, p))
        need(mel.set_material_instance_vector_parameter_value(mi, p, unreal.LinearColor(r=rgb[0], g=rgb[1], b=rgb[2], a=1.0)),
             "%s: vector %s not on parent" % (name, p))
    mel.update_material_instance(mi)
    need(eal.save_asset(path, False), "save failed " + path)
    mi = unreal.load_asset(path)
    need(mi.get_editor_property("parent").get_name() == parent, name + " parent readback mismatch")
    got = {}
    for p, v in scalars.items():
        b = mel.get_material_instance_scalar_parameter_value(mi, p)
        need(close(b, v), "%s.%s readback %s != %s" % (name, p, b, v))
        got[p] = round(b, 4)
    for p, rgb in vectors.items():
        b = mel.get_material_instance_vector_parameter_value(mi, p)
        need(vec_close(b, rgb), "%s.%s vector readback mismatch" % (name, p))
        got[p] = [round(b.r, 4), round(b.g, 4), round(b.b, 4)]
    RESULT["instances"][path] = {"parent": parent, "params": got}
    print("AC130_MI: %s (parent %s) %s" % (path, parent, json.dumps(got, sort_keys=True)))


def main():
    say("engine version: %s" % unreal.SystemLibrary.get_engine_version())
    for d in (VFX_DIR, MI_DIR):
        eal.make_directory(d)
    # instances first-deleted so masters can be recreated without dangling references
    for name in INSTANCES:
        fresh(MI_DIR + "/" + name)
    mats = {name: make_master(name, spec) for name, spec in MASTERS.items()}
    for name, (parent, scalars, vectors) in INSTANCES.items():
        make_instance(name, parent, mats[parent], scalars, vectors, MASTERS[parent])
    need(len(RESULT["masters"]) == 4 and len(RESULT["instances"]) == 10, "expected 4 masters + 10 instances")
    RESULT["status"] = "OK"


def finish():
    try:
        out = os.path.join(unreal.Paths.project_saved_dir(), "AC130_VFX_result.json")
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