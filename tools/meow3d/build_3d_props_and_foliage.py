import math
import os
import random
import sys
import bpy
import bmesh
from mathutils import Vector, Euler

SCRATCH = os.path.dirname(os.path.abspath(__file__))
if SCRATCH not in sys.path:
    sys.path.insert(0, SCRATCH)

from pbr_clay_core import (
    ASSETS_DIR, CC0_DIR,
    reset_scene, setup_cycles, setup_diorama_studio_lighting,
    setup_solid_world, add_area_light, make_tactile_mat,
    upgrade_cc0_textured_mat, upgrade_kaykit_nature_mat,
    make_holdout_mat, add_camera, import_gltf_pack, smooth_bevel
)

RAW_PROPS = os.path.join(os.environ["TEMP"], "meow3d_props_v5_raw")
os.makedirs(RAW_PROPS, exist_ok=True)


def add_sphere(name, loc, scale, mat, sub=3):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = Vector(loc); obj.scale = Vector(scale)
    obj.data.materials.append(mat)
    return obj


def add_cyl(name, loc, r1, r2, h, mat, segs=20, bevel=0.02, rot=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r1, radius2=r2, depth=h)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = Vector(loc); obj.rotation_euler = Euler(rot, "XYZ")
    obj.data.materials.append(mat)
    if bevel > 0: smooth_bevel(obj, bevel_w=bevel, bevel_segs=2)
    return obj


