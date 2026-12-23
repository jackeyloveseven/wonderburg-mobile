import math
import os
import random
import sys
import bpy
import bmesh
from mathutils import Vector, Euler, Matrix

SCRATCH = os.path.dirname(os.path.abspath(__file__))
if SCRATCH not in sys.path:
    sys.path.insert(0, SCRATCH)

from pbr_clay_core import (
    ASSETS_DIR, CC0_DIR, PH_TEX,
    reset_scene, setup_cycles, setup_hdri_world, setup_solid_world,
    add_sun, add_area_light, add_point_light, add_camera,
    make_tactile_mat, upgrade_cc0_textured_mat, upgrade_kaykit_nature_mat,
    import_gltf_pack, smooth_bevel, srgb_to_linear
)
from clay_craft_kit import build_plush_clay_tree


def create_grid_surface(name, x_span, y_center, y_depth, segs_x, segs_y, height_fn, mat):
    bm = bmesh.new()
    verts = []
    for iy in range(segs_y + 1):
        row = []
        v = iy / float(segs_y)
        y = y_center + (v - 0.5) * y_depth
        for ix in range(segs_x + 1):
            u = ix / float(segs_x)
            x = (u - 0.5) * x_span
            z = height_fn(x, y, u, v)
            row.append(bm.verts.new((x, y, z)))
        verts.append(row)
    for iy in range(segs_y):
        for ix in range(segs_x):
            bm.faces.new((verts[iy][ix], verts[iy][ix + 1], verts[iy + 1][ix + 1], verts[iy + 1][ix]))
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(mat)
    return obj


def make_diorama_ground_mat(mode="day"):
    """Soft, tactile Party-Animals sunlit meadow / autumn / frosty snow / moonlit alpine shader."""
    mat = bpy.data.materials.new(f"DioramaMeadow_{mode}")
    mat.use_nodes = True
    nt = mat.node_tree; nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")

    if mode == "night":
        c_deep = (20, 40, 72)
        c_mid  = (30, 54, 92)
        c_hi   = (46, 74, 118)
        c_patch = (26, 48, 84)
        rough, sss, spec = 0.88, 0.06, 0.05
        ph_pack = "clay_plaster"
    elif mode == "snow":
        c_deep = (154, 188, 232)
        c_mid  = (208, 228, 248)
        c_hi   = (244, 250, 255)
        c_patch = (182, 212, 242)
        rough, sss, spec = 0.58, 0.28, 0.18
        ph_pack = "snow_02"
    elif mode == "maple":
        c_deep = (114, 130, 48)
        c_mid  = (148, 156, 62)
        c_hi   = (184, 178, 86)
        c_patch = (164, 126, 64)
        rough, sss, spec = 0.88, 0.12, 0.06
        ph_pack = "clay_plaster"
    else:
        c_deep = (64, 126, 52)
        c_mid  = (98, 162, 66)
        c_hi   = (140, 190, 84)
        c_patch = (148, 154, 82)
        rough, sss, spec = 0.88, 0.14, 0.06
        ph_pack = "clay_plaster"

    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Specular IOR Level"].default_value = spec
    bsdf.inputs["Subsurface Weight"].default_value = sss
    bsdf.inputs["Subsurface Scale"].default_value = 0.05
    bsdf.inputs["Sheen Weight"].default_value = 0.28
    bsdf.inputs["Sheen Roughness"].default_value = 0.72

    tc = nt.nodes.new("ShaderNodeTexCoord")
    n1 = nt.nodes.new("ShaderNodeTexNoise")
    n1.inputs["Scale"].default_value = 0.16
    n1.inputs["Detail"].default_value = 2.0
    n1.inputs["Roughness"].default_value = 0.45

    n2 = nt.nodes.new("ShaderNodeTexNoise")
    n2.inputs["Scale"].default_value = 1.6
    n2.inputs["Detail"].default_value = 3.0
    n2.inputs["Roughness"].default_value = 0.50

    n3 = nt.nodes.new("ShaderNodeTexNoise")
    n3.inputs["Scale"].default_value = 8.5
    n3.inputs["Detail"].default_value = 5.0
    n3.inputs["Roughness"].default_value = 0.58

    mix_n = nt.nodes.new("ShaderNodeMix")
    mix_n.data_type = "FLOAT"
    # Two-stage mixing used to dilute the noise down to ~6% of the final value
    # (0.24 * 0.26), which rendered the whole playable meadow as a near-flat colour:
    # measured per-band colour sigma was 8-12 there versus 33-45 in the hills. Keep the
    # layered look but let each stage actually contribute.
    mix_n.inputs["Factor"].default_value = 0.55
    nt.links.new(n1.outputs["Fac"], mix_n.inputs[2])
    nt.links.new(n2.outputs["Fac"], mix_n.inputs[3])

    mix_mottle = nt.nodes.new("ShaderNodeMix")
    mix_mottle.data_type = "FLOAT"
    mix_mottle.inputs["Factor"].default_value = 0.58
    nt.links.new(mix_n.outputs[0], mix_mottle.inputs[2])
    nt.links.new(n3.outputs["Fac"], mix_mottle.inputs[3])

    # Widen the colour spread so the ramp has something to show. The old deep/mid/hi
    # triple sat within ~40 RGB units of each other, so even full noise amplitude came
    # out as a single flat green. Darken the low stop and lift the high stop.
    def _scale_rgb(c, k):
        return tuple(int(max(0, min(255, round(v * k)))) for v in c)
    c_deep = _scale_rgb(c_deep, 0.66)
    c_hi = _scale_rgb(c_hi, 1.28)

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.28
    ramp.color_ramp.elements[0].color = srgb_to_linear(c_deep)
    em = ramp.color_ramp.elements.new(0.54)
    em.color = srgb_to_linear(c_mid)
    ramp.color_ramp.elements[2].position = 0.82
    ramp.color_ramp.elements[2].color = srgb_to_linear(c_hi)

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 16
    ao.inputs["Distance"].default_value = 1.1
    ao_ramp = nt.nodes.new("ShaderNodeValToRGB")
    ao_ramp.color_ramp.elements[0].position = 0.10
    ao_ramp.color_ramp.elements[0].color = (0.62, 0.66, 0.62, 1.0)
    ao_ramp.color_ramp.elements[1].position = 0.88
    ao_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)

    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"; mix_ao.blend_type = "MULTIPLY"; mix_ao.inputs["Factor"].default_value = 1.0

    n_fine = nt.nodes.new("ShaderNodeTexNoise")
    n_fine.inputs["Scale"].default_value = 46.0
    n_fine.inputs["Detail"].default_value = 5.0
    n_fine.inputs["Roughness"].default_value = 0.65
    bump = nt.nodes.new("ShaderNodeBump")
    # Stronger micro-relief: at 0.13 the meadow read as a flat plane under the 3/4 camera.
    bump.inputs["Strength"].default_value = 0.26 if mode != "snow" else 0.12
    bump.inputs["Distance"].default_value = 0.03

    nt.links.new(tc.outputs["Object"], n1.inputs["Vector"])
    nt.links.new(tc.outputs["Object"], n2.inputs["Vector"])
    nt.links.new(tc.outputs["Object"], n3.inputs["Vector"])
    nt.links.new(mix_mottle.outputs[0], ramp.inputs["Fac"])

    # Layer 4: warm earth / clover patch variation so large meadow expanses never read flat
    n_patch = nt.nodes.new("ShaderNodeTexNoise")
    n_patch.inputs["Scale"].default_value = 0.44
    n_patch.inputs["Detail"].default_value = 3.0
    n_patch.inputs["Roughness"].default_value = 0.55
    nt.links.new(tc.outputs["Object"], n_patch.inputs["Vector"])
    patch_ramp = nt.nodes.new("ShaderNodeValToRGB")
    patch_ramp.color_ramp.elements[0].position = 0.48
    patch_ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
    patch_ramp.color_ramp.elements[1].position = 0.78
    p_mix = 0.34 if mode != "snow" else 0.26
    patch_ramp.color_ramp.elements[1].color = (p_mix, p_mix, p_mix, 1.0)
    nt.links.new(n_patch.outputs["Fac"], patch_ramp.inputs["Fac"])
    mix_patch = nt.nodes.new("ShaderNodeMix")
    mix_patch.data_type = "RGBA"
    mix_patch.inputs[7].default_value = srgb_to_linear(c_patch)
    nt.links.new(patch_ramp.outputs["Color"], mix_patch.inputs["Factor"])
    nt.links.new(ramp.outputs["Color"], mix_patch.inputs[6])

    nt.links.new(ao.outputs["AO"], ao_ramp.inputs["Fac"])
    nt.links.new(mix_patch.outputs[2], mix_ao.inputs[6])
    nt.links.new(ao_ramp.outputs["Color"], mix_ao.inputs[7])
    nt.links.new(mix_ao.outputs[2], bsdf.inputs["Base Color"])
    nt.links.new(tc.outputs["Object"], n_fine.inputs["Vector"])
    nt.links.new(n_fine.outputs["Fac"], bump.inputs["Height"])

    pack_dir = os.path.join(PH_TEX, ph_pack)
    nor_path = None
    if os.path.isdir(pack_dir):
        for fn in os.listdir(pack_dir):
            if "_nor_" in fn.lower() and fn.lower().endswith((".png", ".jpg", ".exr")):
                nor_path = os.path.join(pack_dir, fn)
                break
    if nor_path:
        mp_ph = nt.nodes.new("ShaderNodeMapping")
        mp_ph.inputs["Scale"].default_value = (1.6, 1.6, 1.6)
        t_nor = nt.nodes.new("ShaderNodeTexImage")
        t_nor.image = bpy.data.images.load(nor_path, check_existing=True)
        t_nor.image.colorspace_settings.name = "Non-Color"
        t_nor.projection = "BOX"
        t_nor.projection_blend = 0.25
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.inputs["Strength"].default_value = 0.20 if mode != "snow" else 0.14
        nt.links.new(tc.outputs["Object"], mp_ph.inputs["Vector"])
        nt.links.new(mp_ph.outputs["Vector"], t_nor.inputs["Vector"])
        nt.links.new(t_nor.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bump.inputs["Normal"])

    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def setup_env_lighting(scene, mode="day"):
    if mode == "night":
        setup_hdri_world(scene, "blaubeuren_night_1k.hdr", strength=0.66, rot_z_deg=30.0)
        add_sun(scene, "MoonKey", rot_deg=(48.0, -22.0, -34.0), energy=1.15, angle_deg=22.0, color_rgb=(162, 204, 255))
        add_area_light(scene, "SkyBounce", (0.0, -10.0, 14.0), (0, 2, 0), energy=285.0, size=24.0, color_rgb=(76, 114, 196))
    elif mode == "maple":
        setup_hdri_world(scene, "belfast_sunset_1k.hdr", strength=0.72, rot_z_deg=25.0)
        add_sun(scene, "GoldenSun", rot_deg=(58.0, -16.0, -38.0), energy=2.00, angle_deg=20.0, color_rgb=(255, 214, 162))
        add_area_light(scene, "SkyFill", (14.0, -6.0, 14.0), (0, 2, 0), energy=265.0, size=24.0, color_rgb=(198, 208, 255))
    elif mode == "snow":
        setup_hdri_world(scene, "autumn_meadow_1k.hdr", strength=0.74, rot_z_deg=15.0)
        add_sun(scene, "WinterSun", rot_deg=(50.0, -18.0, -32.0), energy=1.85, angle_deg=20.0, color_rgb=(255, 246, 232))
        add_area_light(scene, "IceSky", (12.0, -4.0, 14.0), (0, 2, 0), energy=330.0, size=24.0, color_rgb=(182, 218, 255))
    else:
        setup_hdri_world(scene, "autumn_meadow_1k.hdr", strength=0.74, rot_z_deg=35.0)
        add_sun(scene, "MorningSun", rot_deg=(46.0, -16.0, -30.0), energy=2.05, angle_deg=20.0, color_rgb=(255, 244, 214))
        add_area_light(scene, "SkyFill", (14.0, -6.0, 14.0), (0, 2, 0), energy=255.0, size=24.0, color_rgb=(186, 224, 255))


