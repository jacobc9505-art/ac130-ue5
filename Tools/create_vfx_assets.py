"""
create_vfx_assets.py  --  Lumen AC-130 Lighting, Task 9a (VFX master materials + instances; options, nothing locked)
Builds 4 texture-free, ALU-only VFX masters + 10 instances under /Game/AC130/Materials/VFX:
  M_VFX_ExplosionCore  (Masked, Unlit, two-sided, clip 0.33)  -> MI_VFX_Explosion_105mm / _40mm / _25mm
  M_VFX_ShockwaveRing  (Translucent, Unlit, two-sided)        -> MI_VFX_Shockwave_105mm / _40mm
  M_VFX_SmokePlume     (Translucent, Unlit, two-sided)        -> MI_VFX_Smoke_Impact / _Wreck
  M_VFX_TracerStreak   (Masked, Unlit, two-sided, clip 0.15)  -> MI_VFX_Tracer_25mm / _40mm / _105mm
Masked blend on the explosion + tracer keeps CustomDepth/stencil 1 clean for M_PP_AC130_FLIR.
Noise = deterministic domain-warped multi-octave sine turbulence (no textures, no MaterialExpressionNoise).
Idempotent: existing masters are patched in place WITHOUT deleting nodes (Forge's C++ CDOs load these materials at
editor startup, so their expressions are rooted and delete_all_material_expressions asserts !IsRooted): the existing
parameter nodes are reused, a fresh graph is built beside the old one and the material outputs are rewired to it; the
old non-parameter nodes are left unconnected (not compiled). Instances are only re-saved if a value differs. Touches nothing outside /Game/AC130/Materials/VFX (the test-range map is only loaded read-only).

Task 9c (visibility under the locked manual exposure, EV100 ~12.89 => exposure scale ~1/9100):
  * Explosion / Tracer / Shockwave emissive is multiplied by EyeAdaptationInverse (exposure-independent) and a fixed
    display calibration (EXPLOSION/TRACER 0.25, SHOCKWAVE 0.5), so EmissiveBoost 14-28 lands at ~3.5-7 on screen
    (Pass 7 placeholder: clamped white BasicShapeMaterial in a 100 klux sun => ~3.5).
  * Smoke stays Unlit but its colour is treated as an albedo lit by the map sun: emissive = SmokeColor*shade*SunLux/pi
    (SunLux read from the map's DirectionalLight), so it tracks the exposure exactly like the sunlit ground.
  * Smoke opacity reshaped (mean coverage ~0.24 instead of ~0.07 at Progress 0; fade 1-Progress^2). Scroll direction unchanged.
  * Optional sanity shot (env AC130_VFX_SHOT=1): SceneCapture2D of a 105mm impact in the test range, exported to Saved/.

Run (UE 5.9, GPU path; materials cannot compile under -NullRHI):
  UnrealEditor-Cmd.exe AC130.uproject /Engine/Maps/Entry -ExecutePythonScript=Tools/create_vfx_assets.py -unattended -nop4 -nosplash
"""
import json
import math
import os
import time
import traceback

import unreal

VFX_DIR = "/Game/AC130/Materials/VFX"
MI_DIR = VFX_DIR + "/Instances"
TAU = 2.0 * math.pi
MAP_PATH = "/Game/AC130/Maps/L_AC130_TestRange"
CAL_EXPLOSION = 0.25     # display-space multiplier after EyeAdaptationInverse (EmissiveBoost 25 -> ~6.25 on screen)
CAL_TRACER = 0.25
CAL_SHOCKWAVE = 0.5
SUN_LUX_DEFAULT = 100000.0
SUN = {"lux": SUN_LUX_DEFAULT, "source": "default"}
SHOT = os.environ.get("AC130_VFX_SHOT", "") == "1"

