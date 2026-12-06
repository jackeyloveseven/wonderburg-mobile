import math
import os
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
    setup_solid_world, make_tactile_mat, upgrade_cc0_textured_mat,
    make_holdout_mat, add_camera, import_gltf_pack, smooth_bevel
)

RAW_BLDG = os.path.join(os.environ["TEMP"], "meow3d_bldg_v5_raw")
os.makedirs(RAW_BLDG, exist_ok=True)


def mesh_bounds_and_peak(meshes):
    bpy.context.view_layer.update()
    pts = [m.matrix_world @ v.co for m in meshes if m.type == "MESH" for v in m.data.vertices]
    xs = [p.x for p in pts]; ys = [p.y for p in pts]; zs = [p.z for p in pts]
    zmax = max(zs)
    top_pts = [p for p in pts if p.z >= zmax - 0.10]
    px = sum(p.x for p in top_pts) / max(1, len(top_pts))
    py = sum(p.y for p in top_pts) / max(1, len(top_pts))
    return (min(xs), max(xs), min(ys), max(ys), min(zs), zmax), (px, py, zmax)


def add_box(parent, name, loc, scale, mat, bevel=0.025, rot_deg=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.location = Vector(loc)
    obj.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    obj.scale = Vector(scale)
    obj.data.materials.append(mat)
    if bevel > 0:
        smooth_bevel(obj, bevel_w=bevel, bevel_segs=2)
    return obj


def add_sphere(parent, name, loc, scale, mat, sub=3, rot_deg=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.location = Vector(loc)
    obj.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    obj.scale = Vector(scale)
    obj.data.materials.append(mat)
    return obj


def add_cyl(parent, name, loc, r1, r2, h, mat, segs=24, bevel=0.015, rot_deg=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r1, radius2=r2, depth=h)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.location = Vector(loc)
    obj.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    obj.data.materials.append(mat)
    if bevel > 0:
        smooth_bevel(obj, bevel_w=bevel, bevel_segs=2)
    return obj


def add_torus(parent, name, loc, major_r, minor_r, mat, rot_deg=(0, 0, 0)):
    bpy.ops.mesh.primitive_torus_add(
        major_segments=32, minor_segments=14,
        major_radius=major_r, minor_radius=minor_r,
        location=loc,
        rotation=(math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2]))
    )
    obj = bpy.context.active_object
    obj.name = name
    obj.parent = parent
    for p in obj.data.polygons: p.use_smooth = True
    obj.data.materials.append(mat)
    return obj


def add_cat_ears(parent, cx, cy, cz, spread, ear_sc, outer_mat, inner_mat, rot_z_deg=0.0):
    holder = bpy.data.objects.new("CatEars", None)
    bpy.context.scene.collection.objects.link(holder)
    holder.parent = parent
    holder.location = Vector((cx, cy, cz))
    holder.rotation_euler = Euler((0, 0, math.radians(rot_z_deg)), "XYZ")

    for side in (-1, 1):
        tilt = math.radians(-14.0 * side)
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=20,
                              radius1=0.17 * ear_sc, radius2=0.03 * ear_sc, depth=0.33 * ear_sc)
        m = bpy.data.meshes.new(f"Ear_{side}")
        bm.to_mesh(m); bm.free()
        for p in m.polygons: p.use_smooth = True
        eo = bpy.data.objects.new(f"Ear_{side}", m)
        bpy.context.scene.collection.objects.link(eo)
        eo.parent = holder
        eo.location = Vector((side * spread, 0.0, 0.09 * ear_sc))
        eo.rotation_euler = Euler((math.radians(8.0), tilt, 0.0), "XYZ")
        eo.scale = Vector((1.0, 0.62, 1.0))
        eo.data.materials.append(outer_mat)
        smooth_bevel(eo, bevel_w=0.022 * ear_sc, bevel_segs=2, subsurf=1)

        add_sphere(holder, f"EarIn_{side}",
                   (side * spread * 1.02, -0.052 * ear_sc, 0.07 * ear_sc),
                   (0.072 * ear_sc, 0.036 * ear_sc, 0.108 * ear_sc), inner_mat, sub=2,
                   rot_deg=(8.0, -14.0 * side, 0.0))


def add_framed_window(parent, name, loc, w, h, rot_deg, glow_mat, frame_mat):
    holder = bpy.data.objects.new(name + "_grp", None)
    bpy.context.scene.collection.objects.link(holder)
    holder.parent = parent
    holder.location = Vector(loc)
    holder.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")

    add_box(holder, name + "_frm", (0, 0, 0), (w + 0.07, 0.07, h + 0.07), frame_mat, bevel=0.012)
    pane = add_box(holder, name + "_pane", (0, -0.02, 0), (w - 0.01, 0.04, h - 0.01), glow_mat, bevel=0.006)
    add_box(holder, name + "_mV", (0, -0.038, 0), (0.025, 0.025, h + 0.01), frame_mat, bevel=0.004)
    add_box(holder, name + "_mH", (0, -0.038, 0), (w + 0.01, 0.025, 0.025), frame_mat, bevel=0.004)
    add_box(holder, name + "_sill", (0, -0.048, -h * 0.5 - 0.03), (w + 0.11, 0.09, 0.045), frame_mat, bevel=0.01)
    return pane


def build_common_mats():
    return {
        "plinth": make_tactile_mat("PlinthStone", (196, 184, 168), roughness=0.66, sss=0.06,
                                   ph_pack="cobblestone_02", tex_scale=2.4, tex_tint_mix=0.22, normal_str=0.28, ao_dark=0.60),
        "step": make_tactile_mat("StepStone", (222, 208, 182), roughness=0.60, sss=0.10,
                                 ph_pack="clay_plaster", tex_scale=2.0, normal_str=0.20, ao_dark=0.66),
        "ear_pink": make_tactile_mat("EarPink", (252, 168, 168), roughness=0.44, sss=0.28, ao_dark=0.72),
        "glass_warm": make_tactile_mat("GlassWarm", (255, 224, 124), roughness=0.18, sss=0.20,
                                       spec=0.80, coat=0.3, emit_rgb=(255, 206, 92), emit_str=0.65, ao_dark=0.88),
        "glow_only": make_tactile_mat("GlowOnly", (255, 212, 98), roughness=0.2,
                                      emit_rgb=(255, 202, 86), emit_str=5.8, ao_dark=1.0),
        "glow_soft": make_tactile_mat("GlowSoft", (255, 206, 108), roughness=0.2,
                                      emit_rgb=(255, 194, 88), emit_str=1.6, ao_dark=1.0),
        "sisal": make_tactile_mat("Sisal", (216, 178, 120), roughness=0.76, sss=0.12,
                                  bump_amp=0.08, bump_scale=38.0, ao_dark=0.58),
        "gold": make_tactile_mat("GoldFin", (246, 194, 58), roughness=0.24, metallic=0.62, coat=0.2, ao_dark=0.70),
        "wood_dark": make_tactile_mat("WoodDark", (126, 76, 44), roughness=0.54, sss=0.08,
                                       ph_pack="brown_planks_04", tex_scale=2.6, normal_str=0.24, ao_dark=0.58),
        "wood_warm": make_tactile_mat("WoodWarm", (194, 132, 74), roughness=0.50, sss=0.12,
                                       ph_pack="brown_planks_04", tex_scale=2.6, normal_str=0.22, ao_dark=0.60),
    }