def add_torus(name, loc, major_r, minor_r, mat, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_torus_add(
        major_segments=32, minor_segments=14,
        major_radius=major_r, minor_radius=minor_r,
        location=loc, rotation=rot
    )
    obj = bpy.context.active_object
    obj.name = name
    for p in obj.data.polygons: p.use_smooth = True
    obj.data.materials.append(mat)
    return obj


def build_clay_bush(mode="day", seed=101):
    """Sculpted smooth multi-puff Party-Animals clay bush with seasonal flowers / snow cap."""
    rng = random.Random(seed)
    if mode == "maple":
        bush_col = (224, 114, 42)
        dot_cols = [(248, 188, 62), (212, 68, 48)]
    elif mode == "snow":
        bush_col = (64, 112, 102)
        dot_cols = []
    else:
        bush_col = (74, 162, 62)
        dot_cols = [(252, 152, 180), (254, 218, 86)]

    # Base leaf material with optional normal snow blanket in snow mode
    mat = bpy.data.materials.new(f"ClayBush_{mode}")
    mat.use_nodes = True
    nt = mat.node_tree; nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = 0.54
    bsdf.inputs["Subsurface Weight"].default_value = 0.26
    bsdf.inputs["Subsurface Scale"].default_value = 0.04
    bsdf.inputs["Sheen Weight"].default_value = 0.22
    bsdf.inputs["Coat Weight"].default_value = 0.06

    from pbr_clay_core import srgb_to_linear
    tc = nt.nodes.new("ShaderNodeTexCoord")
    n_var = nt.nodes.new("ShaderNodeTexNoise")
    n_var.inputs["Scale"].default_value = 2.6
    nt.links.new(tc.outputs["Object"], n_var.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.25
    ramp.color_ramp.elements[0].color = srgb_to_linear(tuple(max(0, int(c * 0.82)) for c in bush_col))
    ramp.color_ramp.elements[1].position = 0.78
    ramp.color_ramp.elements[1].color = srgb_to_linear(tuple(min(255, int(c * 1.16)) for c in bush_col))
    nt.links.new(n_var.outputs["Fac"], ramp.inputs["Fac"])
    col_sock = ramp.outputs["Color"]

    if mode == "snow":
        geom = nt.nodes.new("ShaderNodeNewGeometry")
        sep_n = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(geom.outputs["Normal"], sep_n.inputs["Vector"])
        sr = nt.nodes.new("ShaderNodeValToRGB")
        sr.color_ramp.elements[0].position = 0.14
        sr.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        sr.color_ramp.elements[1].position = 0.42
        sr.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(sep_n.outputs["Z"], sr.inputs["Fac"])
        mix_sn = nt.nodes.new("ShaderNodeMix"); mix_sn.data_type = "RGBA"
        mix_sn.inputs[7].default_value = srgb_to_linear((234, 244, 255))
        nt.links.new(sr.outputs["Color"], mix_sn.inputs["Factor"])
        nt.links.new(col_sock, mix_sn.inputs[6])
        col_sock = mix_sn.outputs[2]

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion"); ao.samples = 16; ao.inputs["Distance"].default_value = 0.42
    aor = nt.nodes.new("ShaderNodeValToRGB")
    aor.color_ramp.elements[0].position = 0.08; aor.color_ramp.elements[0].color = (0.54, 0.56, 0.58, 1.0)
    aor.color_ramp.elements[1].position = 0.90; aor.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], aor.inputs["Fac"])
    ma = nt.nodes.new("ShaderNodeMix"); ma.data_type = "RGBA"; ma.blend_type = "MULTIPLY"; ma.inputs["Factor"].default_value = 1.0
    nt.links.new(col_sock, ma.inputs[6]); nt.links.new(aor.outputs["Color"], ma.inputs[7])
    nt.links.new(ma.outputs[2], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    # Join & Voxel-Remesh 5 plump clay puffs into ONE seamless cloud-bush
    puffs = [
        add_sphere("P0", (0.0, 0.0, 0.36), (0.46, 0.42, 0.36), mat, sub=3),
        add_sphere("P1", (-0.32, -0.06, 0.25), (0.30, 0.28, 0.25), mat, sub=3),
        add_sphere("P2", (0.32, -0.05, 0.26), (0.31, 0.28, 0.25), mat, sub=3),
        add_sphere("P3", (-0.14, 0.14, 0.46), (0.28, 0.26, 0.26), mat, sub=3),
        add_sphere("P4", (0.16, 0.12, 0.44), (0.27, 0.25, 0.25), mat, sub=3),
    ]
    bpy.ops.object.select_all(action="DESELECT")
    for p in puffs: p.select_set(True)
    bpy.context.view_layer.objects.active = puffs[0]
    bpy.ops.object.join()
    bush = bpy.context.view_layer.objects.active
    bush.name = "ClayBush"
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    rm = bush.modifiers.new("Voxel", "REMESH")
    rm.mode = "VOXEL"; rm.voxel_size = 0.025; rm.use_smooth_shade = True
    sm = bush.modifiers.new("Smooth", "SMOOTH")
    sm.factor = 0.55; sm.iterations = 5
    bpy.ops.object.modifier_apply(modifier="Voxel")
    bpy.ops.object.modifier_apply(modifier="Smooth")
    for p in bush.data.polygons: p.use_smooth = True
    bush.data.materials.clear(); bush.data.materials.append(mat)

    if dot_cols:
        dot_mats = [make_tactile_mat(f"BFlw_{i}", c, roughness=0.40, sss=0.28, ao_dark=0.72) for i, c in enumerate(dot_cols)]
        for k, (dx, dy, dz) in enumerate([(-0.24, -0.34, 0.34), (0.20, -0.35, 0.36), (0.02, -0.40, 0.44), (-0.36, -0.22, 0.25), (0.36, -0.22, 0.26)]):
            add_sphere(f"Flw_{k}", (dx, dy, dz), (0.068, 0.055, 0.068), dot_mats[k % len(dot_mats)], sub=2)
    return [bush]


def render_pass_arch():
    """Charming 3D Stone-and-Timber Village North Pass Gatehouse Archway (padded camera, ZERO clipping!)."""
    scene = reset_scene()
    setup_cycles(scene, res_x=256, res_y=192, samples=52, transparent=True, exposure=-0.06)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.85), scale=1.2, mode="day")

    stone_m = make_tactile_mat("ArchStone", (198, 188, 174), roughness=0.64, ph_pack="cobblestone_02", normal_str=0.24, ao_dark=0.58)
    cap_m = make_tactile_mat("ArchCap", (222, 210, 188), roughness=0.58, ph_pack="clay_plaster", normal_str=0.18)
    timber_m = make_tactile_mat("ArchTimber", (166, 112, 72), roughness=0.54, ph_pack="brown_planks_04", normal_str=0.24, ao_dark=0.58)
    dark_m = make_tactile_mat("ArchDark", (112, 72, 44), roughness=0.56, ph_pack="brown_planks_04", normal_str=0.20)
    roof_m = make_tactile_mat("ArchRoof", (224, 108, 68), roughness=0.42, sss=0.16, ph_pack="clay_roof_tiles", normal_str=0.26, ao_dark=0.56)
    ear_pink = make_tactile_mat("ArchEarP", (252, 168, 168), roughness=0.44, sss=0.28)
    leaf_m = make_tactile_mat("ArchVine", (88, 174, 76), roughness=0.54, sss=0.24, ao_dark=0.58)
    lan_m = make_tactile_mat("ArchLan", (255, 224, 122), roughness=0.20, sss=0.28, emit_rgb=(255, 206, 92), emit_str=2.4)

    root = bpy.data.objects.new("ArchRoot", None)
    scene.collection.objects.link(root)

    for sx in (-0.64, 0.64):
        # Tiered stone plinth & pillar
        add_cyl(f"Plinth_{sx}", (sx, 0, 0.14), 0.24, 0.22, 0.28, stone_m, segs=12, bevel=0.03)
        add_cyl(f"Pillar_{sx}", (sx, 0, 0.44), 0.18, 0.17, 0.42, cap_m, segs=12, bevel=0.025)
        add_cyl(f"Post_{sx}", (sx, 0, 0.96), 0.085, 0.078, 0.68, timber_m, segs=14, bevel=0.015)

    # Curved timber header beam + pitched shingle gatehouse roof
    add_cyl("Header", (0, 0, 1.24), 0.09, 0.09, 1.56, dark_m, segs=16, bevel=0.02, rot=(0, math.radians(90), 0))
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
    m_r = bpy.data.meshes.new("GateRoof"); bm.to_mesh(m_r); bm.free()
    # Build symmetric pitched gable roof prism cleanly
    ro = bpy.data.objects.new("GateRoof", m_r); scene.collection.objects.link(ro)
    ro.location = (0, 0, 1.44); ro.scale = (1.76, 0.68, 0.34); ro.data.materials.append(roof_m)
    # Taper top edge into pitched ridge
    for v in ro.data.vertices:
        if v.co.z > 0:
            v.co.y *= 0.12
            v.co.x *= 0.88
    smooth_bevel(ro, 0.022, 2)
    add_cyl("RidgePole", (0, 0, 1.62), 0.045, 0.045, 1.66, dark_m, segs=12, bevel=0.01, rot=(0, math.radians(90), 0))

    # Subtle cute wooden cat-ear accents atop gate ridge
    for sx in (-1, 1):
        eo = add_cyl(f"GEar_{sx}", (sx * 0.24, 0.0, 1.72), 0.12, 0.025, 0.22, roof_m, segs=16, bevel=0.015, rot=(0, math.radians(-14 * sx), 0))
        eo.scale = (1.0, 0.55, 1.0)
        add_sphere(f"GEarIn_{sx}", (sx * 0.25, -0.045, 1.71), (0.052, 0.028, 0.072), ear_pink, sub=2)

    # Cozy hanging lantern under arch center
    add_cyl("LanRod", (0, -0.02, 1.15), 0.02, 0.02, 0.14, dark_m, segs=10, bevel=0.004)
    add_cyl("LanCap", (0, -0.02, 1.07), 0.08, 0.03, 0.05, dark_m, segs=12, bevel=0.01)
    add_sphere("LanBulb", (0, -0.02, 0.99), (0.072, 0.072, 0.085), lan_m, sub=2)

    # Soft sculpted clay foliage clusters around pillar bases
    for sx in (-1, 1):
        add_sphere(f"VineA_{sx}", (sx * 0.72, -0.14, 0.28), (0.17, 0.14, 0.15), leaf_m, sub=2)
        add_sphere(f"VineB_{sx}", (sx * 0.54, -0.16, 0.62), (0.14, 0.12, 0.13), leaf_m, sub=2)

    add_camera(scene, (0.0, -4.6, 2.15), (0.0, 0.0, 0.88), ortho=True, ortho_scale=2.72)
    scene.render.filepath = os.path.join(RAW_PROPS, "prop_pass_arch.png")
    bpy.ops.render.render(write_still=True)
    print("Rendered smooth v5 prop_pass_arch!")