RESULT = {"status": "FAIL", "errors": [], "masters": {}, "instances": {}, "exposure": {}, "eye_adaptation_inverse": None}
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

    def __init__(self, mat, reuse=None):
        self.mat = mat
        self.n = 0
        self.reuse = reuse or {}
        self.reused = []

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
        if name in self.reuse:                                   # existing parameter node (cannot be deleted)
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

    def eye_inv(self):
        """1/exposure: UE 5.9 EyeAdaptationInverse (LightValue/Alpha unconnected => 1.0 * InverseExposure)."""
        if hasattr(unreal, "MaterialExpressionEyeAdaptationInverse"):
            RESULT["eye_adaptation_inverse"] = "MaterialExpressionEyeAdaptationInverse"
            return self.node(unreal.MaterialExpressionEyeAdaptationInverse)
        if hasattr(unreal, "MaterialExpressionEyeAdaptation"):
            RESULT["eye_adaptation_inverse"] = "1/MaterialExpressionEyeAdaptation"
            return self.div(self.c1(1.0), self.node(unreal.MaterialExpressionEyeAdaptation))
        warn("no eye adaptation expression; baking 1/exposure for EV100 12.89")
        RESULT["eye_adaptation_inverse"] = "baked 9108"
        return self.c1(1.2 * 2.0 ** 12.89)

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
    emissive = g.mul(g.mul(g.mul(col, boost), fade), g.mul(g.eye_inv(), k=CAL_EXPLOSION))   # 9c: exposure-independent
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
    emissive = g.mul(g.mul(g.mul(color, boost), ring_mask), g.mul(g.eye_inv(), k=CAL_SHOCKWAVE))   # 9c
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
    # 9c: fuller body (mean coverage ~0.24 vs ~0.07), fade 1-Progress^2 so it holds through mid-life
    density = g.clamp(g.sub(g.mul(noise_val, k=1.8), k=0.05))                         # clamp(1.8n - 0.05)
    radial = g.clamp(g.mul(g.one_minus(g.mul(g.dist(uv, g.c2(0.5, 0.5)), k=2.0)), k=2.2))   # clamp(2.2(1-2d))
    y = g.mask(uv, g=True)
    vfade = g.mul(g.clamp(g.mul(y, k=5.0)), g.clamp(g.mul(g.one_minus(y), k=5.0)))
    fade = g.one_minus(g.mul(progress, progress))                                     # 1 - Progress^2
    # 9c: SmokeColor is an albedo lit by the map sun: emissive = albedo*shade*SunLux/pi (tracks exposure like the ground)
    emissive = g.mul(g.mul(color, g.add(g.mul(noise_val, k=0.35), k=0.65)), g.c1(SUN["lux"] / math.pi))
    opacity = g.clamp(g.mul(g.mul(g.mul(g.mul(density, radial), vfade), opac), fade))
    return {"MP_EMISSIVE_COLOR": emissive, "MP_OPACITY": opacity}


def build_tracer(g):
    boost = g.scalar("EmissiveBoost", 20.0)
    color = g.vector("TracerColor", (1.0, 0.75, 0.40))
    uv = g.uv()
    v_grad = g.mask(uv, g=True)                                                       # 1 bright nose -> 0 tail
    u = g.mask(uv, r=True)
    u_taper = g.clamp(g.one_minus(g.mul(g.mul(g.absv(g.sub(u, k=0.5)), k=2.0), g.one_minus(v_grad))))
    emissive = g.mul(g.mul(g.mul(color, boost), g.add(g.mul(v_grad, k=0.75), k=0.25)), g.mul(g.eye_inv(), k=CAL_TRACER))   # 9c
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


def collect_params(mat):
    """Parameter nodes reachable from the material outputs (walks the graph; no deletion)."""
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