def unlink_prototypes(scene, holder, meshes):
    bpy.context.view_layer.update()
    for m in meshes:
        mw = m.matrix_world.copy()
        m.parent = None
        m.matrix_world = mw
        for col in list(m.users_collection):
            col.objects.unlink(m)
    bpy.data.objects.remove(holder, do_unlink=True)


def spawn_proto(scene, proto_meshes, loc, sc, rz):
    for m in proto_meshes:
        d = m.copy(); d.data = m.data
        p = bpy.data.objects.new(m.name + "_ins", None)
        scene.collection.objects.link(p)
        p.location = loc; p.rotation_euler = (0, 0, rz); p.scale = (sc, sc, sc)
        d.parent = p
        scene.collection.objects.link(d)


def make_smooth_clay_bush_proto(scene, name, mode="day"):
    """Build ONE reusable smooth voxel-remeshed clay bush mesh prototype (ZERO jagged polygons!)."""
    if mode == "maple":
        cols = [(222, 108, 42), (242, 154, 48)]
    elif mode == "snow":
        cols = [(64, 114, 104)]
    elif mode == "night":
        cols = [(26, 62, 74)]
    else:
        cols = [(74, 160, 62), (92, 178, 72)]

    mat = bpy.data.materials.new(f"EnvBush_{mode}")
    mat.use_nodes = True
    nt = mat.node_tree; nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = 0.84
    bsdf.inputs["Specular IOR Level"].default_value = 0.12
    bsdf.inputs["Subsurface Weight"].default_value = 0.24
    bsdf.inputs["Sheen Weight"].default_value = 0.36
    tc = nt.nodes.new("ShaderNodeTexCoord")
    n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 2.4
    nt.links.new(tc.outputs["Object"], n.inputs["Vector"])
    r = nt.nodes.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position = 0.25; r.color_ramp.elements[0].color = srgb_to_linear(cols[0])
    r.color_ramp.elements[1].position = 0.78; r.color_ramp.elements[1].color = srgb_to_linear(cols[-1])
    nt.links.new(n.outputs["Fac"], r.inputs["Fac"])
    cs = r.outputs["Color"]

    if mode == "snow":
        geom = nt.nodes.new("ShaderNodeNewGeometry"); sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(geom.outputs["Normal"], sep.inputs["Vector"])
        sr = nt.nodes.new("ShaderNodeValToRGB")
        sr.color_ramp.elements[0].position = 0.16; sr.color_ramp.elements[0].color = (0, 0, 0, 1)
        sr.color_ramp.elements[1].position = 0.44; sr.color_ramp.elements[1].color = (1, 1, 1, 1)
        nt.links.new(sep.outputs["Z"], sr.inputs["Fac"])
        mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = "RGBA"
        mx.inputs[7].default_value = srgb_to_linear((234, 244, 255))
        nt.links.new(sr.outputs["Color"], mx.inputs["Factor"]); nt.links.new(cs, mx.inputs[6])
        cs = mx.outputs[2]

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion"); ao.samples = 12; ao.inputs["Distance"].default_value = 0.45
    aor = nt.nodes.new("ShaderNodeValToRGB")
    aor.color_ramp.elements[0].position = 0.1; aor.color_ramp.elements[0].color = (0.56, 0.58, 0.60, 1.0)
    aor.color_ramp.elements[1].position = 0.9; aor.color_ramp.elements[1].color = (1, 1, 1, 1)
    nt.links.new(ao.outputs["AO"], aor.inputs["Fac"])
    ma = nt.nodes.new("ShaderNodeMix"); ma.data_type = "RGBA"; ma.blend_type = "MULTIPLY"; ma.inputs["Factor"].default_value = 1.0
    nt.links.new(cs, ma.inputs[6]); nt.links.new(aor.outputs["Color"], ma.inputs[7])
    nt.links.new(ma.outputs[2], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    parts = []
    for k, (lx, ly, lz, sx, sy, sz) in enumerate([
        (0.0, 0.0, 0.34, 0.46, 0.42, 0.36),
        (-0.30, -0.06, 0.24, 0.30, 0.28, 0.24),
        (0.30, -0.04, 0.25, 0.30, 0.28, 0.24),
        (0.08, 0.14, 0.44, 0.28, 0.26, 0.26),
    ]):
        bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.0)
        mm = bpy.data.meshes.new(f"BP_{k}"); bm.to_mesh(mm); bm.free()
        o = bpy.data.objects.new(f"BP_{k}", mm); scene.collection.objects.link(o)
        o.location = (lx, ly, lz); o.scale = (sx, sy, sz)
        parts.append(o)
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts: p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    bush = bpy.context.view_layer.objects.active; bush.name = name
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    rm = bush.modifiers.new("Vox", "REMESH"); rm.mode = "VOXEL"; rm.voxel_size = 0.032; rm.use_smooth_shade = True
    sm = bush.modifiers.new("Sm", "SMOOTH"); sm.factor = 0.5; sm.iterations = 4
    bpy.ops.object.modifier_apply(modifier="Vox"); bpy.ops.object.modifier_apply(modifier="Sm")
    for p in bush.data.polygons: p.use_smooth = True
    bush.data.materials.clear(); bush.data.materials.append(mat)
    for col in list(bush.users_collection): col.objects.unlink(bush)
    return [bush]