def render_seasonal_trees_and_bushes():
    """Render plump, silky smooth Party-Animals clay-toy trees & bushes in Day, Maple, and Snow!

    Tree sources switched from KayKit forest-nature-pack to Quaternius nature_pack.
    The KayKit trees are single-colour blobs (a sphere on a cone, a few hundred verts,
    one flat material) which is exactly what made the board read as a kindergarten
    drawing. Quaternius CommonTree_1/PineTree_1 carry 3.8-5.8k verts across 2-3
    materials with real bark/foliage breakup.
    """
    tree_specs = [
        ("tree_1", 140, 158, "quaternius/nature_pack/CommonTree_1.glb", 0.56, 20.0, 0.33, 0.28),
        ("tree_2", 136, 152, "quaternius/nature_pack/PineTree_1.glb", 0.54, -18.0, 0.36, 0.26),
        ("tree_3", 136, 152, "quaternius/nature_pack/CommonTree_3.glb", 0.58, 12.0, 0.35, 0.38),
        ("bush_1", 144, 102, "quaternius/nature_pack/BushBerries_1.glb", 1.0, 0.0, 0.35, 0.25),
    ]

    for base_nm, rx, ry, glb_rel, sc, rz, m_hue, sn_thr in tree_specs:
        for s_tag, mode in [("", "day"), ("_maple", "maple"), ("_snow", "snow")]:
            scene = reset_scene()
            # Quaternius foliage renders noticeably darker than the KayKit blobs it
            # replaced (its albedo is a muted olive rather than a bright toy green), so
            # lift exposure to keep the treeline sitting at the same value as the meadow.
            setup_cycles(scene, res_x=rx * 2, res_y=ry * 2, samples=52, transparent=True, exposure=0.25)
            setup_diorama_studio_lighting(scene, target=(0, 0, 1.0), scale=1.25, mode=("maple" if mode == "maple" else "day"))

            if glb_rel is None:
                ms = build_clay_bush(mode=mode, seed=107)
            else:
                h, ms = import_gltf_pack(glb_rel, loc=(0, 0, 0), rot_deg=(0, 0, rz), scale=(sc, sc, sc))
                for m in ms:
                    if m.type != "MESH": continue
                    for p in m.data.polygons: p.use_smooth = True
                    for mat in m.data.materials:
                        upgrade_kaykit_nature_mat(mat, mode=mode, maple_hue=m_hue, snow_thresh=sn_thr)

            bpy.context.view_layer.update()
            pts = [m.matrix_world @ v.co for m in ms if m.type == "MESH" for v in m.data.vertices]
            xs = [p.x for p in pts]; zs = [p.z for p in pts]
            z_mid = (min(zs) + max(zs)) * 0.5
            z_span = max(0.8, max(zs) - min(zs))
            x_span = max(0.8, max(xs) - min(xs))
            fit_ortho = max(z_span * 1.32, x_span * 1.24 * (ry / float(rx)) * 1.45)
            if base_nm == "bush_1":
                fit_ortho = 1.98
            add_camera(scene, (0.0, -5.2, z_mid + 2.2), (0.0, 0.0, z_mid + 0.02), ortho=True, ortho_scale=fit_ortho)

            raw_p = os.path.join(RAW_PROPS, f"{base_nm}{s_tag}.png")
            scene.render.filepath = raw_p
            bpy.ops.render.render(write_still=True)
            print("Rendered smooth clay foliage:", base_nm + s_tag)