def retint_quaternius_house(meshes, wall_rgb, roof_rgb, wood_rgb, stone_rgb, glass_mat, bell_mat=None):
    """
    Strictly match ONLY true window/glass material slots ('window', 'glass') to glass_mat!
    Never match 'light' because Quaternius uses 'Wood_Light' and 'Stone_Light' for timber & stone!
    """
    m_wall = make_tactile_mat("QWall", wall_rgb, roughness=0.54, sss=0.16, ph_pack="clay_plaster",
                              tex_scale=2.4, tex_tint_mix=0.18, normal_str=0.24, ao_dark=0.58)
    m_roof = make_tactile_mat("QRoof", roof_rgb, roughness=0.40, sss=0.16, coat=0.16,
                              ph_pack="clay_roof_tiles", tex_scale=2.8, tex_tint_mix=0.18, normal_str=0.30, ao_dark=0.56)
    m_wood = make_tactile_mat("QWood", wood_rgb, roughness=0.52, sss=0.10,
                              ph_pack="brown_planks_04", tex_scale=2.6, tex_tint_mix=0.22, normal_str=0.25, ao_dark=0.58)
    w_lt = tuple(min(255, int(c * 1.18)) for c in wood_rgb)
    m_wood_lt = make_tactile_mat("QWoodLt", w_lt, roughness=0.50, sss=0.10,
                                 ph_pack="brown_planks_04", tex_scale=2.6, tex_tint_mix=0.18, normal_str=0.22, ao_dark=0.60)
    m_stone = make_tactile_mat("QStone", stone_rgb, roughness=0.62, sss=0.06,
                               ph_pack="cobblestone_02", tex_scale=2.4, tex_tint_mix=0.22, normal_str=0.28, ao_dark=0.58)
    s_lt = tuple(min(255, int(c * 1.12)) for c in stone_rgb)
    m_stone_lt = make_tactile_mat("QStoneLt", s_lt, roughness=0.60, sss=0.08,
                                  ph_pack="cobblestone_02", tex_scale=2.4, tex_tint_mix=0.18, normal_str=0.24, ao_dark=0.60)
    m_dark = make_tactile_mat("QDark", (76, 52, 38), roughness=0.55, ao_dark=0.58)

    for obj in meshes:
        if obj.type != "MESH": continue
        for i, mat in enumerate(list(obj.data.materials)):
            mn = (mat.name if mat else "").lower()
            if "window" in mn or "glass" in mn:
                obj.data.materials[i] = glass_mat
            elif "bell" in mn and bell_mat is not None:
                obj.data.materials[i] = bell_mat
            elif any(k in mn for k in ("roof", "tile", "shingle")):
                obj.data.materials[i] = m_roof
            elif any(k in mn for k in ("plaster", "wall", "beige", "cream")):
                obj.data.materials[i] = m_wall
            elif "stone_light" in mn:
                obj.data.materials[i] = m_stone_lt
            elif any(k in mn for k in ("stone", "brick", "grey", "gray", "chimney", "rock")):
                obj.data.materials[i] = m_stone
            elif "wood_light" in mn:
                obj.data.materials[i] = m_wood_lt
            elif any(k in mn for k in ("wood", "plank", "log", "brown", "beam", "door", "timber")):
                obj.data.materials[i] = m_wood
            elif any(k in mn for k in ("dark", "metal", "iron", "black")):
                obj.data.materials[i] = m_dark
            else:
                obj.data.materials[i] = m_wood
        for p in obj.data.polygons: p.use_smooth = True


def retint_kaykit_atlas(meshes, atlas_path):
    """Swap a KayKit building's shared atlas texture.

    Every KayKit hexagon building uses ONE material slot ('hexagons_medieval') and takes
    all of its colour from a 15KB atlas, so per-slot retinting is impossible. The pack
    ships the same geometry in five colour families (blue/green/red/yellow/neutral), which
    means the clean way to move a building into the warm palette is to point its image
    texture node at the yellow family atlas instead of the blue one.
    """
    if not os.path.exists(atlas_path):
        print("  ATLAS MISSING:", atlas_path)
        return
    # check_existing MUST be False: all five KayKit colour families ship an atlas called
    # 'hexagons_medieval.png', so reusing an existing datablock silently hands back the
    # blue image that the glTF importer just loaded.
    img = bpy.data.images.load(atlas_path, check_existing=False)
    img.name = "atlas_" + os.path.basename(os.path.dirname(atlas_path))
    for obj in meshes:
        if obj.type != "MESH":
            continue
        for mat in obj.data.materials:
            if not mat or not mat.use_nodes:
                continue
            for node in mat.node_tree.nodes:
                if node.type == "TEX_IMAGE":
                    node.image = img