def make_soft_grass_tuft_proto(scene, name, mode="day"):
    """Build ONE reusable cluster of 5 plump, rounded clay grass blades for velvety turf blending."""
    if mode == "night":
        col = (44, 72, 110)
    elif mode == "maple":
        col = (168, 176, 82)
    else:
        col = (116, 182, 84)
    mat = make_tactile_mat(f"EnvGrassTuft_{mode}", col, roughness=0.86, sss=0.22, spec=0.05, sheen=0.26, ao_dark=0.74)

    blade_defs = [
        (0.00, 0.00, 0.27, 0.048, 0.24, 0.00),
        (0.05, 0.03, 0.22, 0.042, 0.48, 0.40),
        (-0.05, 0.02, 0.21, 0.042, 0.56, 2.35),
        (0.02, -0.05, 0.20, 0.040, 0.62, 4.10),
        (-0.04, -0.04, 0.18, 0.038, 0.70, 5.20),
    ]
    bm = bmesh.new()
    for bx, by, bh, bw, tilt, yaw in blade_defs:
        bm_b = bmesh.new()
        bmesh.ops.create_icosphere(bm_b, subdivisions=2, radius=1.0)
        for v in bm_b.verts:
            t_up = (v.co.z + 1.0) * 0.5
            taper = max(0.28, 1.0 - 0.58 * (t_up ** 1.4))
            v.co.x *= bw * taper
            v.co.y *= bw * 0.85 * taper
            v.co.z = t_up * bh
            if v.co.z > 0.0:
                v.co.x += math.sin(tilt) * (v.co.z * 0.65)
        rot_m = Matrix.Rotation(yaw, 4, "Z")
        for v in bm_b.verts:
            v.co = rot_m @ v.co + Vector((bx, by, -0.02))
        mm_tmp = bpy.data.meshes.new("_tmp_blade")
        bm_b.to_mesh(mm_tmp); bm_b.free()
        bm.from_mesh(mm_tmp)
        bpy.data.meshes.remove(mm_tmp)

    mm = bpy.data.meshes.new(name)
    bm.to_mesh(mm); bm.free()
    for p in mm.polygons:
        p.use_smooth = True
    tuft = bpy.data.objects.new(name, mm)
    tuft.data.materials.append(mat)
    return [tuft]


def make_smooth_rock_proto(scene, name, mode="day"):
    col = (146, 158, 174) if mode != "night" else (62, 74, 98)
    mat = make_tactile_mat(f"EnvRock_{mode}", col, roughness=0.68, ph_pack="cobblestone_02", normal_str=0.20, ao_dark=0.58)
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=3, radius=0.45)
    for v in bm.verts:
        v.co.z *= 0.62
        v.co.x *= 1.15
    mm = bpy.data.meshes.new(name); bm.to_mesh(mm); bm.free()
    for p in mm.polygons: p.use_smooth = True
    o = bpy.data.objects.new(name, mm); o.data.materials.append(mat)
    return [o]


def load_plush_tree_protos(scene, mode="day"):
    """Build multi-puff plush clay tree prototypes matching tree_1..3 & bush_1 100%."""
    protos = {}
    for kind, sd in [("oak", 101), ("pine", 202), ("fruit", 303), ("bush", 404)]:
        ms = build_plush_clay_tree(scene, kind=kind, mode=mode, seed=sd)
        for m in ms:
            if m.scene is not None if hasattr(m, "scene") else False:
                pass
            if m.name in scene.collection.objects:
                scene.collection.objects.unlink(m)
        protos[kind] = ms
    return protos