def render_streetlamp_and_upgrades():
    scene = reset_scene()
    setup_cycles(scene, res_x=128, res_y=256, samples=56, transparent=True, exposure=-0.18)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.95), scale=1.0, mode="day")

    mat_iron = make_tactile_mat("LampIron", (58, 64, 82), roughness=0.42, metallic=0.38, coat=0.15, ao_dark=0.58)
    mat_gold = make_tactile_mat("LampBrass", (228, 174, 72), roughness=0.28, metallic=0.55, coat=0.20, ao_dark=0.65)
    mat_bulb = make_tactile_mat("LampGlass", (255, 228, 134), roughness=0.18, sss=0.30, emit_rgb=(255, 214, 108), emit_str=2.2)

    add_cyl("Base", (0, 0, 0.09), 0.22, 0.16, 0.18, mat_iron, segs=20, bevel=0.025)
    add_cyl("Pedestal", (0, 0, 0.28), 0.14, 0.10, 0.22, mat_iron, segs=20, bevel=0.02)
    add_cyl("Post", (0, 0, 0.88), 0.072, 0.058, 1.04, mat_iron, segs=18, bevel=0.015)
    add_torus("Collar", (0, 0, 1.38), 0.10, 0.028, mat_gold)
    add_cyl("Cup", (0, 0, 1.44), 0.14, 0.19, 0.10, mat_iron, segs=16, bevel=0.015)
    bulb = add_sphere("Bulb", (0, 0, 1.62), (0.17, 0.17, 0.20), mat_bulb, sub=3)
    add_cyl("Cap", (0, 0, 1.84), 0.24, 0.06, 0.18, mat_iron, segs=16, bevel=0.02)
    add_sphere("Fin", (0, 0, 1.96), (0.065, 0.065, 0.065), mat_gold, sub=2)

    add_camera(scene, (0.0, -4.2, 1.48), (0.0, 0.0, 0.98), ortho=True, ortho_scale=2.36)
    scene.render.filepath = os.path.join(RAW_PROPS, "prop_lamp.png")
    bpy.ops.render.render(write_still=True)

    ho = make_holdout_mat()
    mat_glow = make_tactile_mat("LampGlow", (255, 212, 112), emit_rgb=(255, 204, 96), emit_str=6.5)
    for o in bpy.data.objects:
        if o.type != "MESH": continue
        o.data.materials[0] = mat_glow if o == bulb else ho
    setup_solid_world(scene, top_rgb=(0, 0, 0), bot_rgb=(0, 0, 0), strength=0.0)
    for l in list(bpy.data.lights): l.energy = 0.0
    scene.render.filepath = os.path.join(RAW_PROPS, "prop_lamp_glow.png")
    bpy.ops.render.render(write_still=True)

    # Terracotta Blooming Flower Pot
    scene = reset_scene()
    setup_cycles(scene, res_x=64, res_y=64, samples=48, transparent=True, exposure=-0.16)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.25), scale=0.8, mode="day")
    pot_m = make_tactile_mat("Pot", (204, 116, 72), roughness=0.52, sss=0.14, ph_pack="clay_plaster", normal_str=0.16)
    leaf_m = make_tactile_mat("Leaf", (88, 178, 78), roughness=0.52, sss=0.26)
    flw1 = make_tactile_mat("F1", (250, 128, 158), roughness=0.38, sss=0.28)
    flw2 = make_tactile_mat("F2", (250, 214, 86), roughness=0.38, sss=0.28)
    add_cyl("Pot", (0, 0, 0.14), 0.22, 0.26, 0.28, pot_m, segs=20, bevel=0.03)
    add_torus("Rim", (0, 0, 0.26), 0.22, 0.048, pot_m)
    for lx, ly, lz, sc in [(-0.12, -0.05, 0.34, 0.14), (0.12, -0.04, 0.34, 0.14), (0.0, -0.10, 0.38, 0.16)]:
        add_sphere(f"PL_{lx}", (lx, ly, lz), (sc, sc, sc * 0.85), leaf_m, sub=2)
    add_sphere("PF1", (-0.10, -0.12, 0.44), (0.085, 0.085, 0.08), flw1, sub=2)
    add_sphere("PF2", (0.11, -0.10, 0.42), (0.08, 0.08, 0.075), flw2, sub=2)
    add_sphere("PF3", (0.0, -0.06, 0.50), (0.09, 0.09, 0.08), flw1, sub=2)
    add_camera(scene, (0.0, -2.0, 1.05), (0.0, 0.0, 0.28), ortho=True, ortho_scale=0.86)
    scene.render.filepath = os.path.join(RAW_PROPS, "prop_flowerpot.png")
    bpy.ops.render.render(write_still=True)

    # Porch Lantern
    scene = reset_scene()
    setup_cycles(scene, res_x=64, res_y=64, samples=48, transparent=True, exposure=-0.16)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.25), scale=0.8, mode="day")
    cap_m = make_tactile_mat("LCap", (74, 68, 84), roughness=0.42, metallic=0.25)
    glow_m = make_tactile_mat("LGlow", (255, 224, 118), roughness=0.20, sss=0.28, emit_rgb=(255, 208, 92), emit_str=3.5)
    add_cyl("CBot", (0, 0, 0.08), 0.15, 0.08, 0.08, cap_m, segs=16, bevel=0.02)
    add_sphere("LBulb", (0, 0, 0.24), (0.14, 0.14, 0.16), glow_m, sub=3)
    add_cyl("CTop", (0, 0, 0.40), 0.17, 0.08, 0.09, cap_m, segs=16, bevel=0.02)
    add_torus("Ring", (0, 0, 0.48), 0.06, 0.02, cap_m, rot=(math.radians(90), 0, 0))
    add_camera(scene, (0.0, -2.0, 0.88), (0.0, 0.0, 0.26), ortho=True, ortho_scale=0.76)
    scene.render.filepath = os.path.join(RAW_PROPS, "prop_lantern_porch.png")
    bpy.ops.render.render(write_still=True)