def retint_kaykit_roof(meshes, roof_rgb, wall_rgb=None, wood_rgb=None, stone_rgb=None):
    """Reassign KayKit building materials by slot name.

    KayKit packs ship one shared atlas per colour family (blue/green/red/yellow), so the
    church arrives with a cold blue roof. Swapping the slots keeps the geometry while
    pulling the building into the warm palette the rest of the town uses.
    """
    mats = {}
    if roof_rgb:
        mats["roof"] = make_tactile_mat("KKRoof", roof_rgb, roughness=0.40, sss=0.16, coat=0.16,
                                        ph_pack="clay_roof_tiles", tex_scale=2.8,
                                        tex_tint_mix=0.18, normal_str=0.30, ao_dark=0.56)
    if wall_rgb:
        mats["wall"] = make_tactile_mat("KKWall", wall_rgb, roughness=0.54, sss=0.16,
                                        ph_pack="clay_plaster", tex_scale=2.4,
                                        tex_tint_mix=0.18, normal_str=0.24, ao_dark=0.58)
    if wood_rgb:
        mats["wood"] = make_tactile_mat("KKWood", wood_rgb, roughness=0.52, sss=0.10,
                                        ph_pack="brown_planks_04", tex_scale=2.6,
                                        tex_tint_mix=0.22, normal_str=0.25, ao_dark=0.58)
    if stone_rgb:
        mats["stone"] = make_tactile_mat("KKStone", stone_rgb, roughness=0.62, sss=0.06,
                                         ph_pack="cobblestone_02", tex_scale=2.4,
                                         tex_tint_mix=0.22, normal_str=0.28, ao_dark=0.58)
    for obj in meshes:
        if obj.type != "MESH":
            continue
        for i, mat in enumerate(list(obj.data.materials)):
            mn = (mat.name if mat else "").lower()
            if "roof" in mn and "roof" in mats:
                obj.data.materials[i] = mats["roof"]
            elif any(k in mn for k in ("wall", "plaster", "beige", "cream")) and "wall" in mats:
                obj.data.materials[i] = mats["wall"]
            elif any(k in mn for k in ("wood", "plank", "beam", "door", "timber")) and "wood" in mats:
                obj.data.materials[i] = mats["wood"]
            elif any(k in mn for k in ("stone", "brick", "rock", "foundation")) and "stone" in mats:
                obj.data.materials[i] = mats["stone"]
        for p in obj.data.polygons:
            p.use_smooth = True


def upgrade_kaykit_meshes(meshes, sat=1.22, val=1.02, ph_pack="clay_plaster"):
    for obj in meshes:
        if obj.type != "MESH": continue
        for mat in obj.data.materials:
            upgrade_cc0_textured_mat(mat, saturation=sat, value_gain=val, roughness=0.48,
                                     sss=0.14, coat=0.08, ao_dark=0.58, ao_dist=0.35,
                                     ph_normal_pack=ph_pack, normal_str=0.18)
        for p in obj.data.polygons: p.use_smooth = True


def render_building(name, build_fn, cam_ortho=2.45, cam_loc=(0.0, -4.8, 2.75), cam_tgt=(0.0, 0.0, 0.72)):
    scene = reset_scene()
    setup_cycles(scene, res_x=768, res_y=768, samples=64, transparent=True, exposure=-0.20)
    setup_diorama_studio_lighting(scene, target=cam_tgt, scale=1.25, mode="day")

    root = bpy.data.objects.new("HouseRoot", None)
    scene.collection.objects.link(root)

    common = build_common_mats()
    glow_spec = build_fn(scene, root, common)

    add_camera(scene, cam_loc, cam_tgt, ortho=True, ortho_scale=cam_ortho)
    day_path = os.path.join(RAW_BLDG, f"{name}_day.png")
    scene.render.filepath = day_path
    bpy.ops.render.render(write_still=True)

    if glow_spec:
        ho = make_holdout_mat()
        # Map specific glowing materials to GlowOnly or GlowSoft (everything else becomes opaque Holdout!)
        glow_map = {common["glass_warm"]: common["glow_only"]}
        if isinstance(glow_spec, dict):
            glow_map.update(glow_spec)
        elif isinstance(glow_spec, (list, tuple, set)):
            for m in glow_spec:
                glow_map[m] = common["glow_only"]

        for o in list(bpy.data.objects):
            if o.type != "MESH": continue
            for i, m in enumerate(list(o.data.materials)):
                if m in glow_map:
                    o.data.materials[i] = glow_map[m]
                else:
                    o.data.materials[i] = ho
        setup_solid_world(scene, top_rgb=(0, 0, 0), bot_rgb=(0, 0, 0), strength=0.0)
        for l in list(bpy.data.lights):
            l.energy = 0.0
        glow_path = os.path.join(RAW_BLDG, f"{name}_glow.png")
        scene.render.filepath = glow_path
        bpy.ops.render.render(write_still=True)
    print("Rendered v5 3D building:", name)


def build_plot_empty(scene, root, common, snow=False):
    if snow:
        turf_m = make_tactile_mat("PlotSnow", (212, 228, 246), roughness=0.62, sss=0.24,
                                  ph_pack="snow_02", tex_tint_mix=0.14, normal_str=0.20, ao_dark=0.70)
        peb_m = make_tactile_mat("PlotPebS", (166, 184, 204), roughness=0.62, ao_dark=0.66)
    else:
        turf_m = make_tactile_mat("PlotTurf", (114, 174, 72), roughness=0.76, sss=0.16,
                                  bump_amp=0.04, bump_scale=24.0, ao_dark=0.64)
        peb_m = make_tactile_mat("PlotPeb", (206, 188, 158), roughness=0.64, ph_pack="cobblestone_02", normal_str=0.18)

    post_m = common["wood_warm"]
    rope_m = common["sisal"]
    sign_m = make_tactile_mat("PlotSign", (244, 224, 188), roughness=0.46, sss=0.16, ph_pack="clay_plaster", normal_str=0.12)
    paw_m = make_tactile_mat("PlotPaw", (228, 114, 52), roughness=0.40, sss=0.20)

    # Low soft pad (edges feathered softly in postprocess_buildings.py so NO sharp disc border!)
    add_cyl(root, "TurfPad", (0, 0, 0.014), 0.68, 0.64, 0.028, turf_m, segs=32, bevel=0.012)
    pts = [(-0.46, -0.32), (0.46, -0.32), (0.46, 0.32), (-0.46, 0.32)]
    for i, (px, py) in enumerate(pts):
        add_cyl(root, f"Stake_{i}", (px, py, 0.17), 0.056, 0.048, 0.32, post_m, segs=16, bevel=0.014)
        add_sphere(root, f"Cap_{i}", (px, py, 0.33), (0.064, 0.064, 0.045), post_m, sub=2)
        nx, ny = pts[(i + 1) % 4]
        mx, my = (px + nx) * 0.5, (py + ny) * 0.5
        dx, dy = nx - px, ny - py
        ln = math.hypot(dx, dy)
        ang = math.degrees(math.atan2(dy, dx))
        add_cyl(root, f"Rope_{i}", (mx, my, 0.22), 0.024, 0.024, ln, rope_m, segs=12, bevel=0.005, rot_deg=(0, 90, ang))

    add_cyl(root, "MidPost", (-0.06, 0.04, 0.17), 0.038, 0.034, 0.30, common["wood_dark"], segs=14, bevel=0.01)
    add_box(root, "MidPlaque", (-0.06, 0.02, 0.33), (0.34, 0.06, 0.22), sign_m, bevel=0.025, rot_deg=(0, 0, -10))
    add_sphere(root, "SignPaw", (-0.06, -0.02, 0.32), (0.065, 0.025, 0.055), paw_m, sub=2, rot_deg=(0, 0, -10))
    for px, py, sc in [(0.02, -0.38, 0.09), (-0.12, -0.28, 0.075), (0.14, -0.30, 0.07)]:
        add_sphere(root, f"Step_{px}", (px, py, 0.036), (sc, sc * 0.85, 0.028), peb_m, sub=2)
    return False