def make_master(name, spec):
    builder, blend, clip, scalars, vectors = spec
    path = VFX_DIR + "/" + name
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mat = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    reuse, before = {}, 0
    if mat is not None:
        before = mel.get_num_material_expressions(mat)
        reuse = collect_params(mat)
        need(sorted(reuse) == sorted(list(scalars) + list(vectors)),
             "%s: existing params %s != expected %s" % (name, sorted(reuse), sorted(list(scalars) + list(vectors))))
        say("master %s: patching in place (%d existing nodes, reusing params %s)" % (path, before, sorted(reuse)))
    else:
        mat = at.create_asset(name, VFX_DIR, unreal.Material, unreal.MaterialFactoryNew())
        need(mat is not None, "could not create " + path)
    setp(mat, "material_domain", unreal.MaterialDomain.MD_SURFACE)
    setp(mat, "blend_mode", getattr(unreal.BlendMode, blend))
    setp(mat, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    setp(mat, "two_sided", True)
    if clip is not None:
        setp(mat, "opacity_mask_clip_value", float(clip))
    graph = Graph(mat, reuse)
    outs = builder(graph)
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
    rec = {"patched_in_place": bool(reuse), "nodes_before": before, "nodes_added": graph.n, "params_reused": sorted(graph.reused),
           "blend_mode": str(mat.get_editor_property("blend_mode")), "shading_model": str(mat.get_editor_property("shading_model")), "two_sided": True, "opacity_mask_clip_value": clip,
           "expressions": count, "scalars": scalars, "vectors": {k: list(v) for k, v in vectors.items()}, "outputs": sorted(outs)}
    RESULT["masters"][path] = rec
    print("AC130_MASTER: %s %s" % (path, json.dumps(rec, sort_keys=True)))
    return mat


def make_instance(name, parent, mat, scalars, vectors, master_spec):
    path = MI_DIR + "/" + name
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if mi is not None and mi.get_editor_property("parent") is not None and mi.get_editor_property("parent").get_name() == parent \
            and all(close(mel.get_material_instance_scalar_parameter_value(mi, p), v) for p, v in scalars.items()) \
            and all(vec_close(mel.get_material_instance_vector_parameter_value(mi, p), rgb) for p, rgb in vectors.items()):
        status = "unchanged"
    else:
        status = "written"
        if mi is None:
            mi = at.create_asset(name, MI_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            need(mi is not None, "could not create " + path)
        _write_instance(mi, name, path, mat, scalars, vectors, master_spec)
        mi = unreal.load_asset(path)
    _verify_instance(mi, name, path, parent, scalars, vectors, status)


def _write_instance(mi, name, path, mat, scalars, vectors, master_spec):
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


def _verify_instance(mi, name, path, parent, scalars, vectors, status):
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
    RESULT["instances"][path] = {"parent": parent, "params": got, "status": status}
    print("AC130_MI: %s (parent %s, %s) %s" % (path, parent, status, json.dumps(got, sort_keys=True)))


def gp(obj, name, default=None):
    try:
        return obj.get_editor_property(name)
    except Exception:  # noqa
        return default


def read_scene():
    """Read-only: sun lux, manual exposure and fog in the test range (evidence for the 9c root cause)."""
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not eal.does_asset_exist(MAP_PATH) or not les.load_level(MAP_PATH):
        warn("test range map not loaded; using default sun %.0f lux" % SUN_LUX_DEFAULT)
        return False
    actors = eas.get_all_level_actors()
    suns = [a for a in actors if isinstance(a, unreal.DirectionalLight)]
    if suns:
        lc = suns[0].get_component_by_class(unreal.DirectionalLightComponent)
        lux = float(gp(lc, "intensity", SUN_LUX_DEFAULT))
        SUN.update({"lux": lux, "source": suns[0].get_actor_label(), "rotation": str(suns[0].get_actor_rotation())})
    print("AC130_SCENE: sun %s" % json.dumps(SUN))
    for a in actors:
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property("settings")
            rec = {k: str(gp(s, k)) for k in ("override_auto_exposure_method", "auto_exposure_method", "auto_exposure_bias",
                                             "auto_exposure_apply_physical_camera_exposure", "camera_shutter_speed", "camera_iso",
                                             "depth_of_field_fstop", "override_camera_shutter_speed", "override_camera_iso",
                                             "override_depth_of_field_fstop")}
            rec["unbound"] = str(gp(a, "unbound"))
            try:
                n, t, iso = float(gp(s, "depth_of_field_fstop")), float(gp(s, "camera_shutter_speed")), float(gp(s, "camera_iso"))
                ev100 = math.log2(n * n * t * 100.0 / iso)
                bias = float(gp(s, "auto_exposure_bias", 0.0))
                scale = 2.0 ** bias / (1.2 * 2.0 ** ev100)
                rec.update({"EV100": round(ev100, 3), "exposure_scale": scale, "one_over_exposure": round(1.0 / scale, 1)})
                old = {"explosion_105_core": [round(c * 25.0 * scale, 5) for c in (1.0, 0.96, 0.88)],
                       "explosion_105_mid": [round(c * 25.0 * scale, 5) for c in (1.0, 0.48, 0.10)],
                       "smoke_impact": [round(c * scale, 6) for c in (0.42, 0.37, 0.30)],
                       "sunlit_grey_0.3_albedo": round(0.3 * SUN["lux"] / math.pi * scale, 3)}
                rec["old_9a_scene_color_after_exposure"] = old
                RESULT["exposure"][a.get_actor_label()] = rec
            except Exception as exc:  # noqa
                rec["ev_calc_error"] = str(exc)
            print("AC130_SCENE: PPV %s %s" % (a.get_actor_label(), json.dumps(rec, sort_keys=True)))
        elif isinstance(a, unreal.ExponentialHeightFog):
            c = a.get_component_by_class(unreal.ExponentialHeightFogComponent)
            print("AC130_SCENE: fog %s density=%s inscatter_luminance=%s inscatter_color=%s" % (
                a.get_actor_label(), gp(c, "fog_density"), gp(c, "fog_inscattering_luminance"), gp(c, "fog_inscattering_color")))
        elif isinstance(a, unreal.SkyAtmosphere) or isinstance(a, unreal.SkyLight):
            print("AC130_SCENE: %s %s" % (type(a).__name__, a.get_actor_label()))
    return True


# ---- optional sanity shot (runs on editor ticks after the assets are saved) -------------
SHOTSTATE = {"handle": None, "t0": 0.0, "ticks": 0, "phase": 0, "actors": [], "out": {}}


def shot_setup():
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    sphere = unreal.load_asset("/Engine/BasicShapes/Sphere")
    plane = unreal.load_asset("/Engine/BasicShapes/Plane")

    def mesh(label, m, mi, loc, rot, scale, scalars):
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        a.set_actor_label("AC130_TMP_" + label)
        c = a.static_mesh_component
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_static_mesh(m)
        c.set_material(0, unreal.load_asset(MI_DIR + "/" + mi))
        c.set_cast_shadow(False)
        a.set_actor_scale3d(scale)
        for k, v in scalars.items():
            c.set_scalar_parameter_value_on_materials(k, v)
        SHOTSTATE["actors"].append(a)

    down = unreal.Vector(0, 0, -1)
    rot_a = unreal.MathLibrary.make_rot_from_xy(unreal.Vector(1, 0, 0), down)
    rot_b = unreal.MathLibrary.make_rot_from_xy(unreal.Vector(0, 1, 0), down)
    zero = unreal.Rotator(0, 0, 0)
    # 105mm impact at the origin (blast radius 15 m): 20 m fireball, ground shockwave plane, crossed dust planes (Forge layout)
    mesh("Fireball", sphere, "MI_VFX_Explosion_105mm", unreal.Vector(0, 0, 1000), zero, unreal.Vector(20, 20, 20), {"Progress": 0.15})
    mesh("Shock", plane, "MI_VFX_Shockwave_105mm", unreal.Vector(0, 0, 30), zero, unreal.Vector(75, 75, 1), {"Progress": 0.35})
    mesh("DustA", plane, "MI_VFX_Smoke_Impact", unreal.Vector(0, 0, 1200), rot_a, unreal.Vector(33, 24, 1), {"Progress": 0.2})
    mesh("DustB", plane, "MI_VFX_Smoke_Impact", unreal.Vector(0, 0, 1200), rot_b, unreal.Vector(33, 24, 1), {"Progress": 0.2})
    # wreck smoke column 40 m away (to the left in frame)
    mesh("WreckA", plane, "MI_VFX_Smoke_Wreck", unreal.Vector(0, -4000, 1500), rot_a, unreal.Vector(12, 30, 1), {"Progress": 0.0})
    mesh("WreckB", plane, "MI_VFX_Smoke_Wreck", unreal.Vector(0, -4000, 1500), rot_b, unreal.Vector(12, 30, 1), {"Progress": 0.0})

    cam = unreal.Vector(100000, 0, 100000)                    # CamBookmark 01/02 position
    target = unreal.Vector(0, -1000, 800)
    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, cam, unreal.MathLibrary.find_look_at_rotation(cam, target))
    cap.set_actor_label("AC130_TMP_Capture")
    SHOTSTATE["actors"].append(cap)
    cc = cap.get_component_by_class(unreal.SceneCaptureComponent2D)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1280, 720, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cc.set_editor_property("fov_angle", 12.0)                 # CamBookmark 02 zoom
    cc.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    cc.set_editor_property("texture_target", rt)
    cc.set_editor_property("capture_every_frame", False)
    cc.set_editor_property("always_persist_rendering_state", True)
    SHOTSTATE.update({"cc": cc, "rt": rt, "world": world})
    set_blendable("MI_PP_Daylight_OptA")


def set_blendable(mi_name):
    cc = SHOTSTATE["cc"]
    mi = unreal.load_asset("/Game/AC130/Materials/Sensors/Instances/" + mi_name)      # read-only use of the sensor PP
    s = cc.get_editor_property("post_process_settings")
    s.set_editor_property("weighted_blendables", unreal.WeightedBlendables(array=[unreal.WeightedBlendable(weight=1.0, object=mi)]))
    cc.set_editor_property("post_process_settings", s)
    cc.set_editor_property("post_process_blend_weight", 1.0)
    SHOTSTATE["pp"] = mi_name


def shot_export(tag):
    world, rt = SHOTSTATE["world"], SHOTSTATE["rt"]
    SHOTSTATE["cc"].capture_scene()
    folder = os.path.join(unreal.Paths.project_saved_dir(), "AC130Shots")
    if not os.path.isdir(folder):
        os.makedirs(folder)
    name = "VFX9c_105mm_%s" % tag
    unreal.RenderingLibrary.export_render_target(world, rt, folder, name)
    samples = {}
    for label, (x, y) in {"fireball_centre": (640, 360), "fireball_upper": (640, 335), "ground_corner": (60, 60),
                          "ring_right": (705, 395), "ring_left": (575, 395), "wreck_smoke": (470, 330)}.items():
        c = unreal.RenderingLibrary.read_render_target_pixel(world, rt, x, y)
        samples[label] = [c.r, c.g, c.b]
    files = [f for f in os.listdir(folder) if f.startswith(name)]
    SHOTSTATE["out"][tag] = {"pp": SHOTSTATE["pp"], "files": [os.path.join(folder, f) for f in files], "pixels_srgb8": samples}
    print("AC130_SHOT: %s %s" % (tag, json.dumps(SHOTSTATE["out"][tag])))


def shot_done():
    try:
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        for a in SHOTSTATE["actors"]:
            eas.destroy_actor(a)
    except Exception as exc:  # noqa
        warn("shot cleanup: %s" % exc)
    try:
        with open(os.path.join(unreal.Paths.project_saved_dir(), "AC130_VFX_shot.json"), "w") as fh:
            json.dump(SHOTSTATE["out"], fh, indent=2)
    except Exception as exc:  # noqa
        warn("shot json: %s" % exc)
    if SHOTSTATE["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(SHOTSTATE["handle"])
        SHOTSTATE["handle"] = None
    quit_editor()


def shot_tick(dt):
    try:
        SHOTSTATE["ticks"] += 1
        el = time.time() - SHOTSTATE["t0"]
        if SHOTSTATE["ticks"] % 10 == 0:
            SHOTSTATE["cc"].capture_scene()                    # keep rendering while shaders finish compiling
        if SHOTSTATE["phase"] == 0 and el > 45.0:
            shot_export("Daylight_OptA")
            set_blendable("MI_PP_NVG_OptA")
            SHOTSTATE["phase"], SHOTSTATE["t1"] = 1, time.time()
        elif SHOTSTATE["phase"] == 1 and time.time() - SHOTSTATE["t1"] > 6.0:
            shot_export("NVG_OptA")
            SHOTSTATE["phase"] = 2
            shot_done()
        elif el > 150.0:
            warn("shot timed out (phase %d)" % SHOTSTATE["phase"])
            shot_done()
    except Exception as exc:  # noqa
        warn("AC130_SHOT_FAIL: %s" % exc)
        SHOTSTATE["phase"] = 9
        shot_done()


def main():
    say("engine version: %s" % unreal.SystemLibrary.get_engine_version())
    for d in (VFX_DIR, MI_DIR):
        eal.make_directory(d)
    read_scene()
    mats = {name: make_master(name, spec) for name, spec in MASTERS.items()}
    for name, (parent, scalars, vectors) in INSTANCES.items():
        make_instance(name, parent, mats[parent], scalars, vectors, MASTERS[parent])
    need(len(RESULT["masters"]) == 4 and len(RESULT["instances"]) == 10, "expected 4 masters + 10 instances")
    print("AC130_CAL: eye_adaptation=%s CAL_EXPLOSION=%s CAL_TRACER=%s CAL_SHOCKWAVE=%s smoke_sun_lux=%s (%s)" % (
        RESULT["eye_adaptation_inverse"], CAL_EXPLOSION, CAL_TRACER, CAL_SHOCKWAVE, SUN["lux"], SUN["source"]))
    RESULT["status"] = "OK"


def quit_editor():
    try:
        w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        unreal.SystemLibrary.execute_console_command(w, "QUIT_EDITOR")
    except Exception as exc:  # noqa
        warn("quit request failed (runner will time out and kill): %s" % exc)


def finish():
    try:
        out = os.path.join(unreal.Paths.project_saved_dir(), "AC130_VFX_result.json")
        with open(out, "w") as fh:
            json.dump(RESULT, fh, indent=2)
    except Exception as exc:  # noqa
        unreal.log_error("AC130_ERROR: could not write result json: %s" % exc)
    print("AC130_RESULT: " + RESULT["status"])
    if SHOT and RESULT["status"] == "OK":
        try:
            shot_setup()
            SHOTSTATE["t0"] = time.time()
            SHOTSTATE["handle"] = unreal.register_slate_post_tick_callback(shot_tick)
            say("sanity shot scheduled on editor ticks")
            return
        except Exception as exc:  # noqa
            warn("AC130_SHOT_FAIL: setup %s" % exc)
            try:
                shot_done()
            except Exception:  # noqa
                pass
            return
    quit_editor()


try:
    main()
except Exception as exc:  # noqa
    RESULT["errors"].append(str(exc))
    unreal.log_error("AC130_ERROR: %s" % exc)
    unreal.log_error(traceback.format_exc())
finally:
    finish()