def render_clouds_particles_and_icons():
    # 1. Volumetric Clay Cloud
    scene = reset_scene()
    setup_cycles(scene, res_x=512, res_y=224, samples=56, transparent=True, exposure=-0.10)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.2), scale=1.5, mode="day")
    cloud_m = make_tactile_mat("Cloud", (252, 253, 255), roughness=0.68, sss=0.45, spec=0.16, sheen=0.40, ao_dark=0.86)
    for i, (x, y, z, sx, sy, sz) in enumerate([
        (-0.88, 0.0, 0.08, 0.44, 0.36, 0.34), (-0.42, -0.04, 0.22, 0.50, 0.42, 0.44),
        (0.08, -0.06, 0.30, 0.56, 0.44, 0.48), (0.56, -0.02, 0.18, 0.46, 0.40, 0.38),
        (0.95, 0.04, 0.05, 0.36, 0.32, 0.28),
    ]):
        add_sphere(f"C_{i}", (x, y, z), (sx, sy, sz), cloud_m, sub=3)
    add_camera(scene, (0.0, -4.5, 0.9), (0.0, 0.0, 0.16), ortho=True, ortho_scale=3.15)
    scene.render.filepath = os.path.join(RAW_PROPS, "weather_cloud.png")
    bpy.ops.render.render(write_still=True)

    # 2. Glowing Crescent Moon
    scene = reset_scene()
    setup_cycles(scene, res_x=256, res_y=256, samples=48, transparent=True, exposure=-0.10)
    setup_solid_world(scene, top_rgb=(12, 24, 68), bot_rgb=(20, 42, 98), strength=0.25)
    add_area_light(scene, "MKey", (-2.2, -3.0, 2.0), (0, 0, 0), energy=110.0, size=2.5, color_rgb=(255, 242, 198))
    moon_m = make_tactile_mat("ClayMoon", (255, 232, 148), roughness=0.46, sss=0.24, emit_rgb=(255, 214, 114), emit_str=1.05)
    crater_m = make_tactile_mat("ClayCrater", (234, 198, 112), roughness=0.58, sss=0.20, emit_rgb=(234, 186, 92), emit_str=0.60)
    m_main = add_sphere("MoonMain", (0, 0, 0), (0.68, 0.56, 0.68), moon_m, sub=4)
    m_cut = add_sphere("MoonCut", (0.28, -0.10, 0.20), (0.62, 0.85, 0.62), moon_m, sub=3)
    bm = m_main.modifiers.new("Bool", "BOOLEAN")
    bm.operation = "DIFFERENCE"; bm.object = m_cut
    bpy.context.view_layer.objects.active = m_main
    bpy.ops.object.modifier_apply(modifier="Bool")
    bpy.data.objects.remove(m_cut, do_unlink=True)
    smooth_bevel(m_main, bevel_w=0.0, subsurf=1)
    add_sphere("Cr1", (-0.36, -0.45, -0.15), (0.09, 0.06, 0.09), crater_m, sub=2)
    add_sphere("Cr2", (-0.22, -0.46, -0.36), (0.065, 0.05, 0.065), crater_m, sub=2)
    add_camera(scene, (0.0, -3.5, 0.0), (0.0, 0.0, 0.0), ortho=True, ortho_scale=2.05)
    scene.render.filepath = os.path.join(RAW_PROPS, "sky_moon.png")
    bpy.ops.render.render(write_still=True)

    # 3. For-Sale Wooden Signboard
    scene = reset_scene()
    setup_cycles(scene, res_x=184, res_y=192, samples=48, transparent=True, exposure=-0.16)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.55), scale=1.0, mode="day")
    wood_m = make_tactile_mat("SignWood", (158, 102, 58), roughness=0.54, ph_pack="brown_planks_04", normal_str=0.22)
    board_m = make_tactile_mat("SignBoard", (248, 232, 198), roughness=0.48, sss=0.16, ph_pack="clay_plaster", normal_str=0.14)
    paw_m = make_tactile_mat("SignPaw", (230, 112, 52), roughness=0.40, sss=0.20)
    add_cyl("Post", (0, 0, 0.36), 0.06, 0.055, 0.72, wood_m, segs=16, bevel=0.02)
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
    mesh = bpy.data.meshes.new("Board"); bm.to_mesh(mesh); bm.free()
    bobj = bpy.data.objects.new("Board", mesh); scene.collection.objects.link(bobj)
    bobj.location = (0, -0.05, 0.72); bobj.scale = (0.74, 0.11, 0.48); bobj.data.materials.append(board_m)
    smooth_bevel(bobj, bevel_w=0.07, bevel_segs=3)
    add_sphere("SPad", (0, -0.12, 0.68), (0.11, 0.04, 0.09), paw_m, sub=2)
    for tx, tz in [(-0.12, 0.80), (-0.04, 0.84), (0.04, 0.84), (0.12, 0.80)]:
        add_sphere(f"ST_{tx}", (tx, -0.12, tz), (0.042, 0.04, 0.045), paw_m, sub=2)
    add_camera(scene, (0.25, -3.2, 0.85), (0.0, 0.0, 0.54), ortho=True, ortho_scale=1.28)
    scene.render.filepath = os.path.join(RAW_PROPS, "sign_sale.png")
    bpy.ops.render.render(write_still=True)

    # 4. Braided Yarn Spirit
    scene = reset_scene()
    setup_cycles(scene, res_x=192, res_y=192, samples=52, transparent=True, exposure=-0.16)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.45), scale=1.0, mode="day")
    yarn_m = make_tactile_mat("YarnMain", (156, 114, 218), roughness=0.58, sss=0.26, sheen=0.55)
    yarn_hi = make_tactile_mat("YarnHi", (184, 148, 238), roughness=0.55, sss=0.26, sheen=0.55)
    eye_m = make_tactile_mat("Eye", (22, 18, 30), roughness=0.06, spec=0.92, coat=0.4)
    white_m = make_tactile_mat("EyeShine", (255, 255, 255), emit_rgb=(255, 255, 255), emit_str=1.5)
    add_sphere("YCore", (0, 0, 0.45), (0.42, 0.42, 0.40), yarn_m, sub=3)
    for i in range(6):
        ang = i * 0.52
        add_torus(f"YRing_{i}", (0, 0, 0.45), 0.36, 0.088, yarn_hi if i % 2 else yarn_m, rot=(ang, ang * 0.7, i * 0.4))
    for sx in (-1, 1):
        add_sphere(f"YEar_{sx}", (sx * 0.25, -0.05, 0.82), (0.12, 0.10, 0.16), yarn_m, sub=2)
        add_sphere(f"YEye_{sx}", (sx * 0.15, -0.40, 0.49), (0.065, 0.05, 0.08), eye_m, sub=2)
        add_sphere(f"YSh_{sx}", (sx * 0.13, -0.44, 0.52), (0.024, 0.02, 0.024), white_m, sub=1)
    add_camera(scene, (0.0, -3.2, 0.9), (0.0, 0.0, 0.48), ortho=True, ortho_scale=1.42)
    scene.render.filepath = os.path.join(RAW_PROPS, "spirit_yarn.png")
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    if "--trees" in sys.argv:
        render_seasonal_trees_and_bushes()
    else:
        render_seasonal_trees_and_bushes()
        render_pass_arch()
        render_streetlamp_and_upgrades()
        render_clouds_particles_and_icons()