def build_plot_empty_day(scene, root, common):
    return build_plot_empty(scene, root, common, snow=False)


def build_plot_empty_snow(scene, root, common):
    return build_plot_empty(scene, root, common, snow=True)


def build_plot_scaffold(scene, root, common):
    """Full-height 2-tier 3D wooden scaffolding tower so rising houses are genuinely framed during construction!"""
    add_box(root, "DirtPad", (0, 0, 0.025), (1.34, 1.22, 0.05), common["step"], bevel=0.025)
    h, ms = import_gltf_pack("kaykit/medieval-hexagon-pack-1.0.1/Assets/gltf/buildings/neutral/building_scaffolding.gltf",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -25), scale=(0.82, 0.82, 0.92))
    upgrade_kaykit_meshes(ms, sat=1.16, val=1.02, ph_pack="brown_planks_04")

    # Add full-height timber scaffolding frame poles, upper plank deck & cross braces!
    pole_m = common["wood_warm"]
    dark_m = common["wood_dark"]
    tarp_m = make_tactile_mat("ScafTarp", (236, 208, 152), roughness=0.68, sss=0.14, ao_dark=0.64)
    corners = [(-0.56, -0.46), (0.56, -0.46), (0.56, 0.46), (-0.56, 0.46)]
    for i, (cx, cy) in enumerate(corners):
        add_cyl(root, f"SPole_{i}", (cx, cy, 0.86), 0.044, 0.040, 1.66, pole_m, segs=12, bevel=0.01)
    # Upper & mid ledger rails + plank catwalks
    for z in (0.78, 1.38):
        add_box(root, f"RailF_{z}", (0, -0.46, z), (1.16, 0.055, 0.055), pole_m, bevel=0.01)
        add_box(root, f"RailB_{z}", (0, 0.46, z), (1.16, 0.055, 0.055), pole_m, bevel=0.01)
        add_box(root, f"RailL_{z}", (-0.56, 0, z), (0.055, 0.94, 0.055), pole_m, bevel=0.01)
        add_box(root, f"RailR_{z}", (0.56, 0, z), (0.055, 0.94, 0.055), pole_m, bevel=0.01)
    # Top plank walkway & ladder on right front
    add_box(root, "DeckTopF", (0, -0.34, 1.36), (1.08, 0.24, 0.045), dark_m, bevel=0.01)
    add_box(root, "DeckMidL", (-0.42, 0, 0.80), (0.26, 0.84, 0.045), dark_m, bevel=0.01)
    # Diagonal cross-braces on left & front-right
    add_cyl(root, "BraceF", (-0.28, -0.47, 1.08), 0.025, 0.025, 0.86, dark_m, segs=10, rot_deg=(0, 46, 0))
    add_cyl(root, "BraceR", (0.57, 0.0, 1.08), 0.025, 0.025, 0.96, dark_m, segs=10, rot_deg=(50, 0, 0))
    # Top crossbeam + tiny pulley beam
    add_box(root, "TopBeam", (0, -0.46, 1.66), (1.24, 0.065, 0.065), dark_m, bevel=0.012)
    add_box(root, "CanopyTop", (-0.28, -0.22, 1.48), (0.54, 0.44, 0.05), tarp_m, bevel=0.015, rot_deg=(12, 0, 0))

    h2, ms2 = import_gltf_pack("kaykit/resource-bits-1.0/Assets/gltf/Wood_Log_Stack.gltf",
                               parent=root, loc=(0.54, -0.38, 0.04), rot_deg=(0, 0, 28), scale=(0.36, 0.36, 0.36))
    upgrade_kaykit_meshes(ms2, sat=1.18, val=1.02, ph_pack="brown_planks_04")
    return False


def build_house_1(scene, root, common):
    h, ms = import_gltf_pack("quaternius/medieval_village_pack/House_1.glb",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -32), scale=(0.50, 0.50, 0.50))
    retint_quaternius_house(ms, wall_rgb=(248, 224, 182), roof_rgb=(226, 98, 56),
                            wood_rgb=(184, 118, 62), stone_rgb=(194, 182, 166), glass_mat=common["glass_warm"])
    _, (px, py, zmax) = mesh_bounds_and_peak(ms)
    add_box(root, "StoneBase", (0, 0, 0.04), (1.06, 1.00, 0.08), common["plinth"], bevel=0.03, rot_deg=(0, 0, -32))
    add_cat_ears(root, px - 0.14, py - 0.16, zmax - 0.16, spread=0.18, ear_sc=0.80,
                 outer_mat=make_tactile_mat("H1Ear", (226, 98, 56), roughness=0.40, sss=0.16, ph_pack="clay_roof_tiles", normal_str=0.22),
                 inner_mat=common["ear_pink"], rot_z_deg=-32)
    add_box(root, "H1Step", (-0.32, -0.54, 0.04), (0.36, 0.20, 0.08), common["step"], bevel=0.025, rot_deg=(0, 0, -32))
    add_cyl(root, "ScrBase", (0.50, -0.34, 0.06), 0.15, 0.15, 0.07, common["wood_warm"], segs=18, bevel=0.02)
    add_cyl(root, "ScrPost", (0.50, -0.34, 0.30), 0.065, 0.060, 0.44, common["sisal"], segs=16, bevel=0.015)
    add_sphere(root, "ScrBall", (0.50, -0.34, 0.54), (0.095, 0.095, 0.095),
               make_tactile_mat("ScrPom", (234, 96, 62), roughness=0.44, sss=0.24), sub=2)
    return True