def render_distant_hills(mode="day"):
    """Layer 1: Atmospheric far mountain ridges & soft smooth clay-toy pine crest (1744x220 RGBA, >=26px clear top margin!)."""
    scene = reset_scene()
    setup_cycles(scene, res_x=1744, res_y=220, samples=44, transparent=True,
                 exposure=0.04 if mode != "night" else -0.02)
    setup_env_lighting(scene, mode)

    if mode == "night":
        mtn_far = make_tactile_mat("FarMtn", (26, 48, 98), roughness=0.78, sss=0.06, ao_dark=0.62)
        mtn_mid = make_tactile_mat("MidMtn", (22, 50, 86), roughness=0.72, sss=0.10, ao_dark=0.60)
    elif mode == "snow":
        mtn_far = make_tactile_mat("FarMtn", (142, 178, 226), roughness=0.65, sss=0.20, ao_dark=0.70)
        mtn_mid = make_tactile_mat("MidMtn", (184, 212, 242), roughness=0.58, sss=0.24, ao_dark=0.70)
    elif mode == "maple":
        mtn_far = make_tactile_mat("FarMtn", (156, 138, 168), roughness=0.72, sss=0.16, ao_dark=0.66)
        mtn_mid = make_tactile_mat("MidMtn", (146, 152, 92), roughness=0.68, sss=0.18, ao_dark=0.64)
    else:
        mtn_far = make_tactile_mat("FarMtn", (122, 182, 198), roughness=0.72, sss=0.16, ao_dark=0.66)
        mtn_mid = make_tactile_mat("MidMtn", (104, 174, 114), roughness=0.68, sss=0.20, ao_dark=0.64)

    def far_crest(x):
        return 1.35 + 0.42 * math.sin(x * 0.22 + 0.4) + 0.26 * math.cos(x * 0.52 - 0.8)

    def far_h(x, y, u, v):
        return far_crest(x) * math.sin(v * math.pi * 0.72) - (1.0 - v) * 0.65

    def mid_crest(x):
        return 0.90 + 0.32 * math.cos(x * 0.30 + 1.1) + 0.18 * math.sin(x * 0.68)

    def mid_h(x, y, u, v):
        return mid_crest(x) * math.sin(v * math.pi * 0.76) - (1.0 - v) * 0.8

    create_grid_surface("FarMtn", 44.0, 14.5, 7.0, 120, 20, far_h, mtn_far)
    create_grid_surface("MidMtn", 42.0, 9.5, 6.5, 120, 20, mid_h, mtn_mid)

    tree_protos = load_plush_tree_protos(scene, mode=mode)
    t_keys = [("oak", 0.62), ("pine", 0.56), ("fruit", 0.60)]
    rng = random.Random(4102)
    for i in range(68):
        x = -18.2 + (i / 67.0) * 36.4 + rng.uniform(-0.22, 0.22)
        v = rng.uniform(0.50, 0.76)
        y = 9.5 + (v - 0.5) * 6.5
        z = mid_h(x, y, (x + 21.0) / 42.0, v) - 0.06
        rel, base_sc = rng.choice(t_keys)
        spawn_proto(scene, tree_protos[rel], (x, y, z), base_sc * rng.uniform(0.76, 1.15), rng.uniform(0, 6.28))

    add_camera(scene, (0.0, -12.0, 3.8), (0.0, 10.0, 1.25), ortho=True, ortho_scale=34.88)
    out_map = {
        "day": "bg_hills_far.png",
        "maple": "bg_hills_far_maple.png",
        "snow": "bg_hills_far_snow.png",
        "night": "bg_hills_far_night.png",
    }
    out_p = os.path.join(ASSETS_DIR, out_map[mode])
    scene.render.filepath = out_p
    bpy.ops.render.render(write_still=True)
    print("Saved v5 hills:", out_p)


def render_seamless_meadow_diorama(mode="day"):
    """
    Layer 2: Seamless 3D Rolling Valley Foothills + Smooth Clay Woodland + Playable Meadow (1744x620 RGBA).
    Ridge stays cleanly below y_px~48 so ZERO treetops EVER get sliced flat at top edge!
    """
    scene = reset_scene()
    setup_cycles(scene, res_x=1744, res_y=620, samples=128, transparent=True,
                 exposure=-0.14 if mode != "night" else -0.10)
    setup_env_lighting(scene, mode)

    meadow_mat = make_diorama_ground_mat(mode)
    bm = bmesh.new()
    segs_x, segs_y = 140, 72

    def ridge_y(x):
        return 4.80 + 0.36 * math.sin(x * 0.28 + 0.6) + 0.16 * math.cos(x * 0.66 - 0.3)

    def terrain_h(x, y):
        center_w = math.exp(-((x / 10.5) ** 2 + ((y + 0.6) / 4.8) ** 2))
        undulate = (0.20 * math.sin(x * 0.24 + y * 0.28) + 0.10 * math.cos(x * 0.54 - y * 0.42)) * (1.0 - 0.85 * center_w)
        back_rise = max(0.0, (y - 3.0) * 0.26)
        front_lip = max(0.0, (-y - 5.6) * 0.10)
        return undulate + back_rise + front_lip

    verts = []
    for iy in range(segs_y + 1):
        row = []; v = iy / float(segs_y)
        for ix in range(segs_x + 1):
            u = ix / float(segs_x); x = (u - 0.5) * 42.0
            y = -10.5 + v * (ridge_y(x) - (-10.5))
            z = terrain_h(x, y)
            if v > 0.93:
                z -= (v - 0.93) / 0.07 * 0.30
            row.append(bm.verts.new((x, y, z)))
        verts.append(row)
    for iy in range(segs_y):
        for ix in range(segs_x):
            bm.faces.new((verts[iy][ix], verts[iy][ix + 1], verts[iy + 1][ix + 1], verts[iy + 1][ix]))
    mesh = bpy.data.meshes.new("VillageTerrain"); bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    terr_obj = bpy.data.objects.new("VillageTerrain", mesh)
    scene.collection.objects.link(terr_obj); terr_obj.data.materials.append(meadow_mat)

    tree_protos = load_plush_tree_protos(scene, mode=mode)
    bush_proto = tree_protos["bush"]
    rock_proto = make_smooth_rock_proto(scene, "EnvRockProto", mode=mode)
    tuft_proto = make_soft_grass_tuft_proto(scene, "EnvGrassTuftProto", mode=mode) if mode != "snow" else None

    t_choices = [("oak", 0.76), ("pine", 0.70), ("fruit", 0.74)]

    # Cute pastel wildflower dot prototypes (NO dark spiky grass claws!)
    flw_mats = []
    if mode != "snow":
        flw_cols = [(252, 246, 204), (255, 198, 214), (242, 224, 108)] if mode != "night" else [(124, 152, 206)]
        flw_mats = [make_tactile_mat(f"WFlw_{i}", c, roughness=0.45, sss=0.25) for i, c in enumerate(flw_cols)]

    rng = random.Random(8842)
    # 1. Lush smooth clay-toy woodland ONLY on outer ultrawide flanks (|x| > 11.4); center playable zone stays clear for Y-sorted dynamic trees!
    for i in range(74):
        x = -17.5 + (i / 73.0) * 35.0 + rng.uniform(-0.22, 0.22)
        if abs(x) <= 11.4:
            continue
        ry = ridge_y(x)
        y = rng.uniform(ry - 1.48, ry - 0.36)
        z = terrain_h(x, y) - 0.08
        rel, base_sc = rng.choice(t_choices)
        spawn_proto(scene, tree_protos[rel], (x, y, z), base_sc * rng.uniform(0.84, 1.18), rng.uniform(0, 6.28))
        if i % 2 == 0:
            bx = x + rng.uniform(-0.45, 0.45)
            by = y - rng.uniform(0.32, 0.68)
            spawn_proto(scene, bush_proto, (bx, by, terrain_h(bx, by) - 0.04), rng.uniform(0.55, 0.85), rng.uniform(0, 6.28))
            if tuft_proto:
                for _ in range(2):
                    tx = bx + rng.uniform(-0.48, 0.48)
                    ty = by + rng.uniform(-0.36, 0.24)
                    spawn_proto(scene, tuft_proto, (tx, ty, terrain_h(tx, ty) - 0.02), rng.uniform(0.78, 1.15), rng.uniform(0, 6.28))

    # 2. Outer wide-screen flanks (smooth bushes + smooth clay stones)
    for i in range(36):
        side = -1 if i % 2 == 0 else 1
        x = side * rng.uniform(11.8, 17.0)
        y = rng.uniform(-5.6, 3.8)
        z = terrain_h(x, y) - 0.04
        if i % 3 != 0:
            spawn_proto(scene, bush_proto, (x, y, z), rng.uniform(0.54, 0.84), rng.uniform(0, 6.28))
            if tuft_proto:
                for _ in range(3):
                    tx = x + rng.uniform(-0.55, 0.55)
                    ty = y + rng.uniform(-0.42, 0.28)
                    spawn_proto(scene, tuft_proto, (tx, ty, terrain_h(tx, ty) - 0.02), rng.uniform(0.75, 1.18), rng.uniform(0, 6.28))
        if i % 4 == 0:
            spawn_proto(scene, rock_proto, (x + side * 0.45, y - 0.3, z), rng.uniform(0.45, 0.72), rng.uniform(0, 6.28))

    # 2b. Natural soft 3D grass tuft clusters along outer foothill rim & foreground edges (NO isolated spikes in open center!)
    if tuft_proto:
        # Previously these clusters were restricted to two thin bands at the top and
        # bottom edges (cy in 2.6..3.6 and -6.8..-5.0) with an explicit "no spikes in the
        # open centre" rule. That left the entire playable meadow as bare flat colour --
        # measured per-band colour sigma was 7.9 there versus 33-45 in the hills, and it
        # is the single biggest reason the board read as unfinished. Scatter real 3D grass
        # geometry across the whole ground plane instead, thinning it toward the middle
        # so the buildable area stays legible.
        for ci in range(150):
            cx = rng.uniform(-17.0, 17.0)
            cy = rng.uniform(-9.0, 5.2)
            # Keep density lower in the central build area, denser toward the tree line.
            edge_bias = min(1.0, (abs(cx) / 17.0) * 0.6 + (abs(cy + 2.0) / 7.0) * 0.4)
            if rng.random() > (0.34 + 0.66 * edge_bias):
                continue
            n_cl = rng.randint(2, 5)
            for _ in range(n_cl):
                tx = cx + rng.uniform(-0.70, 0.70)
                ty = cy + rng.uniform(-0.42, 0.42)
                spawn_proto(scene, tuft_proto, (tx, ty, terrain_h(tx, ty) - 0.02),
                            rng.uniform(0.62, 1.05), rng.uniform(0, 6.28))

    # 3. Delicate tiny wildflower specks along border edges (no ugly dark spider grass!)
    if flw_mats:
        for i in range(48):
            x = rng.uniform(-16.0, 16.0)
            y = rng.choice([rng.uniform(2.8, 3.6), rng.uniform(-7.0, -5.6)])
            z = terrain_h(x, y) + 0.02
            bm_f = bmesh.new(); bmesh.ops.create_icosphere(bm_f, subdivisions=2, radius=0.055)
            mm_f = bpy.data.meshes.new(f"WF_{i}"); bm_f.to_mesh(mm_f); bm_f.free()
            for p in mm_f.polygons: p.use_smooth = True
            fo = bpy.data.objects.new(f"WF_{i}", mm_f); scene.collection.objects.link(fo)
            fo.location = (x, y, z); fo.scale = (1.0, 1.0, 0.55); fo.data.materials.append(rng.choice(flw_mats))

    if mode == "night":
        warm_win = make_tactile_mat("FarWarmWin", (255, 174, 62), emit_rgb=(255, 168, 56), emit_str=3.2)
        for wx, wy in [(-9.5, 4.1), (-2.8, 4.3), (4.6, 4.2), (11.2, 4.2)]:
            wz = terrain_h(wx, wy) + 0.14
            bm_w = bmesh.new(); bmesh.ops.create_icosphere(bm_w, subdivisions=2, radius=0.06)
            mm_w = bpy.data.meshes.new("WinGlow"); bm_w.to_mesh(mm_w); bm_w.free()
            oo_w = bpy.data.objects.new("WinGlow", mm_w); scene.collection.objects.link(oo_w)
            oo_w.location = (wx, wy, wz); oo_w.data.materials.append(warm_win)
            add_point_light(scene, f"FarLan_{wx}", (wx, wy - 0.35, wz + 0.12), energy=26.0, radius=0.28, color_rgb=(255, 182, 76))

    add_camera(scene, (0.0, -10.5, 13.5), (0.0, 0.2, 0.0), ortho=True, ortho_scale=34.88)
    out_map = {
        "day": "bg_meadow_ground.png",
        "maple": "bg_meadow_maple.png",
        "snow": "bg_meadow_snow.png",
        "night": "bg_meadow_night.png",
    }
    out_p = os.path.join(ASSETS_DIR, out_map[mode])
    scene.render.filepath = out_p
    bpy.ops.render.render(write_still=True)
    print("Saved v5 meadow:", out_p)


