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
from clay_craft_kit import (
    make_clay_palette, make_roof_tile_triad,
    add_cobble_plinth, add_timber_box, add_scalloped_gable_roof,
    add_recessed_window, add_arched_door, add_clay_box, add_clay_cyl,
    add_clay_sphere, add_cat_ears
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
    setup_cycles(scene, res_x=768, res_y=768, samples=64, transparent=True, exposure=-0.14)
    setup_diorama_studio_lighting(scene, target=cam_tgt, scale=1.25, mode="day")

    root = bpy.data.objects.new("HouseRoot", None)
    scene.collection.objects.link(root)

    common = build_common_mats()
    glow_spec = build_fn(scene, root, common)
    if isinstance(glow_spec, tuple):
        glow_spec, extra_cam_tgt = glow_spec
    else:
        extra_cam_tgt = None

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
    """House 3: 珊瑚砖红鱼鳞瓦乡间猫屋 (1:1 high-craft clay diorama matching house_1/2 benchmark)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("H3Tile", (196, 76, 56))

    # Align orientation to AI Style Bible: front arched door on +X (bottom-right), flower window on -Y (bottom-left)
    add_cobble_plinth(root, 1.38, 1.18, pal, h=0.11, door_face="+x", door_offset=-0.04, seed=31)
    add_timber_box(root, "H3L1", 1.12, 0.94, 0.62, 0.11, pal["wall_butter"], pal["wood_caramel"], post_r=0.052, braces=True)
    # Cozy timber upper overhang bay + scalloped clay roof
    add_timber_box(root, "H3L2", 1.16, 0.98, 0.34, 0.73, pal["wall_butter"], pal["wood_caramel"], post_r=0.048, braces=False)
    add_scalloped_gable_roof(
        root, 1.16, 0.98, z_eave=1.07, ridge_h=0.64,
        tile_mats=tiles, wood_mat=pal["wood_caramel"], wall_mat=pal["wall_butter"], pal=pal,
        ridge_axis="x", overhang=0.15, add_dormer=True, dormer_cat_ears=True, add_ridge_ears=True, seed=33
    )

    # Cozy stone chimney on back-left ridge
    add_clay_box(root, "H3Chim", (-0.32, 0.24, 1.62), (0.18, 0.18, 0.42), pal["stones"][1], bevel=0.024, segs=2)
    add_clay_box(root, "H3ChimCap", (-0.32, 0.24, 1.84), (0.24, 0.24, 0.06), pal["stones"][0], bevel=0.018, segs=2)

    # Front arched door (+X face)
    add_arched_door(root, "H3Door", (0.56, -0.04, 0.11), 0.30, 0.48, rot_z_deg=90.0, pal=pal)
    # Warm glowing windows: 1st & 2nd floor on -Y (bottom-left), plus gable attic window on +X
    add_recessed_window(root, "H3WinL1", (-0.12, -0.47, 0.42), 0.30, 0.26, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=True, seed=35)
    add_recessed_window(root, "H3WinL2", (0.26, -0.49, 0.90), 0.22, 0.18, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)
    add_recessed_window(root, "H3WinGable", (0.58, 0.0, 1.24), 0.18, 0.18, 90.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)

    # Cute miniature wooden bench beside the door step
    add_clay_box(root, "H3Bench", (0.62, 0.32, 0.20), (0.14, 0.26, 0.04), pal["wood_warm"], bevel=0.012, segs=2)
    for by in (0.22, 0.42):
        add_clay_box(root, f"H3BLeg_{by}", (0.62, by, 0.14), (0.11, 0.04, 0.08), pal["wood_dark"], bevel=0.008, segs=2)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


def build_house_4(scene, root, common):
    """House 4: 鼠尾草绿鱼鳞瓦花园猫别墅 (sage-green clay tiles, side conservatory & floral trellis)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("H4Tile", (82, 162, 108))

    add_cobble_plinth(root, 1.48, 1.24, pal, h=0.11, door_face="+x", door_offset=-0.06, seed=41)
    add_timber_box(root, "H4Main", 1.16, 0.96, 0.68, 0.11, pal["wall_cream"], pal["wood_caramel"], post_r=0.050, braces=True)
    add_scalloped_gable_roof(
        root, 1.16, 0.96, z_eave=0.79, ridge_h=0.62,
        tile_mats=tiles, wood_mat=pal["wood_caramel"], wall_mat=pal["wall_cream"], pal=pal,
        ridge_axis="x", overhang=0.14, add_dormer=True, dormer_cat_ears=True, add_ridge_ears=True, seed=43
    )

    # Cozy side garden sun-porch wing on -Y with floral trellis & climbing blossoms
    add_clay_box(root, "H4PorchBase", (-0.10, -0.60, 0.16), (0.64, 0.26, 0.10), pal["stones"][1], bevel=0.02, segs=2)
    for px in (-0.36, 0.16):
        add_clay_cyl(root, f"H4Post_{px}", (px, -0.68, 0.44), 0.036, 0.036, 0.56, pal["wood_caramel"], segs=12, bevel=0.01)
    add_clay_box(root, "H4PorchRoof", (-0.10, -0.58, 0.72), (0.72, 0.34, 0.06), tiles[0], bevel=0.016, segs=2, rot_deg=(-22, 0, 0))
    for k, (fx, fy, fz) in enumerate([(-0.34, -0.71, 0.34), (-0.32, -0.72, 0.54), (0.14, -0.71, 0.38), (0.16, -0.72, 0.58)]):
        add_clay_sphere(root, f"H4VineL_{k}", (fx, fy, fz), (0.085, 0.065, 0.08), pal["leaf"], sub=2)
        add_clay_sphere(root, f"H4VineF_{k}", (fx, fy - 0.04, fz + 0.02), (0.042, 0.038, 0.038), pal["flw"][k % len(pal["flw"])], sub=2)

    add_arched_door(root, "H4Door", (0.58, -0.06, 0.11), 0.30, 0.48, rot_z_deg=90.0, pal=pal)
    add_recessed_window(root, "H4WinF", (-0.10, -0.48, 0.45), 0.32, 0.28, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=True, seed=45)
    add_recessed_window(root, "H4WinG", (0.58, 0.0, 1.02), 0.18, 0.18, 90.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


def build_house_5(scene, root, common):
    """House 5: 复古柔天蓝鱼鳞瓦风车猫庄园 (sky-blue scalloped roof + timber windmill blades + cozy tower)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("H5Tile", (88, 148, 202))

    add_cobble_plinth(root, 1.48, 1.24, pal, h=0.11, door_face="+x", door_offset=0.0, seed=51)
    add_timber_box(root, "H5Base", 1.14, 0.98, 0.64, 0.11, pal["wall_ivory"], pal["wood_caramel"], post_r=0.052, braces=True)
    # Taller upper mill tower section on left (-X)
    add_timber_box(root, "H5Upper", 0.96, 0.92, 0.48, 0.75, pal["wall_ivory"], pal["wood_caramel"], post_r=0.046, braces=False)
    add_scalloped_gable_roof(
        root, 0.96, 0.92, z_eave=1.23, ridge_h=0.58,
        tile_mats=tiles, wood_mat=pal["wood_caramel"], wall_mat=pal["wall_ivory"], pal=pal,
        ridge_axis="x", overhang=0.14, add_dormer=False, add_ridge_ears=True, seed=53
    )

    # 4-blade timber & cream-canvas windmill wheel mounted cleanly on front-left (-Y) upper wall
    hub_grp = bpy.data.objects.new("H5MillWheel", None)
    scene.collection.objects.link(hub_grp)
    hub_grp.parent = root
    hub_grp.location = Vector((0.0, -0.62, 1.04))
    add_clay_cyl(hub_grp, "MillHub", (0, -0.02, 0), 0.085, 0.070, 0.14, pal["wood_dark"], segs=16, bevel=0.015, rot_deg=(90, 0, 0))
    for k in range(4):
        ang = 32.0 + k * 90.0
        arm = bpy.data.objects.new(f"MillArm_{k}", None)
        scene.collection.objects.link(arm)
        arm.parent = hub_grp
        arm.rotation_euler = Euler((0, math.radians(ang), 0), "XYZ")
        add_clay_box(arm, f"Spar_{k}", (0, -0.04, 0.34), (0.045, 0.036, 0.64), pal["wood_warm"], bevel=0.01, segs=2)
        add_clay_box(arm, f"Sail_{k}", (0.085, -0.035, 0.40), (0.15, 0.018, 0.42), pal["canvas"], bevel=0.008, segs=1)
        add_clay_box(arm, f"SailRim_{k}", (0.155, -0.035, 0.40), (0.026, 0.024, 0.42), pal["wood_caramel"], bevel=0.006, segs=1)

    add_arched_door(root, "H5Door", (0.57, 0.0, 0.11), 0.30, 0.48, rot_z_deg=90.0, pal=pal)
    add_recessed_window(root, "H5Win1", (-0.16, -0.49, 0.42), 0.30, 0.25, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=True, seed=55)
    add_recessed_window(root, "H5WinG", (0.48, 0.0, 1.42), 0.18, 0.18, 90.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


def build_house_6(scene, root, common):
    """House 6: 浆果酒红鱼鳞瓦三层豪华猫旅店 (berry-crimson luxury 3-story inn + balcony + gold finial)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("H6Tile", (184, 64, 88))

    add_cobble_plinth(root, 1.56, 1.32, pal, h=0.12, door_face="+x", door_offset=0.0, seed=61)
    add_timber_box(root, "H6L1", 1.26, 1.04, 0.62, 0.12, pal["wall_ivory"], pal["wood_caramel"], post_r=0.052, braces=True)
    add_timber_box(root, "H6L2", 1.32, 1.10, 0.48, 0.74, pal["wall_ivory"], pal["wood_caramel"], post_r=0.048, braces=False)
    add_scalloped_gable_roof(
        root, 1.32, 1.10, z_eave=1.22, ridge_h=0.66,
        tile_mats=tiles, wood_mat=pal["wood_caramel"], wall_mat=pal["wall_ivory"], pal=pal,
        ridge_axis="x", overhang=0.15, add_dormer=True, dormer_cat_ears=True, add_ridge_ears=True, seed=63
    )

    # Gold finial orb on front ridge peak
    add_clay_sphere(root, "H6Finial", (0.62, 0.0, 1.98), (0.075, 0.075, 0.075), pal["gold"], sub=2)

    # Cozy 2nd-floor timber balcony on -Y face
    add_clay_box(root, "H6BalcFloor", (0.14, -0.64, 0.74), (0.58, 0.22, 0.055), pal["wood_warm"], bevel=0.012, segs=2)
    add_clay_box(root, "H6BalcRail", (0.14, -0.73, 0.89), (0.58, 0.04, 0.04), pal["wood_caramel"], bevel=0.01, segs=2)
    for rx in (-0.12, 0.01, 0.14, 0.27, 0.40):
        add_clay_cyl(root, f"H6Post_{rx}", (rx, -0.73, 0.82), 0.018, 0.018, 0.14, pal["wood_caramel"], segs=10, bevel=0.004)

    add_arched_door(root, "H6Door", (0.63, 0.0, 0.12), 0.32, 0.50, rot_z_deg=90.0, pal=pal)
    add_recessed_window(root, "H6Win1L", (-0.28, -0.52, 0.43), 0.28, 0.25, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=True, seed=65)
    add_recessed_window(root, "H6Win1R", (0.28, -0.52, 0.43), 0.24, 0.24, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)
    add_recessed_window(root, "H6Win2R", (0.22, -0.55, 0.98), 0.26, 0.24, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)
    add_recessed_window(root, "H6WinG", (0.66, 0.0, 1.40), 0.20, 0.20, 90.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


def build_shop_workshop(scene, root, common):
    """Workshop: 暖焦糖瓦木工坊 (scalloped caramel-orange roof + open timber lean-to + stacked wood logs)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("WSTile", (214, 108, 52))

    add_cobble_plinth(root, 1.48, 1.26, pal, h=0.11, door_face="+x", door_offset=-0.04, seed=71)
    add_timber_box(root, "WSBody", 1.04, 0.94, 0.68, 0.11, pal["wall_butter"], pal["wood_warm"], post_r=0.052, braces=True)
    add_scalloped_gable_roof(
        root, 1.04, 0.94, z_eave=0.79, ridge_h=0.58,
        tile_mats=tiles, wood_mat=pal["wood_warm"], wall_mat=pal["wall_butter"], pal=pal,
        ridge_axis="x", overhang=0.14, add_dormer=False, add_ridge_ears=True, seed=73
    )
    # Stone furnace chimney
    add_clay_box(root, "WSChim", (-0.28, 0.24, 1.30), (0.20, 0.20, 0.44), pal["stones"][2], bevel=0.024, segs=2)
    # Side open timber shed + stacked clay wood logs on -Y
    for lx in (-0.42, 0.30):
        add_clay_cyl(root, f"WSPost_{lx}", (lx, -0.68, 0.36), 0.038, 0.038, 0.50, pal["wood_dark"], segs=12, bevel=0.01)
    add_clay_box(root, "WSShedRoof", (-0.06, -0.58, 0.62), (0.88, 0.36, 0.055), tiles[1], bevel=0.015, segs=2, rot_deg=(-20, 0, 0))
    for row, (lz, cnt) in enumerate([(0.16, 3), (0.24, 2)]):
        for k in range(cnt):
            lx = -0.20 + (k + row * 0.5) * 0.11
            add_clay_cyl(root, f"Log_{row}_{k}", (lx, -0.58, lz), 0.046, 0.046, 0.28, pal["wood_dark"], segs=12, bevel=0.008, rot_deg=(0, 90, 0))

    add_arched_door(root, "WSDoor", (0.52, -0.04, 0.11), 0.30, 0.48, rot_z_deg=90.0, pal=pal)
    add_recessed_window(root, "WSWin", (-0.12, -0.47, 0.48), 0.28, 0.24, 0.0, pal["wood_warm"], pal["glass_warm"], pal=pal, flower_box=False)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


def build_shop_garden(scene, root, common):
    """Garden Shop: 鼠尾草绿雕花凉亭花房 (octagonal clay gazebo + lush floral planters + hanging lantern)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("GDTile", (76, 166, 108))

    add_cobble_plinth(root, 1.44, 1.38, pal, h=0.11, door_face="+x", door_offset=0.0, seed=81)
    # 6 octagonal stone & timber pillars supporting a sculpted pitched pavilion roof
    for k in range(6):
        ang = math.radians(k * 60.0 + 30.0)
        px, py = math.cos(ang) * 0.48, math.sin(ang) * 0.44
        add_clay_box(root, f"GDPlinth_{k}", (px, py, 0.20), (0.14, 0.14, 0.18), pal["step_stone"], bevel=0.022, segs=2)
        add_clay_cyl(root, f"GDPillar_{k}", (px, py, 0.56), 0.052, 0.048, 0.56, pal["wood_caramel"], segs=14, bevel=0.012)
    # Low cream balustrade rail
    for k in range(5):
        ang0 = math.radians((k + 0.5) * 60.0 + 30.0)
        if abs(math.cos(ang0)) > 0.7 and math.sin(ang0) < 0.2:
            continue
        rx, ry = math.cos(ang0) * 0.45, math.sin(ang0) * 0.41
        add_clay_box(root, f"GDRail_{k}", (rx, ry, 0.26), (0.38, 0.08, 0.12), pal["wall_cream"], bevel=0.016, segs=2, rot_deg=(0, 0, math.degrees(ang0) + 90.0))

    # Tiered octagonal clay pavilion roof with timber ribs + cat ears
    add_clay_cyl(root, "GDRoofLow", (0, 0, 0.96), 0.72, 0.34, 0.30, tiles[0], segs=8, bevel=0.025)
    add_clay_cyl(root, "GDRoofTop", (0, 0, 1.18), 0.40, 0.06, 0.24, tiles[1], segs=8, bevel=0.022)
    for k in range(8):
        ang = math.radians(k * 45.0 + 22.5)
        add_clay_box(root, f"GDRib_{k}", (math.cos(ang) * 0.44, math.sin(ang) * 0.44, 1.02),
                     (0.042, 0.56, 0.042), pal["wood_caramel"], bevel=0.01, segs=2, rot_deg=(28, 0, math.degrees(ang) + 90.0))
    add_cat_ears(root, 0.0, 0.0, 1.24, spread=0.16, ear_sc=0.68, outer_mat=tiles[0], inner_mat=pal["ear_pink"], rot_z_deg=0.0)

    # Central warm glowing lantern + lush clay flower clusters
    add_clay_sphere(root, "GDLantern", (0, 0, 0.66), (0.13, 0.13, 0.15), pal["glass_warm"], sub=3)
    for k in range(8):
        ang = math.radians(k * 45.0)
        fx, fy = math.cos(ang) * 0.56, math.sin(ang) * 0.52
        add_clay_sphere(root, f"GDLeaf_{k}", (fx, fy, 0.19), (0.12, 0.11, 0.09), pal["leaf"], sub=2)
        add_clay_sphere(root, f"GDFlwA_{k}", (fx + 0.03, fy - 0.03, 0.26), (0.045, 0.042, 0.038), pal["flw"][k % len(pal["flw"])], sub=2)
        add_clay_sphere(root, f"GDFlwB_{k}", (fx - 0.04, fy + 0.02, 0.25), (0.040, 0.038, 0.035), pal["flw"][(k + 1) % len(pal["flw"])], sub=2)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


def build_shop_temple(scene, root, common):
    """Temple: 暖琥珀金双层猫神殿 (broad stone sanctum + golden-amber scalloped roof + giant gold cat bell)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("TPTile", (226, 152, 54))

    add_cobble_plinth(root, 1.40, 1.22, pal, h=0.13, door_face="+x", door_offset=0.0, seed=91)
    add_timber_box(root, "TPL1", 1.14, 1.00, 0.58, 0.14, pal["wall_ivory"], pal["wood_caramel"], post_r=0.054, braces=False)
    # Lower eaves skirt
    add_clay_box(root, "TPEave", (0, 0, 0.74), (1.38, 1.24, 0.08), tiles[2], bevel=0.022, segs=3)
    # Upper sanctuary tier + scalloped amber-gold gable roof
    add_timber_box(root, "TPL2", 0.90, 0.80, 0.36, 0.78, pal["wall_ivory"], pal["wood_caramel"], post_r=0.046, braces=False)
    add_scalloped_gable_roof(
        root, 0.90, 0.80, z_eave=1.14, ridge_h=0.56,
        tile_mats=tiles, wood_mat=pal["wood_caramel"], wall_mat=pal["wall_ivory"], pal=pal,
        ridge_axis="x", overhang=0.16, add_dormer=False, add_ridge_ears=True, seed=93
    )

    # Golden wishing bell & glowing sanctum windows
    add_clay_sphere(root, "TPBell", (0.50, 0.0, 1.28), (0.095, 0.095, 0.11), pal["gold"], sub=3)
    add_clay_sphere(root, "TPOrb", (0.42, 0.0, 1.80), (0.08, 0.08, 0.08), pal["glass_warm"], sub=2)
    add_arched_door(root, "TPDoor", (0.57, 0.0, 0.14), 0.32, 0.46, rot_z_deg=90.0, pal=pal)
    add_recessed_window(root, "TPWin1", (-0.16, -0.50, 0.44), 0.28, 0.26, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=True, seed=95)
    add_recessed_window(root, "TPWin2", (0.0, -0.40, 0.96), 0.24, 0.20, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


def build_shop_special(scene, root, common):
    """Special Shop: 粉白条纹棚顶喵喵烘焙屋 (rose-berry roof + striped pastel awning + warm showcase)."""
    pal = make_clay_palette()
    tiles = make_roof_tile_triad("SPTile", (222, 98, 126))
    pink_aw = make_tactile_mat("SPPinkAw", (244, 136, 162), roughness=0.50, sss=0.18, ao_dark=0.62)

    add_cobble_plinth(root, 1.48, 1.24, pal, h=0.11, door_face="+x", door_offset=-0.06, seed=101)
    add_timber_box(root, "SPBody", 1.16, 0.96, 0.66, 0.11, pal["wall_ivory"], pal["wood_caramel"], post_r=0.052, braces=True)
    add_scalloped_gable_roof(
        root, 1.16, 0.96, z_eave=0.77, ridge_h=0.62,
        tile_mats=tiles, wood_mat=pal["wood_caramel"], wall_mat=pal["wall_ivory"], pal=pal,
        ridge_axis="x", overhang=0.15, add_dormer=True, dormer_cat_ears=True, add_ridge_ears=True, seed=103
    )

    # 3D alternating pink & cream striped bakery awning over the front showcase window (-Y)
    for k in range(7):
        ax = -0.34 + k * 0.105
        mat_aw = pink_aw if (k % 2 == 0) else pal["canvas"]
        add_clay_box(root, f"SPAw_{k}", (ax, -0.58, 0.64), (0.105, 0.26, 0.05), mat_aw, bevel=0.012, segs=2, rot_deg=(-22, 0, 0))

    add_arched_door(root, "SPDoor", (0.58, -0.06, 0.11), 0.30, 0.48, rot_z_deg=90.0, pal=pal)
    add_recessed_window(root, "SPWinCase", (-0.03, -0.48, 0.38), 0.46, 0.28, 0.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=True, seed=105)
    add_recessed_window(root, "SPWinG", (0.58, 0.0, 1.02), 0.18, 0.18, 90.0, pal["wood_caramel"], pal["glass_warm"], pal=pal, flower_box=False)
    # Hanging porch lantern by door
    add_clay_sphere(root, "SPLantern", (0.68, 0.24, 0.54), (0.068, 0.068, 0.082), pal["glass_warm"], sub=2)

    root.rotation_euler = Euler((0, 0, math.radians(-36.0)), "XYZ")
    return {pal["glass_warm"]: common["glow_only"]}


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
    include_h12 = "--include-h12" in extra
    for nm, fn, ortho_s, cloc, ctgt in SPECS:
        if only and nm not in only:
            continue
        if not only and not include_h12 and nm in ("house_1", "house_2"):
            continue
        render_building(nm, fn, cam_ortho=ortho_s, cam_loc=cloc, cam_tgt=ctgt)