def build_house_2(scene, root, common):
    wall_m = make_tactile_mat("H2Wall", (248, 232, 202), roughness=0.52, sss=0.18,
                              ph_pack="clay_plaster", tex_scale=2.2, normal_str=0.20, ao_dark=0.58)
    yarn_a = make_tactile_mat("H2YarnA", (82, 166, 208), roughness=0.56, sss=0.22, sheen=0.55,
                              bump_amp=0.045, bump_scale=32.0, ao_dark=0.56)
    yarn_b = make_tactile_mat("H2YarnB", (118, 194, 228), roughness=0.54, sss=0.22, sheen=0.55,
                              bump_amp=0.045, bump_scale=32.0, ao_dark=0.60)
    yarn_c = make_tactile_mat("H2YarnC", (64, 142, 186), roughness=0.58, sss=0.20, sheen=0.55, ao_dark=0.54)
    pink_y = make_tactile_mat("H2PinkY", (244, 134, 162), roughness=0.54, sss=0.24, sheen=0.55)

    add_cyl(root, "Base", (0, 0, 0.05), 0.70, 0.68, 0.10, common["plinth"], segs=32, bevel=0.025)
    add_cyl(root, "WallDrum", (0, 0, 0.44), 0.56, 0.58, 0.74, wall_m, segs=32, bevel=0.025)
    for k in range(6):
        ang = math.radians(k * 60.0 + 30.0)
        add_box(root, f"Col_{k}", (math.cos(ang) * 0.57, math.sin(ang) * 0.57, 0.44),
                (0.09, 0.09, 0.74), common["wood_warm"], bevel=0.015, rot_deg=(0, 0, math.degrees(ang)))

    add_sphere(root, "YarnCore", (0, 0, 1.10), (0.64, 0.64, 0.54), yarn_a, sub=4)
    strands = [
        (24, 12, 0, 0.59, 0.068), (-28, 34, 42, 0.59, 0.065), (54, -24, 88, 0.58, 0.068),
        (16, 62, 125, 0.58, 0.065), (-44, -26, 22, 0.58, 0.068), (68, 18, 155, 0.57, 0.064),
        (-12, -58, 70, 0.58, 0.065), (38, 44, -40, 0.57, 0.062),
    ]
    mats_y = [yarn_b, yarn_a, yarn_c]
    for i, (rx, ry, rz, mr, minr) in enumerate(strands):
        add_torus(root, f"YS_{i}", (0, 0, 1.10), mr, minr, mats_y[i % 3], rot_deg=(rx, ry, rz))

    add_cat_ears(root, 0.0, 0.0, 1.56, spread=0.25, ear_sc=0.92, outer_mat=yarn_a, inner_mat=common["ear_pink"], rot_z_deg=-32)

    door_grp = bpy.data.objects.new("DoorGrp", None)
    scene.collection.objects.link(door_grp); door_grp.parent = root
    door_grp.rotation_euler = Euler((0, 0, math.radians(-32)), "XYZ")

    add_box(door_grp, "DoorFrm", (0, -0.55, 0.35), (0.36, 0.14, 0.54), common["wood_dark"], bevel=0.025)
    add_box(door_grp, "DoorPanel", (0, -0.58, 0.34), (0.26, 0.06, 0.46), common["wood_warm"], bevel=0.015)
    add_box(door_grp, "DoorHood", (0, -0.62, 0.62), (0.44, 0.20, 0.08), yarn_c, bevel=0.02, rot_deg=(18, 0, 0))
    add_sphere(door_grp, "Knob", (0.09, -0.62, 0.32), (0.025, 0.025, 0.025), common["gold"], sub=2)
    add_box(door_grp, "DoorGlass", (0, -0.625, 0.45), (0.16, 0.04, 0.16), common["glass_warm"], bevel=0.008)
    add_box(door_grp, "DoorStep", (0, -0.72, 0.04), (0.42, 0.22, 0.09), common["step"], bevel=0.025)
    add_framed_window(door_grp, "WinL", (-0.56, 0.02, 0.50), 0.25, 0.25, (0, 0, -88), common["glass_warm"], common["wood_dark"])
    add_framed_window(door_grp, "WinR", (0.46, -0.32, 0.50), 0.24, 0.24, (0, 0, 56), common["glass_warm"], common["wood_dark"])
    add_sphere(door_grp, "MiniYarn", (-0.52, -0.44, 0.17), (0.15, 0.15, 0.14), pink_y, sub=3)
    return True


def build_house_3(scene, root, common):
    h, ms = import_gltf_pack("quaternius/medieval_village_pack/House_2.glb",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -32), scale=(0.48, 0.48, 0.50))
    retint_quaternius_house(ms, wall_rgb=(254, 228, 146), roof_rgb=(228, 92, 58),
                            wood_rgb=(176, 112, 58), stone_rgb=(202, 188, 168), glass_mat=common["glass_warm"])
    _, (px, py, zmax) = mesh_bounds_and_peak(ms)
    add_box(root, "Base", (0, 0, 0.04), (1.14, 1.08, 0.08), common["plinth"], bevel=0.03, rot_deg=(0, 0, -32))
    add_cat_ears(root, px - 0.10, py - 0.12, zmax - 0.16, spread=0.19, ear_sc=0.82,
                 outer_mat=make_tactile_mat("H3Ear", (228, 92, 58), roughness=0.40, sss=0.16, ph_pack="clay_roof_tiles"),
                 inner_mat=common["ear_pink"], rot_z_deg=-32)
    dg = bpy.data.objects.new("H3DoorG", None); scene.collection.objects.link(dg); dg.parent = root
    dg.rotation_euler = Euler((0, 0, math.radians(-32)), "XYZ")
    add_box(dg, "DFrm", (0.0, -0.34, 0.28), (0.30, 0.12, 0.44), common["wood_dark"], bevel=0.02)
    add_box(dg, "DPnl", (0.0, -0.37, 0.27), (0.21, 0.06, 0.38), common["wood_warm"], bevel=0.012)
    add_box(dg, "DGls", (0.0, -0.39, 0.36), (0.11, 0.04, 0.10), common["glass_warm"], bevel=0.008)
    add_sphere(dg, "DKnb", (0.07, -0.41, 0.25), (0.02, 0.02, 0.02), common["gold"], sub=2)
    add_box(dg, "Step", (0.0, -0.50, 0.04), (0.38, 0.20, 0.08), common["step"], bevel=0.025)
    return True