def render_coast_shore():
    """Episode 1 3D Turquoise Cove + Feathered Golden Sand + Soft Surf + Smooth Stones & Wooden Pier (1744x168)."""
    scene = reset_scene()
    setup_cycles(scene, res_x=1744, res_y=168, samples=48, transparent=True, exposure=0.04)
    setup_env_lighting(scene, "day")

    sand_mat = make_tactile_mat("CoastSand", (244, 218, 168), roughness=0.68, sss=0.16,
                                ph_pack="coast_sand_01", tex_scale=1.8, tex_tint_mix=0.28, normal_str=0.26, ao_dark=0.72)
    foam_mat = make_tactile_mat("CoastFoam", (248, 253, 255), roughness=0.38, sss=0.34, coat=0.15, ao_dark=0.88)
    water_mat = bpy.data.materials.new("CoastWater")
    water_mat.use_nodes = True; nt = water_mat.node_tree; nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial"); bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = 0.14
    bsdf.inputs["Specular IOR Level"].default_value = 0.72
    bsdf.inputs["Coat Weight"].default_value = 0.35
    bsdf.inputs["Coat Roughness"].default_value = 0.08
    bsdf.inputs["Subsurface Weight"].default_value = 0.25
    tc = nt.nodes.new("ShaderNodeTexCoord"); sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.08; ramp.color_ramp.elements[0].color = srgb_to_linear((28, 134, 178))
    em = ramp.color_ramp.elements.new(0.55); em.color = srgb_to_linear((62, 184, 206))
    ramp.color_ramp.elements[2].position = 0.92; ramp.color_ramp.elements[2].color = srgb_to_linear((132, 226, 224))
    n_w = nt.nodes.new("ShaderNodeTexNoise"); n_w.inputs["Scale"].default_value = 4.2; n_w.inputs["Detail"].default_value = 4.0
    bump = nt.nodes.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = 0.06; bump.inputs["Distance"].default_value = 0.03
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"]); nt.links.new(sep.outputs["Y"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(tc.outputs["Object"], n_w.inputs["Vector"]); nt.links.new(n_w.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"]); nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    def shore_y(x):
        return 0.48 + 0.16 * math.sin(x * 0.44 + 0.3) + 0.07 * math.cos(x * 1.1)

    create_grid_surface("SandBank", 38.0, 0.92, 2.0, 140, 22, lambda x, y, u, v: 0.24 * (y - shore_y(x)) + 0.03, sand_mat)
    create_grid_surface("TurqSea", 38.0, -1.05, 3.8, 140, 22,
                        lambda x, y, u, v: 0.01 + 0.025 * math.sin(x * 0.6 + y * 1.6) - 0.12 * max(0.0, y - shore_y(x)), water_mat)

    for idx, (offset_y, thick) in enumerate([(0.0, 0.042), (-0.26, 0.024)]):
        cd = bpy.data.curves.new(f"Foam_{idx}", "CURVE"); cd.dimensions = "3D"
        cd.bevel_depth = thick; cd.bevel_resolution = 4
        sp = cd.splines.new("POLY"); pts = 96; sp.points.add(pts - 1)
        for i in range(pts):
            x = -18.8 + (i / float(pts - 1)) * 37.6
            y = shore_y(x) + offset_y + 0.045 * math.sin(x * 2.1 + idx * 1.7)
            sp.points[i].co = (x, y, 0.042, 1.0)
        fo = bpy.data.objects.new(f"Foam_{idx}", cd); scene.collection.objects.link(fo)
        fo.scale = (1.0, 1.0, 0.40); fo.data.materials.append(foam_mat)

    rock_p = make_smooth_rock_proto(scene, "CoastRock", mode="day")
    for rx in (-13.2, -7.8, -1.6, 5.4, 12.6):
        spawn_proto(scene, rock_p, (rx, shore_y(rx) + 0.25, 0.08), 0.36, rx * 0.4)

    wood_m = make_tactile_mat("PierWood", (168, 114, 74), roughness=0.62, ph_pack="brown_planks_04", normal_str=0.22)
    star_m = make_tactile_mat("Starfish", (246, 128, 92), roughness=0.45, sss=0.24)
    for px_off in (-0.32, 0.32):
        for py_off in (0.18, -0.35):
            bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=12, radius1=0.075, radius2=0.068, depth=0.38)
            mm = bpy.data.meshes.new("Post"); bm.to_mesh(mm); bm.free()
            po = bpy.data.objects.new("Post", mm); scene.collection.objects.link(po)
            po.location = (8.4 + px_off, shore_y(8.4) + py_off, 0.16); po.data.materials.append(wood_m)
    for k in range(5):
        bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
        mm = bpy.data.meshes.new(f"Plank_{k}"); bm.to_mesh(mm); bm.free()
        po = bpy.data.objects.new(f"Plank_{k}", mm); scene.collection.objects.link(po)
        po.location = (8.4, shore_y(8.4) + 0.22 - k * 0.16, 0.24); po.scale = (0.76, 0.13, 0.05)
        po.data.materials.append(wood_m); smooth_bevel(po, 0.01, 1)

    for sx in (-4.8, 3.6):
        bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.08)
        mm = bpy.data.meshes.new("Star"); bm.to_mesh(mm); bm.free()
        so = bpy.data.objects.new("Star", mm); scene.collection.objects.link(so)
        so.location = (sx, shore_y(sx) + 0.28, 0.10); so.scale = (1.0, 1.0, 0.35); so.data.materials.append(star_m)

    add_camera(scene, (0.0, -4.5, 5.2), (0.0, 0.05, 0.0), ortho=True, ortho_scale=34.88)
    raw_coast = os.path.join(os.environ["TEMP"], "_coast_v5_raw.png")
    scene.render.filepath = raw_coast
    bpy.ops.render.render(write_still=True)


