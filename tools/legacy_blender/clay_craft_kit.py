"""
High-craft procedural clay & painted-wood diorama modeling kit for Meowburg.
Engineered to match the commercial Party Animals / Animal Crossing tactile aesthetic
of our AI Style Bible anchors (house_1.png / house_2.png) with 100% local Blender Cycles:
- Real 3D staggered scalloped clay roof tiles with subtle tilt & 3-tone variation
- Hand-sculpted rounded cobblestone plinths & stone front steps
- Thick beveled caramel timber framing over warm clay-plaster walls
- Recessed glowing warm-amber mullioned windows with miniature clay flower boxes
- Arched timber plank doors with iron ring handles
- Lush multi-puff plush clay trees (oak / pine / fruit / flowering bush) with sunlit gradient
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Euler, Matrix

from pbr_clay_core import make_tactile_mat, srgb_to_linear, smooth_bevel


# ---------------------------------------------------------------------------
# Low-level clean bmesh primitives
# ---------------------------------------------------------------------------

def _link_obj(parent, name, mesh, mat, loc=(0, 0, 0), rot_deg=(0, 0, 0), scale=(1, 1, 1)):
    for p in mesh.polygons:
        p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    if parent is not None:
        obj.parent = parent
    obj.location = Vector(loc)
    obj.rotation_euler = Euler(tuple(math.radians(a) for a in rot_deg), "XYZ")
    obj.scale = Vector(scale)
    if mat is not None:
        obj.data.materials.append(mat)
    return obj


def add_clay_box(parent, name, loc, size, mat, bevel=0.020, segs=3, rot_deg=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x *= size[0]
        v.co.y *= size[1]
        v.co.z *= size[2]
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = _link_obj(parent, name, mesh, mat, loc=loc, rot_deg=rot_deg)
    if bevel > 0.0:
        smooth_bevel(obj, bevel_w=bevel, bevel_segs=segs)
    return obj


def add_clay_sphere(parent, name, loc, scale, mat, sub=3, rot_deg=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    return _link_obj(parent, name, mesh, mat, loc=loc, rot_deg=rot_deg, scale=scale)


def add_clay_cyl(parent, name, loc, r1, r2, h, mat, segs=24, bevel=0.015, rot_deg=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r1, radius2=r2, depth=h)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = _link_obj(parent, name, mesh, mat, loc=loc, rot_deg=rot_deg)
    if bevel > 0.0:
        smooth_bevel(obj, bevel_w=bevel, bevel_segs=2)
    return obj


def add_clay_torus(parent, name, loc, major_r, minor_r, mat, rot_deg=(0, 0, 0), segs_maj=28, segs_min=12):
    bpy.ops.mesh.primitive_torus_add(
        major_segments=segs_maj, minor_segments=segs_min,
        major_radius=major_r, minor_radius=minor_r,
        location=loc, rotation=tuple(math.radians(a) for a in rot_deg)
    )
    obj = bpy.context.active_object
    obj.name = name
    for p in obj.data.polygons:
        p.use_smooth = True
    obj.data.materials.append(mat)
    if parent is not None:
        obj.parent = parent
    return obj


# ---------------------------------------------------------------------------
# Palette & shared craft material builders
# ---------------------------------------------------------------------------

def make_clay_palette():
    """Shared Style-Bible material dictionary matching house_1.png / house_2.png."""
    return {
        "wall_cream": make_tactile_mat("CC_WallCream", (246, 232, 204), roughness=0.56, sss=0.14,
                                      ph_pack="clay_plaster", tex_scale=2.2, tex_tint_mix=0.16, normal_str=0.22, ao_dark=0.56),
        "wall_butter": make_tactile_mat("CC_WallButter", (250, 236, 196), roughness=0.56, sss=0.14,
                                       ph_pack="clay_plaster", tex_scale=2.2, tex_tint_mix=0.16, normal_str=0.22, ao_dark=0.56),
        "wall_ivory": make_tactile_mat("CC_WallIvory", (250, 242, 224), roughness=0.54, sss=0.14,
                                      ph_pack="clay_plaster", tex_scale=2.2, tex_tint_mix=0.14, normal_str=0.20, ao_dark=0.58),
        "wood_caramel": make_tactile_mat("CC_WoodCaramel", (204, 134, 68), roughness=0.48, sss=0.10,
                                        ph_pack="brown_planks_04", tex_scale=2.4, tex_tint_mix=0.18, normal_str=0.22, ao_dark=0.56),
        "wood_warm": make_tactile_mat("CC_WoodWarm", (184, 114, 58), roughness=0.50, sss=0.10,
                                     ph_pack="brown_planks_04", tex_scale=2.4, tex_tint_mix=0.20, normal_str=0.24, ao_dark=0.56),
        "wood_dark": make_tactile_mat("CC_WoodDark", (134, 80, 44), roughness=0.52, sss=0.08,
                                     ph_pack="brown_planks_04", tex_scale=2.4, tex_tint_mix=0.20, normal_str=0.22, ao_dark=0.54),
        "mortar": make_tactile_mat("CC_Mortar", (166, 152, 136), roughness=0.72, sss=0.04,
                                   ph_pack="clay_plaster", tex_scale=2.8, tex_tint_mix=0.18, normal_str=0.22, ao_dark=0.52),
        "stones": [
            make_tactile_mat("CC_Cobble0", (174, 168, 160), roughness=0.62, sss=0.05, ph_pack="clay_plaster", normal_str=0.18, ao_dark=0.54),
            make_tactile_mat("CC_Cobble1", (192, 180, 162), roughness=0.60, sss=0.06, ph_pack="clay_plaster", normal_str=0.18, ao_dark=0.56),
            make_tactile_mat("CC_Cobble2", (158, 156, 154), roughness=0.64, sss=0.05, ph_pack="clay_plaster", normal_str=0.18, ao_dark=0.52),
            make_tactile_mat("CC_Cobble3", (202, 186, 164), roughness=0.58, sss=0.06, ph_pack="clay_plaster", normal_str=0.18, ao_dark=0.58),
        ],
        "step_stone": make_tactile_mat("CC_Step", (214, 198, 174), roughness=0.58, sss=0.08,
                                       ph_pack="clay_plaster", tex_scale=2.0, normal_str=0.20, ao_dark=0.58),
        "glass_warm": make_tactile_mat("CC_GlassWarm", (255, 214, 112), roughness=0.22, sss=0.25,
                                       emit_rgb=(255, 196, 86), emit_str=2.7),
        "ear_pink": make_tactile_mat("CC_EarPink", (248, 172, 172), roughness=0.48, sss=0.26, ao_dark=0.68),
        "iron": make_tactile_mat("CC_Iron", (76, 68, 72), roughness=0.40, metallic=0.45, ao_dark=0.54),
        "gold": make_tactile_mat("CC_Gold", (246, 198, 76), roughness=0.24, metallic=0.68, coat=0.20, ao_dark=0.62),
        "leaf": make_tactile_mat("CC_Leaf", (88, 166, 74), roughness=0.62, sss=0.26, spec=0.12, sheen=0.28, ao_dark=0.60),
        "flw": [
            make_tactile_mat("CC_FlwP", (246, 128, 152), roughness=0.44, sss=0.24),
            make_tactile_mat("CC_FlwY", (250, 212, 86), roughness=0.44, sss=0.24),
            make_tactile_mat("CC_FlwC", (252, 240, 214), roughness=0.46, sss=0.24),
            make_tactile_mat("CC_FlwR", (232, 92, 82), roughness=0.44, sss=0.24),
        ],
        "soil": make_tactile_mat("CC_Soil", (108, 74, 48), roughness=0.82, ao_dark=0.52),
        "canvas": make_tactile_mat("CC_Canvas", (250, 242, 224), roughness=0.68, sss=0.18, sheen=0.45, ao_dark=0.66),
    }


def make_roof_tile_triad(prefix: str, base_rgb):
    """Create 3 subtly varied matte clay roof tile materials for organic shingle richness."""
    r, g, b = base_rgb
    variants = [
        (r, g, b),
        (min(255, int(r * 1.07)), min(255, int(g * 1.06)), min(255, int(b * 1.05))),
        (max(0, int(r * 0.91)), max(0, int(g * 0.90)), max(0, int(b * 0.90))),
    ]
    return [
        make_tactile_mat(f"{prefix}_T{i}", col, roughness=0.44, sss=0.16, spec=0.26, coat=0.08,
                         ph_pack="clay_roof_tiles", tex_scale=2.4, tex_tint_mix=0.12, normal_str=0.22, ao_dark=0.54)
        for i, col in enumerate(variants)
    ]


# ---------------------------------------------------------------------------
# Architectural components
# ---------------------------------------------------------------------------

def add_cobble_plinth(parent, w: float, d: float, pal: dict, h: float = 0.11,
                      door_face: str = "+x", door_offset: float = 0.0, seed: int = 11):
    """Build a rounded mortar plinth wrapped in hand-sculpted cobblestone rings + front stone step."""
    rng = random.Random(seed)
    add_clay_box(parent, "PlinthCore", (0, 0, h * 0.5), (w, d, h), pal["mortar"], bevel=0.032, segs=3)

    # Cobblestone ring wrapping the base perimeter (2 staggered courses on outer rim)
    stone_mats = pal["stones"]
    half_x, half_y = w * 0.5, d * 0.5
    perim = 2.0 * (w + d)
    n_stones = max(28, int(round(perim / 0.15)))
    for layer, (inset, z_lvl, z_sc) in enumerate([(0.02, h * 0.42, 0.058), (-0.06, h * 0.78, 0.052)]):
        count = n_stones if layer == 0 else max(20, n_stones - 6)
        for i in range(count):
            t = (i + (0.5 if layer else 0.0)) / float(count) * perim
            if t < w:
                sx, sy, ang = -half_x + t, -half_y + inset, 0.0
            elif t < w + d:
                sx, sy, ang = half_x - inset, -half_y + (t - w), 90.0
            elif t < 2 * w + d:
                sx, sy, ang = half_x - (t - w - d), half_y - inset, 0.0
            else:
                sx, sy, ang = -half_x + inset, half_y - (t - 2 * w - d), 90.0

            rx = rng.uniform(0.080, 0.105)
            ry = rng.uniform(0.062, 0.082)
            rz = z_sc * rng.uniform(0.88, 1.12)
            add_clay_sphere(
                parent, f"Cbl_{layer}_{i}",
                (sx + rng.uniform(-0.012, 0.012), sy + rng.uniform(-0.012, 0.012), z_lvl + rng.uniform(-0.008, 0.008)),
                (rx, ry, rz),
                rng.choice(stone_mats), sub=2,
                rot_deg=(rng.uniform(-4, 4), rng.uniform(-4, 4), ang + rng.uniform(-8, 8))
            )

    # Rounded front stone step
    if door_face == "+x":
        st_loc = (half_x + 0.06, door_offset, h * 0.65)
        st_sz = (0.24, 0.36, h * 0.92)
    elif door_face == "-y":
        st_loc = (door_offset, -half_y - 0.06, h * 0.65)
        st_sz = (0.36, 0.24, h * 0.92)
    else:
        st_loc = (-half_x - 0.06, door_offset, h * 0.65)
        st_sz = (0.24, 0.36, h * 0.92)
    add_clay_box(parent, "FrontStep", st_loc, st_sz, pal["step_stone"], bevel=0.032, segs=3)


def add_timber_box(parent, name: str, w: float, d: float, h: float, z0: float,
                   wall_mat, wood_mat, post_r: float = 0.056, braces: bool = True):
    """Build plaster wall block with thick beveled corner posts, top/bottom beams, and diagonal braces."""
    zc = z0 + h * 0.5
    add_clay_box(parent, f"{name}_Wall", (0, 0, zc), (w, d, h), wall_mat, bevel=0.016, segs=2)

    hx, hy = w * 0.5, d * 0.5
    # 4 corner posts
    for sx in (-1, 1):
        for sy in (-1, 1):
            add_clay_box(parent, f"{name}_P_{sx}_{sy}", (sx * hx, sy * hy, zc),
                         (post_r * 1.9, post_r * 1.9, h + 0.02), wood_mat, bevel=0.020, segs=3)
    # Horizontal sill & eave beams on all 4 sides
    for bz in (z0 + post_r * 0.7, z0 + h - post_r * 0.7):
        for sy in (-1, 1):
            add_clay_box(parent, f"{name}_HBx_{sy}_{bz:.2f}", (0, sy * hy, bz),
                         (w + post_r * 1.6, post_r * 1.45, post_r * 1.45), wood_mat, bevel=0.018, segs=3)
        for sx in (-1, 1):
            add_clay_box(parent, f"{name}_HBy_{sx}_{bz:.2f}", (sx * hx, 0, bz),
                         (post_r * 1.45, d + post_r * 1.6, post_r * 1.45), wood_mat, bevel=0.018, segs=3)

    # Subtle timber diagonal braces anchored cleanly to the corner posts on -Y wall
    if braces:
        diag_len = math.hypot(w * 0.24, h * 0.68)
        for sx, rot_y in [(-1, -28.0), (1, 28.0)]:
            add_clay_box(parent, f"{name}_BrY_{sx}", (sx * w * 0.36, -hy, zc),
                         (post_r * 0.95, post_r * 0.95, diag_len), wood_mat, bevel=0.012, segs=2, rot_deg=(0, rot_y, 0))


def _make_scalloped_tile_mesh(name: str, tw: float, tl: float, th: float):
    """Create a plump rounded-tongue clay shingle tile mesh with smooth bevel."""
    bm = bmesh.new()
    # Build rounded tongue shape in XY (tile points toward -Y down the slope)
    n_arc = 7
    pts_top = []
    pts_bot = []
    # Back straight edge
    pts_2d = [(-tw * 0.5, tl * 0.45), (tw * 0.5, tl * 0.45)]
    # Curved rounded front lip
    for i in range(n_arc + 1):
        ang = -math.pi * (i / float(n_arc))
        px = math.cos(ang) * (tw * 0.5)
        py = -tl * 0.15 + math.sin(ang) * (tl * 0.40)
        pts_2d.append((px, py))

    for px, py in pts_2d:
        # Subtle pillow arch across tile width
        arch = th * 0.25 * (1.0 - (px / max(1e-4, tw * 0.5)) ** 2)
        pts_bot.append(bm.verts.new((px, py, -th * 0.45)))
        pts_top.append(bm.verts.new((px, py, th * 0.55 + arch)))

    bm.faces.new(pts_top)
    bm.faces.new(list(reversed(pts_bot)))
    m = len(pts_2d)
    for i in range(m):
        ni = (i + 1) % m
        bm.faces.new((pts_bot[i], pts_bot[ni], pts_top[ni], pts_top[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for p in mesh.polygons:
        p.use_smooth = True
    return mesh


def add_cat_ears(parent, cx: float, cy: float, cz: float, spread: float, ear_sc: float,
                 outer_mat, inner_mat, rot_z_deg: float = 0.0):
    grp = bpy.data.objects.new("CatEars", None)
    bpy.context.scene.collection.objects.link(grp)
    grp.parent = parent
    grp.location = Vector((cx, cy, cz))
    grp.rotation_euler = Euler((0, 0, math.radians(rot_z_deg)), "XYZ")
    for sx in (-1, 1):
        add_clay_cyl(grp, f"EarOut_{sx}", (sx * spread, 0.0, 0.11 * ear_sc),
                     0.135 * ear_sc, 0.028 * ear_sc, 0.24 * ear_sc,
                     outer_mat, segs=18, bevel=0.018, rot_deg=(0, -15 * sx, 0))
        add_clay_sphere(grp, f"EarIn_{sx}", (sx * (spread + 0.01), -0.048 * ear_sc, 0.10 * ear_sc),
                        (0.068 * ear_sc, 0.036 * ear_sc, 0.105 * ear_sc), inner_mat, sub=2,
                        rot_deg=(0, -15 * sx, 0))
    return grp


def add_scalloped_gable_roof(parent, w: float, d: float, z_eave: float, ridge_h: float,
                             tile_mats: list, wood_mat, wall_mat, pal: dict,
                             ridge_axis: str = "x", overhang: float = 0.14,
                             add_dormer: bool = True, dormer_cat_ears: bool = True,
                             add_ridge_ears: bool = True, seed: int = 33):
    """
    Build a high-craft gable roof with:
    - Solid gable prism core & triangular end walls (plaster + timber bargeboards)
    - Staggered overlapping 3D scalloped clay tiles on both slopes
    - Rounded ridge cap + optional cat-ear dormer window + cat-ear finial
    """
    rng = random.Random(seed)
    # Build inside a local group so ridge_axis="y" simply rotates the roof 90 deg
    grp = bpy.data.objects.new("GableRoofGrp", None)
    bpy.context.scene.collection.objects.link(grp)
    grp.parent = parent
    grp.location = Vector((0, 0, z_eave))
    if ridge_axis == "y":
        grp.rotation_euler = Euler((0, 0, math.radians(90)), "XYZ")
        rw, rd = d, w
    else:
        rw, rd = w, d

    hw, hd = rw * 0.5, rd * 0.5
    # 1. Triangular plaster gable walls at left/right ends (-X / +X)
    bm_g = bmesh.new()
    for sx in (-1, 1):
        x0 = sx * (hw - 0.01)
        x1 = sx * (hw + 0.01)
        v_fl = bm_g.verts.new((x0, -hd, 0.0))
        v_fr = bm_g.verts.new((x0, hd, 0.0))
        v_ft = bm_g.verts.new((x0, 0.0, ridge_h))
        v_bl = bm_g.verts.new((x1, -hd, 0.0))
        v_br = bm_g.verts.new((x1, hd, 0.0))
        v_bt = bm_g.verts.new((x1, 0.0, ridge_h))
        bm_g.faces.new((v_fl, v_fr, v_ft))
        bm_g.faces.new((v_br, v_bl, v_bt))
        bm_g.faces.new((v_fl, v_bl, v_bt, v_ft))
        bm_g.faces.new((v_fr, v_ft, v_bt, v_br))
        bm_g.faces.new((v_fl, v_fr, v_br, v_bl))
    bmesh.ops.recalc_face_normals(bm_g, faces=bm_g.faces)
    gm = bpy.data.meshes.new("GableEnds")
    bm_g.to_mesh(gm)
    bm_g.free()
    _link_obj(grp, "GableEnds", gm, wall_mat)

    # 2. Inner roof deck (use dark tile base tone so zero wood peeks between shingles) & bargeboard trim
    slope_len = math.hypot(hd + overhang, ridge_h)
    slope_ang = math.degrees(math.atan2(ridge_h, hd + overhang))
    for sy in (-1, 1):
        mid_y = sy * (hd + overhang) * 0.5
        mid_z = ridge_h * 0.5 - 0.02
        add_clay_box(grp, f"RoofDeck_{sy}", (0, mid_y, mid_z),
                     (rw + overhang * 1.92, slope_len, 0.055), tile_mats[2], bevel=0.016, segs=2,
                     rot_deg=(-sy * slope_ang, 0, 0))
        # Bargeboard rafters on the front (+X) and back (-X) gable edges
        for sx in (-1, 1):
            add_clay_box(grp, f"Barge_{sx}_{sy}", (sx * (hw + overhang * 0.78), mid_y, mid_z + 0.03),
                         (0.068, slope_len + 0.04, 0.095), wood_mat, bevel=0.018, segs=3,
                         rot_deg=(-sy * slope_ang, 0, 0))

    # Gable vertical timber truss post on +X & -X ends
    for sx in (-1, 1):
        add_clay_box(grp, f"GablePost_{sx}", (sx * hw, 0, ridge_h * 0.5),
                     (0.075, 0.075, ridge_h * 0.92), wood_mat, bevel=0.016, segs=2)

    # 3. Real 3D staggered scalloped clay tiles densely covering BOTH slopes!
    span_x = rw + overhang * 1.66
    n_cols = max(6, int(round(span_x / 0.165)))
    n_rows = max(6, int(round(slope_len / 0.128)))
    tile_w = (span_x / n_cols) * 1.10
    tile_l = (slope_len / n_rows) * 1.48
    tile_mesh = _make_scalloped_tile_mesh("ScallopTileProto", tile_w, tile_l, 0.044)

    for sy in (-1, 1):
        # Unit vectors along the slope from ridge down to eave
        dir_y = sy * (hd + overhang) / max(1e-4, slope_len)
        dir_z = -ridge_h / max(1e-4, slope_len)
        norm_y = sy * (ridge_h / max(1e-4, slope_len))
        norm_z = (hd + overhang) / max(1e-4, slope_len)

        for r_idx in range(n_rows):
            s_dist = (r_idx + 0.52) / float(n_rows) * (slope_len - 0.04)
            stagger = 0.5 if (r_idx % 2 == 1) else 0.0
            cols_here = n_cols - 1 if stagger > 0 else n_cols
            for c_idx in range(cols_here):
                u = -span_x * 0.5 + (c_idx + 0.5 + stagger) * (span_x / n_cols)
                ty = s_dist * dir_y + norm_y * (0.068 + (n_rows - r_idx) * 0.002)
                tz = ridge_h + s_dist * dir_z + norm_z * (0.068 + (n_rows - r_idx) * 0.002)
                t_obj = bpy.data.objects.new(f"Tile_{sy}_{r_idx}_{c_idx}", tile_mesh)
                bpy.context.scene.collection.objects.link(t_obj)
                t_obj.parent = grp
                t_obj.location = Vector((u, ty, tz))
                tilt_pitch = (-slope_ang + 3.5) if sy < 0 else (slope_ang - 3.5)
                if sy > 0:
                    # Flip tile so rounded tongue faces +Y down the back slope
                    t_obj.rotation_euler = Euler((
                        math.radians(tilt_pitch + rng.uniform(-1.5, 1.5)),
                        math.radians(rng.uniform(-1.8, 1.8)),
                        math.radians(180.0)
                    ), "XYZ")
                else:
                    t_obj.rotation_euler = Euler((
                        math.radians(tilt_pitch + rng.uniform(-1.5, 1.5)),
                        math.radians(rng.uniform(-1.8, 1.8)),
                        0.0
                    ), "XYZ")
                # Per-object material slot override via mesh copy? Better: link_obj shares mesh, assign via object material_slots if needed,
                # so create 3 light mesh copies (1 per tile tone) for instant zero-overhead variation!
                # Note: here we replace data below via pre-made 3 mesh copies outside loop if needed; for simplicity, use 3 meshes:
                t_obj.data = tile_mesh

    # Assign 3 tile color meshes cleanly by duplicating mesh data 3 times
    tile_meshes = [tile_mesh]
    for k in (1, 2):
        mc = tile_mesh.copy()
        mc.materials.clear()
        mc.materials.append(tile_mats[k % len(tile_mats)])
        tile_meshes.append(mc)
    tile_mesh.materials.append(tile_mats[0])
    for child in grp.children:
        if child.name.startswith("Tile_"):
            child.data = rng.choice(tile_meshes)

    # 4. Rounded wooden/clay ridge cap beam
    add_clay_cyl(grp, "RidgeBeam", (0, 0, ridge_h + 0.065), 0.072, 0.072, span_x + 0.08,
                 wood_mat, segs=16, bevel=0.018, rot_deg=(0, 90, 0))

    # 5. Optional cat-ear dormer protruding cleanly past tiles on front-left (-Y) slope
    if add_dormer:
        d_x = -rw * 0.14
        d_y = -hd * 0.58
        d_z = ridge_h * 0.45
        add_clay_box(grp, "DormerBox", (d_x, d_y + 0.08, d_z), (0.30, 0.38, 0.28), wall_mat, bevel=0.016, segs=2)
        add_clay_box(grp, "DormerFrame", (d_x, d_y - 0.165, d_z - 0.01), (0.24, 0.055, 0.22), wood_mat, bevel=0.012, segs=2)
        add_clay_box(grp, "DormerGlass", (d_x, d_y - 0.180, d_z - 0.01), (0.15, 0.03, 0.14), pal["glass_warm"], bevel=0.005, segs=1)
        add_clay_box(grp, "DormerMulV", (d_x, d_y - 0.192, d_z - 0.01), (0.025, 0.03, 0.15), wood_mat, bevel=0.004, segs=1)
        add_clay_box(grp, "DormerMulH", (d_x, d_y - 0.192, d_z - 0.01), (0.16, 0.03, 0.025), wood_mat, bevel=0.004, segs=1)
        for sx in (-1, 1):
            add_clay_box(grp, f"DormerRoof_{sx}", (d_x + sx * 0.11, d_y - 0.04, d_z + 0.17),
                         (0.24, 0.46, 0.055), tile_mats[0], bevel=0.016, segs=2, rot_deg=(0, sx * 36.0, 0))
        if dormer_cat_ears:
            add_cat_ears(grp, d_x, d_y - 0.09, d_z + 0.20, spread=0.095, ear_sc=0.44,
                         outer_mat=tile_mats[0], inner_mat=pal["ear_pink"], rot_z_deg=0.0)

    if add_ridge_ears:
        add_cat_ears(grp, hw * 0.72, 0.0, ridge_h + 0.08, spread=0.075, ear_sc=0.40,
                     outer_mat=wood_mat, inner_mat=pal["ear_pink"], rot_z_deg=90.0)
    return grp


def add_recessed_window(parent, name: str, loc, w: float, h: float, rot_z_deg: float,
                        wood_mat, glass_mat, pal: dict = None, flower_box: bool = True, seed: int = 7):
    """Recessed warm-glowing window with thick beveled frame, mullions, and optional clay flower box."""
    grp = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(grp)
    grp.parent = parent
    grp.location = Vector(loc)
    grp.rotation_euler = Euler((0, 0, math.radians(rot_z_deg)), "XYZ")

    # Outer frame around glass (front faces -Y in local coords)
    bar = 0.042
    add_clay_box(grp, f"{name}_Top", (0, -0.02, h * 0.5), (w + bar * 1.6, 0.07, bar), wood_mat, bevel=0.012, segs=2)
    add_clay_box(grp, f"{name}_Bot", (0, -0.025, -h * 0.5), (w + bar * 1.8, 0.085, bar * 1.15), wood_mat, bevel=0.012, segs=2)
    for sx in (-1, 1):
        add_clay_box(grp, f"{name}_Side_{sx}", (sx * w * 0.5, -0.02, 0), (bar, 0.07, h), wood_mat, bevel=0.012, segs=2)

    # Recessed glowing glass pane + mullions
    add_clay_box(grp, f"{name}_Glass", (0, -0.005, 0), (w - 0.02, 0.028, h - 0.02), glass_mat, bevel=0.004, segs=1)
    add_clay_box(grp, f"{name}_MulV", (0, -0.022, 0), (0.026, 0.036, h - 0.01), wood_mat, bevel=0.005, segs=1)
    add_clay_box(grp, f"{name}_MulH", (0, -0.022, 0), (w - 0.01, 0.036, 0.026), wood_mat, bevel=0.005, segs=1)

    if flower_box and pal is not None:
        rng = random.Random(seed)
        fb_z = -h * 0.5 - 0.055
        add_clay_box(grp, f"{name}_Box", (0, -0.085, fb_z), (w + 0.06, 0.11, 0.085), pal["wood_dark"], bevel=0.012, segs=2)
        add_clay_box(grp, f"{name}_Soil", (0, -0.085, fb_z + 0.032), (w + 0.02, 0.08, 0.03), pal["soil"], bevel=0.006, segs=1)
        for k in range(4):
            fx = -w * 0.34 + (k / 3.0) * (w * 0.68)
            add_clay_sphere(grp, f"{name}_Lf_{k}", (fx, -0.095, fb_z + 0.058), (0.042, 0.038, 0.032), pal["leaf"], sub=2)
            add_clay_sphere(grp, f"{name}_Fl_{k}", (fx + rng.uniform(-0.01, 0.01), -0.105, fb_z + 0.078),
                            (0.028, 0.026, 0.022), pal["flw"][k % len(pal["flw"])], sub=2)
    return grp


def add_arched_door(parent, name: str, loc, w: float, h: float, rot_z_deg: float, pal: dict):
    """Charming arched wooden plank door with thick rounded architrave & iron handle."""
    grp = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(grp)
    grp.parent = parent
    grp.location = Vector(loc)
    grp.rotation_euler = Euler((0, 0, math.radians(rot_z_deg)), "XYZ")

    arch_r = w * 0.5
    rect_h = max(0.10, h - arch_r)
    # Side jambs + arched top torus segment
    for sx in (-1, 1):
        add_clay_box(grp, f"{name}_Jamb_{sx}", (sx * arch_r, -0.025, rect_h * 0.5),
                     (0.065, 0.085, rect_h), pal["wood_caramel"], bevel=0.016, segs=2)
    arch_obj = add_clay_torus(grp, f"{name}_Arch", (0, -0.025, rect_h), arch_r, 0.036, pal["wood_caramel"],
                              rot_deg=(90, 0, 0), segs_maj=24, segs_min=10)
    # Trim lower semicircle below rect_h so it forms a clean top arch only
    bm_a = bmesh.new()
    bm_a.from_mesh(arch_obj.data)
    del_v = [v for v in bm_a.verts if v.co.y < -0.01]
    if del_v:
        bmesh.ops.delete(bm_a, geom=del_v, context="VERTS")
        bm_a.to_mesh(arch_obj.data)
    bm_a.free()
    # Door panel + round arch top
    add_clay_box(grp, f"{name}_Panel", (0, -0.01, rect_h * 0.5), (w - 0.04, 0.045, rect_h), pal["wood_warm"], bevel=0.008, segs=1)
    add_clay_cyl(grp, f"{name}_ArchFill", (0, -0.01, rect_h), arch_r - 0.015, arch_r - 0.015, 0.045,
                 pal["wood_warm"], segs=20, bevel=0.006, rot_deg=(90, 0, 0))
    # Iron handle + hinges
    add_clay_torus(grp, f"{name}_Ring", (-w * 0.24, -0.045, rect_h * 0.62), 0.028, 0.008, pal["iron"],
                   rot_deg=(90, 0, 0), segs_maj=14, segs_min=8)
    for hz in (rect_h * 0.35, rect_h * 0.85):
        add_clay_box(grp, f"{name}_Hinge_{hz:.2f}", (w * 0.28, -0.038, hz), (0.075, 0.02, 0.024), pal["iron"], bevel=0.004, segs=1)
    return grp


# ---------------------------------------------------------------------------
# Plush multi-puff clay trees & flowering bushes (ZERO low-poly blobs!)
# ---------------------------------------------------------------------------

def _make_plush_foliage_mat(name: str, mode: str, variant: str = "oak"):
    """Rich multi-stop sunlit clay foliage shader with height gradient, SSS, velvet sheen & snow cap."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = 0.78 if mode != "snow" else 0.68
    bsdf.inputs["Subsurface Weight"].default_value = 0.18
    bsdf.inputs["Subsurface Scale"].default_value = 0.035
    bsdf.inputs["Specular IOR Level"].default_value = 0.12
    bsdf.inputs["Sheen Weight"].default_value = 0.36
    bsdf.inputs["Sheen Roughness"].default_value = 0.68

    if mode == "maple":
        if variant == "pine":
            c_bot, c_mid, c_top = (176, 78, 34), (228, 126, 42), (248, 186, 68)
        elif variant == "fruit":
            c_bot, c_mid, c_top = (192, 68, 42), (234, 114, 44), (252, 178, 62)
        else:
            c_bot, c_mid, c_top = (182, 82, 36), (234, 134, 44), (252, 198, 72)
    elif mode == "snow":
        c_bot, c_mid, c_top = (44, 96, 86), (62, 126, 112), (88, 152, 134)
    elif mode == "night":
        c_bot, c_mid, c_top = (28, 62, 74), (42, 86, 94), (64, 116, 118)
    else:
        if variant == "pine":
            c_bot, c_mid, c_top = (36, 102, 46), (62, 144, 58), (108, 182, 72)
        elif variant == "fruit":
            c_bot, c_mid, c_top = (48, 126, 44), (88, 168, 56), (144, 206, 76)
        else:
            c_bot, c_mid, c_top = (42, 118, 42), (80, 162, 54), (138, 198, 72)

    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])

    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 3.2
    noise.inputs["Detail"].default_value = 3.0
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])

    mix_z = nt.nodes.new("ShaderNodeMix")
    mix_z.data_type = "FLOAT"
    mix_z.inputs["Factor"].default_value = 0.25
    nt.links.new(sep.outputs["Z"], mix_z.inputs[2])
    nt.links.new(noise.outputs["Fac"], mix_z.inputs[3])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.16
    ramp.color_ramp.elements[0].color = srgb_to_linear(c_bot)
    em = ramp.color_ramp.elements.new(0.54)
    em.color = srgb_to_linear(c_mid)
    ramp.color_ramp.elements[2].position = 0.88
    ramp.color_ramp.elements[2].color = srgb_to_linear(c_top)
    nt.links.new(mix_z.outputs[0], ramp.inputs["Fac"])
    col_sock = ramp.outputs["Color"]

    if mode == "snow":
        geom = nt.nodes.new("ShaderNodeNewGeometry")
        sep_n = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(geom.outputs["Normal"], sep_n.inputs["Vector"])
        sn_r = nt.nodes.new("ShaderNodeValToRGB")
        sn_r.color_ramp.elements[0].position = 0.16
        sn_r.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        sn_r.color_ramp.elements[1].position = 0.48
        sn_r.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(sep_n.outputs["Z"], sn_r.inputs["Fac"])
        mix_sn = nt.nodes.new("ShaderNodeMix")
        mix_sn.data_type = "RGBA"
        mix_sn.inputs[7].default_value = srgb_to_linear((236, 246, 255))
        nt.links.new(sn_r.outputs["Color"], mix_sn.inputs["Factor"])
        nt.links.new(col_sock, mix_sn.inputs[6])
        col_sock = mix_sn.outputs[2]

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 12
    ao.inputs["Distance"].default_value = 0.42
    ao_r = nt.nodes.new("ShaderNodeValToRGB")
    ao_r.color_ramp.elements[0].position = 0.08
    ao_r.color_ramp.elements[0].color = (0.58, 0.60, 0.62, 1.0)
    ao_r.color_ramp.elements[1].position = 0.88
    ao_r.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], ao_r.inputs["Fac"])
    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 1.0
    nt.links.new(col_sock, mix_ao.inputs[6])
    nt.links.new(ao_r.outputs["Color"], mix_ao.inputs[7])
    nt.links.new(mix_ao.outputs[2], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def build_plush_clay_tree(scene, kind: str = "oak", mode: str = "day", seed: int = 101):
    """
    Build a commercial Animal-Crossing / Party-Animals multi-puff clay tree or flowering bush.
    Returns list of created mesh objects at origin (0, 0, 0).
    """
    rng = random.Random(seed)
    trunk_col = (146, 94, 56) if mode != "night" else (62, 48, 48)
    trunk_m = make_tactile_mat(f"PlushTrunk_{kind}_{mode}", trunk_col, roughness=0.66, sss=0.06,
                               ph_pack="brown_planks_04", tex_scale=2.2, normal_str=0.18, ao_dark=0.54)
    leaf_m = _make_plush_foliage_mat(f"PlushLeaf_{kind}_{mode}", mode, variant=kind)
    objs = []

    if kind in ("oak", "fruit"):
        # Tapered organic trunk + 2 subtle branches
        t_h = 0.92 if kind == "oak" else 0.82
        objs.append(add_clay_cyl(None, f"{kind}_Trunk", (0, 0, t_h * 0.5), 0.18, 0.11, t_h, trunk_m, segs=18, bevel=0.02))
        for bx, by, rz, ry in [(-0.14, 0.02, 12, -28), (0.14, -0.02, -10, 26)]:
            objs.append(add_clay_cyl(None, f"{kind}_Br_{bx}", (bx, by, t_h * 0.72), 0.09, 0.055, 0.42, trunk_m, segs=14, bevel=0.015, rot_deg=(0, ry, rz)))

        # Multi-puff plush cloud canopy (28 layered leaf puffs instead of 1 primitive sphere!)
        puff_specs = []
        base_z = 1.18 if kind == "oak" else 1.08
        # Lower ring
        for i in range(11):
            ang = (i / 11.0) * math.pi * 2.0 + rng.uniform(-0.15, 0.15)
            rad = rng.uniform(0.38, 0.52)
            pr = rng.uniform(0.24, 0.32)
            puff_specs.append((math.cos(ang) * rad, math.sin(ang) * rad, base_z - rng.uniform(0.12, 0.22), pr))
        # Mid ring
        for i in range(10):
            ang = (i / 10.0) * math.pi * 2.0 + 0.3 + rng.uniform(-0.15, 0.15)
            rad = rng.uniform(0.22, 0.36)
            pr = rng.uniform(0.25, 0.34)
            puff_specs.append((math.cos(ang) * rad, math.sin(ang) * rad, base_z + rng.uniform(0.08, 0.24), pr))
        # Upper crown puffs
        for i in range(7):
            ang = (i / 7.0) * math.pi * 2.0
            rad = rng.uniform(0.0, 0.20) if i > 0 else 0.0
            pr = rng.uniform(0.24, 0.32)
            puff_specs.append((math.cos(ang) * rad, math.sin(ang) * rad, base_z + rng.uniform(0.32, 0.48), pr))

        for i, (px, py, pz, pr) in enumerate(puff_specs):
            objs.append(add_clay_sphere(None, f"{kind}_Puff_{i}", (px, py, pz),
                                        (pr * 1.06, pr * 1.02, pr * 0.90), leaf_m, sub=3))

        if kind == "fruit" and mode != "snow":
            f_col = (242, 72, 58) if mode != "maple" else (246, 152, 44)
            f_mat = make_tactile_mat(f"FruitDot_{mode}", f_col, roughness=0.28, sss=0.20, coat=0.25)
            for fx, fy, fz in [
                (-0.46, -0.44, base_z - 0.06), (-0.18, -0.60, base_z + 0.06), (0.16, -0.58, base_z - 0.12),
                (0.46, -0.42, base_z + 0.04), (-0.34, -0.48, base_z + 0.24), (0.04, -0.52, base_z + 0.28),
                (0.32, -0.46, base_z + 0.22), (-0.56, -0.18, base_z + 0.02), (0.56, -0.16, base_z - 0.02),
            ]:
                objs.append(add_clay_sphere(None, f"Apple_{fx}_{fz}", (fx, fy, fz),
                                            (0.075, 0.075, 0.072), f_mat, sub=2))

    elif kind == "pine":
        objs.append(add_clay_cyl(None, "Pine_Trunk", (0, 0, 0.38), 0.16, 0.10, 0.76, trunk_m, segs=18, bevel=0.02))
        # 4 tiered skirts of plump drooping foliage petals
        tiers = [
            (0.64, 0.62, 10, 0.25),
            (1.04, 0.48, 9,  0.22),
            (1.42, 0.34, 8,  0.19),
            (1.76, 0.18, 6,  0.16),
        ]
        for ti, (tz, tr, cnt, pr) in enumerate(tiers):
            objs.append(add_clay_sphere(None, f"PineCore_{ti}", (0, 0, tz + 0.05), (tr * 0.85, tr * 0.85, pr * 1.15), leaf_m, sub=3))
            for k in range(cnt):
                ang = (k / float(cnt)) * math.pi * 2.0 + ti * 0.35
                px = math.cos(ang) * tr * 0.76
                py = math.sin(ang) * tr * 0.76
                objs.append(add_clay_sphere(None, f"PinePetal_{ti}_{k}", (px, py, tz - 0.03),
                                            (pr * 1.15, pr * 0.92, pr * 0.82), leaf_m, sub=3,
                                            rot_deg=(0, 18.0, math.degrees(ang))))
        objs.append(add_clay_sphere(None, "PineTip", (0, 0, 1.98), (0.16, 0.16, 0.22), leaf_m, sub=3))

    else:  # flowering bush
        puffs = [
            (0.0, 0.0, 0.36, 0.42), (-0.34, -0.04, 0.28, 0.30), (0.34, -0.04, 0.28, 0.30),
            (-0.18, 0.16, 0.42, 0.28), (0.18, 0.16, 0.42, 0.28), (0.0, -0.24, 0.30, 0.28),
            (-0.26, -0.22, 0.24, 0.22), (0.26, -0.22, 0.24, 0.22), (0.0, 0.10, 0.54, 0.26),
        ]
        for i, (px, py, pz, pr) in enumerate(puffs):
            objs.append(add_clay_sphere(None, f"BushPuff_{i}", (px, py, pz),
                                        (pr * 1.08, pr * 1.02, pr * 0.86), leaf_m, sub=3))
        if mode != "snow":
            flw_cols = [(250, 142, 174), (252, 220, 96), (254, 246, 224)] if mode != "maple" else [(246, 178, 56), (228, 86, 56)]
            flw_mats = [make_tactile_mat(f"BFlw_{mode}_{i}", c, roughness=0.40, sss=0.25) for i, c in enumerate(flw_cols)]
            for k, (fx, fy, fz) in enumerate([
                (-0.34, -0.44, 0.32), (0.30, -0.45, 0.34), (0.0, -0.52, 0.34),
                (-0.52, -0.26, 0.26), (0.52, -0.26, 0.28), (-0.16, -0.34, 0.56), (0.18, -0.34, 0.54),
                (-0.04, -0.46, 0.18), (0.42, -0.36, 0.22)
            ]):
                objs.append(add_clay_sphere(None, f"BFlw_{k}", (fx, fy, fz), (0.072, 0.065, 0.065), flw_mats[k % len(flw_mats)], sub=2))
    return objs