def build_house_4(scene, root, common):
    """House 4: 花园猫别墅 (Real framed windows & recessed glowing arched door window — NO floating orb!)."""
    h, ms = import_gltf_pack("kaykit/medieval-hexagon-pack-1.0.1/Assets/gltf/buildings/green/building_home_B_green.gltf",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -32), scale=(0.88, 0.88, 0.88))
    upgrade_kaykit_meshes(ms, sat=1.24, val=1.02, ph_pack="clay_plaster")
    (xmin, xmax, ymin, ymax, zmin, zmax), (px, py, _) = mesh_bounds_and_peak(ms)

    moss_m = make_tactile_mat("H4Moss", (92, 174, 72), roughness=0.56, sss=0.24, ao_dark=0.58)
    flw_p = make_tactile_mat("H4FlwP", (250, 134, 168), roughness=0.38, sss=0.28)
    flw_y = make_tactile_mat("H4FlwY", (250, 206, 78), roughness=0.38, sss=0.28)
    roof_m = make_tactile_mat("H4Roof", (78, 168, 108), roughness=0.44, sss=0.20)

    add_cat_ears(root, px, py, zmax - 0.14, spread=0.18, ear_sc=0.78, outer_mat=roof_m, inner_mat=common["ear_pink"], rot_z_deg=-32)
    for fx, fy, fz, r in [(-0.20, -0.14, 0.84, 0.11), (0.18, -0.04, 0.80, 0.12), (0.24, 0.14, 0.70, 0.11), (-0.12, 0.14, 0.88, 0.10)]:
        add_sphere(root, f"Moss_{fx}", (fx, fy, fz), (r, r, r * 0.68), moss_m, sub=2)
        add_sphere(root, f"Flw_{fx}", (fx + 0.03, fy - 0.05, fz + r * 0.55), (0.052, 0.052, 0.045), flw_p if fx < 0 else flw_y, sub=2)

    # Flush glowing windows strictly recessed cleanly on exterior walls (NO floating spheres!)
    add_framed_window(root, "W1R", (0.35, 0.00, 0.42), 0.22, 0.22, (0, 0, 58), common["glass_warm"], common["wood_dark"])
    add_framed_window(root, "W1F", (-0.16, -0.33, 0.44), 0.16, 0.18, (0, 0, -32), common["glass_warm"], common["wood_dark"])
    return True


def build_house_5(scene, root, common):
    wall_m = make_tactile_mat("H5Wall", (246, 222, 182), roughness=0.52, sss=0.16, ph_pack="clay_plaster", normal_str=0.20, ao_dark=0.58)
    roof_m = make_tactile_mat("H5Roof", (226, 112, 62), roughness=0.42, sss=0.18, ph_pack="clay_roof_tiles", normal_str=0.26, ao_dark=0.56)
    plush_m = make_tactile_mat("H5Plush", (238, 166, 112), roughness=0.62, sss=0.24, sheen=0.55, ao_dark=0.60)

    add_box(root, "Base", (0, 0, 0.05), (1.26, 1.10, 0.10), common["plinth"], bevel=0.03)
    add_box(root, "Cabin1", (-0.06, 0.02, 0.46), (1.00, 0.86, 0.74), wall_m, bevel=0.03)
    for cx in (-0.52, 0.40):
        for cy in (-0.36, 0.40):
            add_cyl(root, f"Beam_{cx}_{cy}", (cx, cy, 0.46), 0.052, 0.052, 0.74, common["wood_dark"], segs=12, bevel=0.01)

    add_box(root, "DoorFrm", (-0.06, -0.41, 0.35), (0.34, 0.10, 0.52), common["wood_dark"], bevel=0.02)
    add_box(root, "Door", (-0.06, -0.44, 0.33), (0.24, 0.06, 0.44), common["wood_warm"], bevel=0.012)
    add_box(root, "DoorG", (-0.06, -0.45, 0.43), (0.16, 0.04, 0.17), common["glass_warm"], bevel=0.008)
    add_box(root, "Step", (-0.06, -0.56, 0.05), (0.42, 0.22, 0.09), common["step"], bevel=0.025)

    add_cyl(root, "DeckMid", (-0.04, 0.0, 0.88), 0.72, 0.72, 0.09, plush_m, segs=32, bevel=0.03)
    for rx in (-0.42, -0.22, -0.02, 0.18, 0.38):
        add_cyl(root, f"RailP_{rx}", (rx, -0.56, 1.00), 0.026, 0.026, 0.18, common["wood_warm"], segs=10, bevel=0.006)
    add_box(root, "RailBar", (-0.02, -0.56, 1.09), (0.86, 0.045, 0.045), common["wood_warm"], bevel=0.012)

    add_box(root, "Cabin2", (-0.22, 0.04, 1.24), (0.62, 0.58, 0.60), wall_m, bevel=0.025)
    bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=4, radius1=0.58, radius2=0.05, depth=0.46)
    rm = bpy.data.meshes.new("Roof2"); bm.to_mesh(rm); bm.free()
    ro = bpy.data.objects.new("Roof2", rm); scene.collection.objects.link(ro); ro.parent = root
    ro.location = (-0.22, 0.04, 1.74); ro.rotation_euler = (0, 0, math.radians(45)); ro.data.materials.append(roof_m)
    smooth_bevel(ro, 0.025, 2)
    add_cat_ears(root, -0.22, 0.04, 1.88, spread=0.17, ear_sc=0.78, outer_mat=roof_m, inner_mat=common["ear_pink"])

    add_cyl(root, "SisPost", (0.40, -0.04, 1.34), 0.11, 0.11, 0.84, common["sisal"], segs=20, bevel=0.015)
    add_cyl(root, "LookBed", (0.40, -0.04, 1.78), 0.27, 0.24, 0.10, plush_m, segs=24, bevel=0.03)
    add_cyl(root, "MiniStep", (0.44, -0.32, 1.28), 0.17, 0.17, 0.06, plush_m, segs=20, bevel=0.02)
    add_box(root, "CatRamp", (0.20, -0.34, 1.09), (0.42, 0.14, 0.04), common["wood_warm"], bevel=0.01, rot_deg=(0, -34, 0))
    add_sphere(root, "Pom", (0.56, -0.16, 1.56), (0.072, 0.072, 0.072), roof_m, sub=2)

    add_framed_window(root, "W1F_R", (0.26, -0.41, 0.48), 0.22, 0.22, (0, 0, 0), common["glass_warm"], common["wood_dark"])
    add_framed_window(root, "W1R", (0.44, 0.02, 0.50), 0.24, 0.24, (0, 0, 90), common["glass_warm"], common["wood_dark"])
    add_framed_window(root, "W1L", (-0.56, 0.02, 0.50), 0.24, 0.24, (0, 0, -90), common["glass_warm"], common["wood_dark"])
    add_framed_window(root, "W2F", (-0.22, -0.25, 1.24), 0.24, 0.24, (0, 0, 0), common["glass_warm"], common["wood_dark"])

    root.rotation_euler = Euler((0, 0, math.radians(-30)), "XYZ")
    return True