def render_cobble_tiles():
    """Render warm rounded sandstone flagstone road strip & intersection rosette cap."""
    rng = random.Random(3035)
    stone_pal = [
        (216, 194, 162), (206, 184, 152), (226, 206, 174),
        (198, 178, 148), (212, 190, 158), (222, 200, 168)
    ]
    scene = reset_scene()
    setup_cycles(scene, res_x=256, res_y=88, samples=48, transparent=True, exposure=0.05)
    setup_env_lighting(scene, "day")
    mortar_mat = make_tactile_mat("MortarWarm", (164, 142, 114), roughness=0.84, sss=0.10, ao_dark=0.60)
    W_tile = 4.0
    bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=32, y_segments=14, size=1.0)
    for v in bm.verts: v.co.x *= (W_tile * 0.7); v.co.y *= 0.33; v.co.z = 0.0
    m = bpy.data.meshes.new("Bed"); bm.to_mesh(m); bm.free()
    bed = bpy.data.objects.new("Bed", m); scene.collection.objects.link(bed); bed.data.materials.append(mortar_mat)
    stone_mats = [make_tactile_mat(f"Flag_{i}", c, roughness=0.50, sss=0.14,
                                  ph_pack="cobblestone_02", tex_scale=1.6, tex_tint_mix=0.18,
                                  normal_str=0.18, ao_dark=0.64, ao_dist=0.22)
                  for i, c in enumerate(stone_pal)]
    stones = []
    for r_idx, row_y in enumerate((-0.26, 0.0, 0.26)):
        for k in range(5):
            x = ((k + (0.5 if r_idx % 2 else 0.0)) / 5.0) * W_tile + rng.uniform(-0.08, 0.08)
            x %= W_tile
            stones.append((x, row_y + rng.uniform(-0.03, 0.03), rng.uniform(0.32, 0.40) * 1.12,
                           rng.uniform(0.11, 0.145) * 1.10, rng.uniform(0.05, 0.07), rng.uniform(-0.16, 0.16), rng.choice(stone_mats)))
    for x, y, rx, ry, rz, rot_z, mat in stones:
        for shift in (-W_tile, 0.0, W_tile):
            sx = x + shift - W_tile * 0.5
            if abs(sx) > W_tile * 0.72: continue
            bm_s = bmesh.new(); bmesh.ops.create_icosphere(bm_s, subdivisions=3, radius=1.0)
            for v in bm_s.verts:
                v.co.x *= rx; v.co.y *= ry; v.co.z = max(-0.02, min(rz * 0.75, v.co.z * rz))
            ms = bpy.data.meshes.new("Stone"); bm_s.to_mesh(ms); bm_s.free()
            for p in ms.polygons: p.use_smooth = True
            so = bpy.data.objects.new("Stone", ms); scene.collection.objects.link(so)
            so.location = (sx, y, 0.02); so.rotation_euler = (0, 0, rot_z); so.data.materials.append(mat)
    add_camera(scene, (0.0, -0.05, 5.0), (0.0, 0.0, 0.0), ortho=True, ortho_scale=W_tile)
    scene.render.filepath = os.path.join(os.environ["TEMP"], "_cobble_v5_raw.png")
    bpy.ops.render.render(write_still=True)

    # Dedicated vertical cobblestone tile under the exact same top-left sun azimuth (never rotated 90 deg at runtime!)
    scene = reset_scene()
    setup_cycles(scene, res_x=88, res_y=256, samples=48, transparent=True, exposure=0.05)
    setup_env_lighting(scene, "day")
    mortar_mat_v = make_tactile_mat("MortarWarmV", (164, 142, 114), roughness=0.84, sss=0.10, ao_dark=0.60)
    bm_v = bmesh.new(); bmesh.ops.create_grid(bm_v, x_segments=14, y_segments=32, size=1.0)
    for v in bm_v.verts: v.co.x *= 0.33; v.co.y *= (W_tile * 0.7); v.co.z = 0.0
    m_v = bpy.data.meshes.new("BedV"); bm_v.to_mesh(m_v); bm_v.free()
    bed_v = bpy.data.objects.new("BedV", m_v); scene.collection.objects.link(bed_v); bed_v.data.materials.append(mortar_mat_v)
    stone_mats_v = [make_tactile_mat(f"FlagV_{i}", c, roughness=0.50, sss=0.14,
                                    ph_pack="cobblestone_02", tex_scale=1.6, tex_tint_mix=0.18,
                                    normal_str=0.18, ao_dark=0.64, ao_dist=0.22)
                    for i, c in enumerate(stone_pal)]
    for idx, (x, y, rx, ry, rz, rot_z, _old_mat) in enumerate(stones):
        vmat = stone_mats_v[idx % len(stone_mats_v)]
        for shift in (-W_tile, 0.0, W_tile):
            sy = x + shift - W_tile * 0.5
            if abs(sy) > W_tile * 0.72: continue
            bm_s = bmesh.new(); bmesh.ops.create_icosphere(bm_s, subdivisions=3, radius=1.0)
            for v in bm_s.verts:
                v.co.x *= ry; v.co.y *= rx; v.co.z = max(-0.02, min(rz * 0.75, v.co.z * rz))
            ms = bpy.data.meshes.new("StoneV"); bm_s.to_mesh(ms); bm_s.free()
            for p in ms.polygons: p.use_smooth = True
            so = bpy.data.objects.new("StoneV", ms); scene.collection.objects.link(so)
            so.location = (y, sy, 0.02); so.rotation_euler = (0, 0, rot_z); so.data.materials.append(vmat)
    cam_v = add_camera(scene, (0.0, -0.05, 5.0), (0.0, 0.0, 0.0), ortho=True, ortho_scale=W_tile)
    cam_v.data.sensor_fit = 'VERTICAL'
    scene.render.filepath = os.path.join(os.environ["TEMP"], "_cobble_v_v5_raw.png")
    bpy.ops.render.render(write_still=True)

    scene = reset_scene()
    setup_cycles(scene, res_x=128, res_y=128, samples=48, transparent=True, exposure=0.05)
    setup_env_lighting(scene, "day")
    mortar_mat = make_tactile_mat("MortarCap", (184, 158, 126), roughness=0.82, sss=0.10, ao_dark=0.60)
    stone_mats = [make_tactile_mat(f"CapFlag_{i}", c, roughness=0.50, sss=0.14,
                                  ph_pack="cobblestone_02", tex_scale=1.6, tex_tint_mix=0.18,
                                  normal_str=0.18, ao_dark=0.64)
                  for i, c in enumerate(stone_pal)]
    bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=32, radius1=0.72, radius2=0.72, depth=0.04)
    cm = bpy.data.meshes.new("Bed"); bm.to_mesh(cm); bm.free()
    co = bpy.data.objects.new("Bed", cm); scene.collection.objects.link(co); co.data.materials.append(mortar_mat)
    for r_ring, cnt, sz in [(0.0, 1, 0.22), (0.34, 6, 0.17), (0.62, 10, 0.14)]:
        for k in range(cnt):
            ang = (k / float(cnt)) * math.pi * 2.0 + r_ring
            bm_s = bmesh.new(); bmesh.ops.create_icosphere(bm_s, subdivisions=3, radius=1.0)
            for v in bm_s.verts: v.co.x *= sz; v.co.y *= sz * 0.88; v.co.z = max(-0.015, min(0.045, v.co.z * 0.06))
            ms = bpy.data.meshes.new("CS"); bm_s.to_mesh(ms); bm_s.free()
            for p in ms.polygons: p.use_smooth = True
            so = bpy.data.objects.new("CS", ms); scene.collection.objects.link(so)
            so.location = (math.cos(ang) * r_ring, math.sin(ang) * r_ring, 0.025); so.rotation_euler = (0, 0, ang)
            so.data.materials.append(rng.choice(stone_mats))
    add_camera(scene, (0.0, -0.02, 4.0), (0.0, 0.0, 0.0), ortho=True, ortho_scale=1.78)
    scene.render.filepath = os.path.join(os.environ["TEMP"], "_cap_v5_raw.png")
    bpy.ops.render.render(write_still=True)