def build_house_6(scene, root, common):
    h, ms = import_gltf_pack("quaternius/medieval_village_pack/Inn.glb",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -32), scale=(0.42, 0.42, 0.46))
    retint_quaternius_house(ms, wall_rgb=(248, 238, 218), roof_rgb=(68, 164, 138),
                            wood_rgb=(162, 108, 66), stone_rgb=(202, 194, 180), glass_mat=common["glass_warm"])
    _, (px, py, zmax) = mesh_bounds_and_peak(ms)
    add_box(root, "Base", (0, 0, 0.04), (1.30, 1.24, 0.08), common["plinth"], bevel=0.03, rot_deg=(0, 0, -32))
    roof_m = make_tactile_mat("H6Ear", (68, 164, 138), roughness=0.40, sss=0.16, coat=0.16, ph_pack="clay_roof_tiles")
    add_cat_ears(root, px, py, zmax - 0.14, spread=0.22, ear_sc=0.84, outer_mat=roof_m, inner_mat=common["ear_pink"], rot_z_deg=-32)
    add_sphere(root, "Finial", (px, py, zmax + 0.05), (0.085, 0.085, 0.085), common["gold"], sub=2)
    add_box(root, "Step", (-0.34, -0.60, 0.04), (0.44, 0.22, 0.08), common["step"], bevel=0.025, rot_deg=(0, 0, -32))
    return True


def build_shop_workshop(scene, root, common):
    h, ms = import_gltf_pack("quaternius/medieval_village_pack/Blacksmith.glb",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -32), scale=(0.44, 0.44, 0.44))
    retint_quaternius_house(ms, wall_rgb=(246, 216, 168), roof_rgb=(218, 92, 56),
                            wood_rgb=(164, 100, 56), stone_rgb=(188, 178, 164), glass_mat=common["glass_warm"])
    _, (px, py, zmax) = mesh_bounds_and_peak(ms)
    h2, ms2 = import_gltf_pack("kaykit/resource-bits-1.0/Assets/gltf/Wood_Log_Stack.gltf",
                               parent=root, loc=(0.54, -0.34, 0.04), rot_deg=(0, 0, 58), scale=(0.24, 0.24, 0.24))
    upgrade_kaykit_meshes(ms2, sat=1.18, val=1.00, ph_pack="brown_planks_04")
    add_cat_ears(root, px, py, zmax - 0.14, spread=0.20, ear_sc=0.82,
                 outer_mat=make_tactile_mat("WRoof", (218, 92, 56), roughness=0.42, ph_pack="clay_roof_tiles"),
                 inner_mat=common["ear_pink"], rot_z_deg=-32)
    add_box(root, "Step", (-0.34, -0.60, 0.04), (0.40, 0.22, 0.08), common["step"], bevel=0.025, rot_deg=(0, 0, -32))
    return True


def build_shop_garden(scene, root, common):
    wall_m = make_tactile_mat("GWall", (246, 236, 214), roughness=0.52, sss=0.16, ph_pack="clay_plaster")
    trim_m = make_tactile_mat("GTrim", (82, 164, 120), roughness=0.40, sss=0.16, coat=0.12)
    glass_dome = make_tactile_mat("GlassDome", (174, 238, 226), roughness=0.12, sss=0.10, spec=0.85,
                                 coat=0.4, coat_rough=0.08, transmission=0.72, alpha=0.74, ior=1.42, ao_dark=0.92)
    leaf_m = make_tactile_mat("GLeaf", (88, 184, 78), roughness=0.52, sss=0.26, ao_dark=0.60)
    flw_p = make_tactile_mat("GFlwP", (250, 142, 174), roughness=0.38, sss=0.28)
    flw_y = make_tactile_mat("GFlwY", (250, 212, 88), roughness=0.38, sss=0.28)

    add_box(root, "Base", (0, 0, 0.05), (1.20, 1.16, 0.10), common["plinth"], bevel=0.03)
    add_box(root, "LowerWall", (0, 0, 0.34), (1.04, 1.00, 0.48), wall_m, bevel=0.025)
    add_box(root, "Collar", (0, 0, 0.60), (1.10, 1.06, 0.08), trim_m, bevel=0.025)

    for ix, iy, iz, ir in [(-0.18, 0.06, 0.84, 0.25), (0.18, -0.06, 0.80, 0.22), (0.0, 0.08, 1.00, 0.20)]:
        add_sphere(root, f"InPl_{ix}", (ix, iy, iz), (ir, ir, ir * 0.86), leaf_m, sub=2)
    for fx, fy, fz, fm in [(-0.14, -0.10, 1.04, flw_p), (0.14, -0.12, 0.96, flw_y), (0.02, -0.04, 1.18, flw_p)]:
        add_sphere(root, f"InFlw_{fx}", (fx, fy, fz), (0.09, 0.09, 0.085), fm, sub=2)

    add_sphere(root, "Dome", (0, 0, 0.70), (0.53, 0.53, 0.58), glass_dome, sub=4)
    for rz in (0, 45, 90, 135):
        add_torus(root, f"Rib_{rz}", (0, 0, 0.70), 0.53, 0.026, trim_m, rot_deg=(90, 0, rz))
    add_cat_ears(root, 0.0, 0.0, 1.20, spread=0.20, ear_sc=0.78, outer_mat=trim_m, inner_mat=common["ear_pink"])

    add_box(root, "DoorFrm", (0, -0.51, 0.31), (0.30, 0.10, 0.42), common["wood_dark"], bevel=0.02)
    add_box(root, "DoorG", (0, -0.54, 0.31), (0.18, 0.05, 0.32), common["glass_warm"], bevel=0.01)
    add_framed_window(root, "WinR", (0.52, 0.0, 0.35), 0.24, 0.22, (0, 0, 90), common["glass_warm"], common["wood_dark"])
    add_sphere(root, "DomeGlow", (0.0, 0.0, 0.88), (0.24, 0.24, 0.22), common["glass_warm"], sub=2)
    add_box(root, "Step", (0, -0.64, 0.04), (0.40, 0.20, 0.08), common["step"], bevel=0.025)

    root.rotation_euler = Euler((0, 0, math.radians(-30)), "XYZ")
    return {common["glass_warm"]: common["glow_only"], glass_dome: common["glow_soft"]}


def build_shop_temple(scene, root, common):
    # Was Bell_Tower, whose projected aspect measured 0.62 (2.94 wide vs 4.76 tall) -- the
    # narrowest of all 27 candidate models, which is why its sprite had to be shrunk to
    # 97px wide to fit a 150px height. church_blue measures 0.94 and carries a proper
    # nave + spire silhouette, so it holds the same "landmark" role at a usable aspect.
    h, ms = import_gltf_pack("kaykit/medieval-hexagon-pack-1.0.1/Assets/gltf/buildings/blue/building_church_blue.gltf",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -32), scale=(0.95, 0.95, 1.00))
    # The source art is cold blue; retint to the warm palette the other nine share so the
    # landmark reads as "special" through silhouette rather than a clashing hue.
    # Swap the atlas BEFORE upgrading: upgrade_cc0_textured_mat rebuilds the shader graph
    # around the current image node, so replacing it afterwards gets overwritten.
    retint_kaykit_atlas(ms, os.path.join(CC0_DIR,
        "kaykit/medieval-hexagon-pack-1.0.1/Assets/gltf/buildings/yellow/hexagons_medieval.png"))
    upgrade_kaykit_meshes(ms, sat=1.10, val=1.04, ph_pack="clay_plaster")
    _, (px, py, zmax) = mesh_bounds_and_peak(ms)
    add_box(root, "Base", (0, 0, 0.04), (1.16, 1.16, 0.08), common["plinth"], bevel=0.03, rot_deg=(0, 0, -32))
    roof_m = make_tactile_mat("TRoof", (206, 128, 46), roughness=0.38, sss=0.14, coat=0.16, ph_pack="clay_roof_tiles")
    spire_m = make_tactile_mat("TSpireGlow", (255, 222, 128), roughness=0.22, emit_rgb=(255, 212, 112), emit_str=1.6)
    add_cat_ears(root, px, py, zmax - 0.14, spread=0.18, ear_sc=0.80, outer_mat=roof_m, inner_mat=common["ear_pink"], rot_z_deg=-32)
    add_sphere(root, "StarOrb", (px, py, zmax + 0.08), (0.095, 0.095, 0.095), spire_m, sub=2)
    add_box(root, "Step", (-0.28, -0.50, 0.04), (0.38, 0.20, 0.08), common["step"], bevel=0.025, rot_deg=(0, 0, -32))
    # Only windows + spire lantern orb glow (NOT gold bell/trim!)
    return {common["glass_warm"]: common["glow_only"], spire_m: common["glow_only"]}


def build_shop_special(scene, root, common):
    # Was building_market_yellow: a flat stall with a projected aspect of 2.24, which
    # forced its sprite down to 88px tall while its neighbours sat at 150. Swapped to
    # tavern_yellow (aspect 1.27, measured from the source mesh) so it reads as a real
    # two-storey building instead of a ground-level booth.
    h, ms = import_gltf_pack("kaykit/medieval-hexagon-pack-1.0.1/Assets/gltf/buildings/yellow/building_tavern_yellow.gltf",
                             parent=root, loc=(0, 0, 0.04), rot_deg=(0, 0, -32), scale=(0.92, 0.92, 0.96))
    upgrade_kaykit_meshes(ms, sat=1.24, val=1.02, ph_pack="clay_plaster")
    _, (px, py, zmax) = mesh_bounds_and_peak(ms)
    roof_m = make_tactile_mat("BakRoof", (236, 102, 118), roughness=0.42, sss=0.20, ph_pack="clay_roof_tiles")
    add_cat_ears(root, px, py, zmax - 0.12, spread=0.19, ear_sc=0.78, outer_mat=roof_m, inner_mat=common["ear_pink"], rot_z_deg=-32)
    # Bakery warm showcase window + proper capped hanging lantern under awning!
    add_framed_window(root, "BakeWin", (-0.18, -0.34, 0.36), 0.24, 0.18, (0, 0, -32), common["glass_warm"], common["wood_dark"])
    add_cyl(root, "LanCap", (0.14, -0.38, 0.54), 0.08, 0.03, 0.06, common["wood_dark"], segs=12, bevel=0.01)
    add_sphere(root, "StallLantern", (0.14, -0.38, 0.47), (0.065, 0.065, 0.075), common["glass_warm"], sub=2)
    return True


SPECS = [
    # cam_ortho must stay IDENTICAL across every building: it is the orthographic
    # frustum height, i.e. the camera's zoom. The old table ranged 2.05..2.85 (a 39%
    # spread), so each building was rendered at a different scale and the resulting
    # sprites had a 2.33x effective-area spread on screen. Keep one value and let
    # postprocess_buildings.py normalise the final pixel height instead.
    ("plot_empty", build_plot_empty_day, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.66)),
    ("plot_empty_snow", build_plot_empty_snow, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.66)),
    ("plot_scaffold", build_plot_scaffold, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.78)),
    ("house_1", build_house_1, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.72)),
    ("house_2", build_house_2, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.76)),
    ("house_3", build_house_3, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.86)),
    ("house_4", build_house_4, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.58)),
    ("house_5", build_house_5, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.98)),
    ("house_6", build_house_6, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.86)),
    ("shop_workshop", build_shop_workshop, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.72)),
    ("shop_garden", build_shop_garden, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.68)),
    ("shop_temple", build_shop_temple, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 1.04)),
    ("shop_special", build_shop_special, 2.45, (0.0, -4.8, 2.85), (0.0, 0.0, 0.56)),
]


if __name__ == "__main__":
    extra = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = [a for a in extra if not a.startswith("-")]
    for nm, fn, ortho_s, cloc, ctgt in SPECS:
        if only and nm not in only:
            continue
        render_building(nm, fn, cam_ortho=ortho_s, cam_loc=cloc, cam_tgt=ctgt)