def render_home_village_panorama():
    """
    Hero 3D Storybook Village Panorama for title_wide_bg.jpg (1706x768):
    - Smooth KayKit clay-toy woodland & sculpted bushes (ZERO low-poly facets, ZERO spiky grass!)
    - Cozy cobblestone yard plazas & stepping stone paths grounding the 4 village homes!
    - Asymmetric fluffy marshmallow clay clouds!
    """
    scene = reset_scene()
    setup_cycles(scene, res_x=1706, res_y=768, samples=52, transparent=False, exposure=-0.12)
    setup_hdri_world(scene, "autumn_meadow_1k.hdr", strength=0.72, rot_z_deg=32.0)
    add_sun(scene, "HeroSun", rot_deg=(48.0, -14.0, -32.0), energy=2.55, angle_deg=10.0, color_rgb=(255, 244, 212))
    add_area_light(scene, "HeroSky", (10.0, -8.0, 14.0), (0, 2, 0), energy=210.0, size=22.0, color_rgb=(184, 224, 255))

    sky_mat = bpy.data.materials.new("HeroSkyMat")
    sky_mat.use_nodes = True; nt = sky_mat.node_tree; nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial"); em = nt.nodes.new("ShaderNodeEmission"); em.inputs["Strength"].default_value = 1.05
    tc = nt.nodes.new("ShaderNodeTexCoord"); sep = nt.nodes.new("ShaderNodeSeparateXYZ"); ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.05; ramp.color_ramp.elements[0].color = srgb_to_linear((255, 238, 198))
    emid = ramp.color_ramp.elements.new(0.45); emid.color = srgb_to_linear((162, 214, 250))
    ramp.color_ramp.elements[2].position = 0.90; ramp.color_ramp.elements[2].color = srgb_to_linear((86, 166, 242))
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"]); nt.links.new(sep.outputs["Y"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"]); nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
    bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=4, y_segments=4, size=1.0)
    sm = bpy.data.meshes.new("SkyWall"); bm.to_mesh(sm); bm.free()
    so = bpy.data.objects.new("SkyWall", sm); scene.collection.objects.link(so)
    so.location = (0, 32.0, 6.0); so.rotation_euler = (math.radians(90), 0, 0); so.scale = (44.0, 16.0, 1.0)
    so.data.materials.append(sky_mat)

    far_mat = make_tactile_mat("HeroFar", (142, 198, 196), roughness=0.72, sss=0.18, ao_dark=0.72)
    create_grid_surface("HeroFarMtn", 60.0, 24.0, 8.0, 100, 16,
                        lambda x, y, u, v: 3.3 + 1.0 * math.sin(x * 0.18 + 0.4) + 0.60 * math.cos(x * 0.42) - (1.0 - v) * 2.5, far_mat)

    meadow_mat = make_diorama_ground_mat("day")
    def hero_h(x, y, u, v):
        plaza_flat = math.exp(-(((x + 1.5) / 10.0) ** 2 + ((y - 0.5) / 5.0) ** 2))
        und = (0.30 * math.sin(x * 0.24 + y * 0.25) + 0.15 * math.cos(x * 0.52 - y * 0.4)) * (1.0 - 0.88 * plaza_flat)
        back_hill = max(0.0, (y - 5.2) * 0.34)
        return und + back_hill

    create_grid_surface("HeroMeadow", 48.0, 4.0, 28.0, 130, 72, hero_h, meadow_mat)

    rng = random.Random(5512)
    stone_pal = [(232, 218, 194), (222, 206, 180), (240, 228, 204), (214, 198, 174)]
    stone_mats = [make_tactile_mat(f"HStone_{i}", c, roughness=0.48, sss=0.14,
                                  ph_pack="cobblestone_02", normal_str=0.20, ao_dark=0.64)
                  for i, c in enumerate(stone_pal)]
    dirt_m = make_tactile_mat("HDirt", (198, 172, 138), roughness=0.78, ao_dark=0.65)

    def path_y(x):
        return -3.2 + 0.55 * math.sin(x * 0.22 + 0.4)

    create_grid_surface("HeroPathBed", 34.0, -3.2, 3.6, 96, 12,
                        lambda x, y, u, v: hero_h(x, y, 0.5, 0.5) + (0.015 if abs(y - path_y(x)) < 0.72 else -0.18),
                        dirt_m)

    # Cobblestone avenue + cozy garden plaza walkways leading up to the 4 house positions!
    def place_stone(sx, sy, rx, ry):
        sz = hero_h(sx, sy, 0.5, 0.5) + 0.02
        bm_s = bmesh.new(); bmesh.ops.create_icosphere(bm_s, subdivisions=2, radius=1.0)
        for v in bm_s.verts:
            v.co.x *= rx; v.co.y *= ry; v.co.z = max(-0.015, min(0.045, v.co.z * 0.06))
        ms = bpy.data.meshes.new("HS"); bm_s.to_mesh(ms); bm_s.free()
        for p in ms.polygons: p.use_smooth = True
        st = bpy.data.objects.new("HS", ms); scene.collection.objects.link(st)
        st.location = (sx, sy, sz); st.rotation_euler = (0, 0, rng.uniform(-0.3, 0.3))
        st.data.materials.append(rng.choice(stone_mats))

    for i in range(95):
        px = -15.5 + (i / 94.0) * 31.0 + rng.uniform(-0.1, 0.1)
        for row_off in (-0.52, -0.18, 0.18, 0.52):
            place_stone(px, path_y(px) + row_off + rng.uniform(-0.06, 0.06), rng.uniform(0.18, 0.26), rng.uniform(0.11, 0.16))

    # Stepping-stone garden pads & winding garden paths linking the 4 home cottages to the cobblestone avenue!
    house_spots = [(-10.2, 1.55), (-4.6, 1.15), (0.8, 1.45), (6.0, 1.35)]
    for hx, hy in house_spots:
        py_ave = path_y(hx) + 0.4
        steps = 7
        for k in range(steps):
            t = k / float(steps - 1)
            sx = hx + math.sin(t * math.pi) * 0.25
            sy = py_ave + (hy - py_ave) * t
            place_stone(sx, sy, 0.26, 0.18)
        for ang_i in range(10):
            ang = ang_i * (math.pi * 2.0 / 10.0)
            place_stone(hx + math.cos(ang) * 0.78, hy + math.sin(ang) * 0.46, 0.28, 0.20)
        place_stone(hx, hy, 0.46, 0.30)

    tree_protos = load_plush_tree_protos(scene, mode="day")
    bush_proto = tree_protos["bush"]
    t_choices = [("oak", 1.02), ("pine", 0.94), ("fruit", 0.98)]

    # Woodland backdrop along foothill crest
    for i in range(58):
        x = -19.0 + (i / 57.0) * 38.0 + rng.uniform(-0.25, 0.25)
        y = rng.uniform(6.8, 11.8)
        z = hero_h(x, y, 0.5, 0.5) - 0.1
        rel, sc = rng.choice(t_choices)
        spawn_proto(scene, tree_protos[rel], (x, y, z), sc * rng.uniform(0.85, 1.30), rng.uniform(0, 6.28))

    # Smooth clay bushes framing the village garden yards (NO microscopic fences/benches!)
    for bx, by in [(-12.2, 1.8), (-7.4, 2.0), (-1.8, 1.9), (3.4, 1.8), (8.6, 1.7)]:
        spawn_proto(scene, bush_proto, (bx, by, hero_h(bx, by, 0.5, 0.5) - 0.03), 0.88, rng.uniform(-0.3, 0.3))

    # Smooth clay bushes & pastel flowers (NO microscopic benches or spiky grass!)
    flw_mats = [make_tactile_mat(f"HFlw_{i}", c, roughness=0.44, sss=0.26)
                for i, c in enumerate([(252, 246, 204), (255, 196, 214), (242, 224, 108)])]
    for i in range(28):
        x = rng.uniform(-15.0, 14.0)
        y = rng.choice([rng.uniform(-6.0, -4.4), rng.uniform(2.6, 5.4)])
        z = hero_h(x, y, 0.5, 0.5) - 0.03
        if i % 2 == 0:
            spawn_proto(scene, bush_proto, (x, y, z), rng.uniform(0.55, 0.85), rng.uniform(0, 6.28))
        else:
            bm_f = bmesh.new(); bmesh.ops.create_icosphere(bm_f, subdivisions=2, radius=0.065)
            mm_f = bpy.data.meshes.new(f"HF_{i}"); bm_f.to_mesh(mm_f); bm_f.free()
            for p in mm_f.polygons: p.use_smooth = True
            fo = bpy.data.objects.new(f"HF_{i}", mm_f); scene.collection.objects.link(fo)
            fo.location = (x, y, z + 0.04); fo.scale = (1.0, 1.0, 0.55); fo.data.materials.append(rng.choice(flw_mats))

    # Varied sculpted puffy marshmallow clouds (distinct organic puff layouts!)
    cloud_m = make_tactile_mat("HCloud", (252, 253, 255), roughness=0.68, sss=0.44, spec=0.14, sheen=0.36, ao_dark=0.88)
    cloud_defs = [
        (-9.2, 22.0, 6.0, [(0, 0, 0, 1.15, 0.7, 0.65), (-0.85, 0.1, -0.1, 0.72, 0.55, 0.5), (0.95, 0.1, -0.05, 0.85, 0.6, 0.55)]),
        (1.4,  23.5, 6.7, [(0, 0, 0.15, 1.45, 0.85, 0.85), (-1.15, 0.1, -0.1, 0.92, 0.65, 0.62), (1.2, 0.1, -0.12, 0.96, 0.68, 0.60), (0.4, -0.2, 0.4, 0.8, 0.6, 0.62)]),
        (11.2, 21.5, 5.6, [(0, 0, 0, 1.05, 0.65, 0.62), (-0.75, 0.1, -0.08, 0.68, 0.5, 0.45), (0.82, 0.1, -0.12, 0.65, 0.48, 0.44)]),
    ]
    for ci, (cx, cy, cz, puffs) in enumerate(cloud_defs):
        for pi, (dx, dy, dz, sx, sy, sz) in enumerate(puffs):
            bm_c = bmesh.new(); bmesh.ops.create_icosphere(bm_c, subdivisions=3, radius=1.0)
            mm_c = bpy.data.meshes.new(f"HC_{ci}_{pi}"); bm_c.to_mesh(mm_c); bm_c.free()
            for p in mm_c.polygons: p.use_smooth = True
            co = bpy.data.objects.new(f"HC_{ci}_{pi}", mm_c); scene.collection.objects.link(co)
            co.location = (cx + dx, cy + dy, cz + dz); co.scale = (sx, sy, sz); co.data.materials.append(cloud_m)

    add_camera(scene, (0.0, -16.0, 3.9), (0.0, 6.0, 2.2), ortho=False, lens=29.0)
    wide_p = os.path.join(ASSETS_DIR, "title_wide_bg.jpg")
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 94
    scene.render.filepath = wide_p
    bpy.ops.render.render(write_still=True)
    print("Saved v5 title_wide_bg.jpg!")


if __name__ == "__main__":
    extra = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if "--home" in extra:
        render_home_village_panorama()
    elif "--roads-only" in extra:
        render_cobble_tiles()
    elif "--meadow-only" in extra:
        for m in ("day", "maple", "snow", "night"):
            render_seamless_meadow_diorama(m)
    elif "--polish" in extra:
        for m in ("day", "maple", "snow", "night"):
            render_seamless_meadow_diorama(m)
        render_home_village_panorama()
    elif "--env" in extra:
        for m in ("day", "maple", "snow", "night"):
            render_distant_hills(m)
            render_seamless_meadow_diorama(m)
    else:
        for m in ("day", "maple", "snow", "night"):
            render_distant_hills(m)
            render_seamless_meadow_diorama(m)
        render_coast_shore()
        render_cobble_tiles()
        render_home_village_panorama()

