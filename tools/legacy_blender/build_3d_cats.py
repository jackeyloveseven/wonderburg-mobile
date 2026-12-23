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
    ASSETS_DIR, reset_scene, setup_cycles, setup_diorama_studio_lighting,
    make_tactile_mat, add_camera, smooth_bevel, srgb_to_linear
)

CAT_RAW = os.path.join(os.environ["TEMP"], "meow3d_cats_v5_raw")
os.makedirs(CAT_RAW, exist_ok=True)


def add_ellipsoid(parent, name, loc, scale, mat, sub=3, rot_deg=(0, 0, 0), link=True):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    if link:
        bpy.context.scene.collection.objects.link(obj)
    if parent:
        obj.parent = parent
    obj.location = Vector(loc)
    obj.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    obj.scale = Vector(scale)
    if mat:
        obj.data.materials.append(mat)
    return obj


def remesh_plush_union(parts, name, mat, voxel_size=0.015):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

    rm = obj.modifiers.new("Voxel", "REMESH")
    rm.mode = "VOXEL"
    rm.voxel_size = voxel_size
    rm.use_smooth_shade = True

    sm = obj.modifiers.new("Smooth", "SMOOTH")
    sm.factor = 0.55
    sm.iterations = 6

    bpy.ops.object.modifier_apply(modifier="Voxel")
    bpy.ops.object.modifier_apply(modifier="Smooth")
    for p in obj.data.polygons: p.use_smooth = True
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    return obj


def add_curved_tube(parent, name, pts, radius, mat, tip_mat=None):
    cd = bpy.data.curves.new(name + "_c", "CURVE")
    cd.dimensions = "3D"
    cd.bevel_depth = radius
    cd.bevel_resolution = 4
    cd.use_fill_caps = True
    sp = cd.splines.new("BEZIER")
    sp.bezier_points.add(len(pts) - 1)
    for i, pt in enumerate(pts):
        bp = sp.bezier_points[i]
        bp.co = Vector(pt)
        bp.handle_left_type = "AUTO"
        bp.handle_right_type = "AUTO"
    obj = bpy.data.objects.new(name, cd)
    bpy.context.scene.collection.objects.link(obj)
    if parent: obj.parent = parent
    obj.data.materials.append(mat)
    if tip_mat:
        add_ellipsoid(parent, name + "_tip", pts[-1], (radius * 1.15, radius * 1.15, radius * 1.15), tip_mat, sub=2)
    return obj


def add_smile_and_whiskers(head_parent, forward_axis="+X", mat_mouth=None, mat_whisker=None):
    if forward_axis == "+X":
        for sy in (-1, 1):
            pts = [
                (0.352, sy * 0.012, -0.072),
                (0.348, sy * 0.044, -0.092),
                (0.334, sy * 0.076, -0.074),
            ]
            add_curved_tube(head_parent, f"Smile_{sy}", pts, 0.012, mat_mouth)
            for k, dz in enumerate((0.022, -0.012)):
                wpts = [
                    (0.28, sy * 0.21, -0.04 + dz * 0.5),
                    (0.24, sy * 0.33, -0.04 + dz * 1.1),
                    (0.20, sy * 0.41, -0.05 + dz * 1.6),
                ]
                add_curved_tube(head_parent, f"Whisk_{sy}_{k}", wpts, 0.006, mat_whisker)
    else:
        for sx in (-1, 1):
            pts = [
                (sx * 0.012, -0.372, -0.075),
                (sx * 0.045, -0.368, -0.095),
                (sx * 0.080, -0.350, -0.076),
            ]
            add_curved_tube(head_parent, f"Smile_{sx}", pts, 0.013, mat_mouth)
            for k, dz in enumerate((0.024, -0.012)):
                wpts = [
                    (sx * 0.23, -0.29, -0.04 + dz * 0.5),
                    (sx * 0.36, -0.25, -0.04 + dz * 1.1),
                    (sx * 0.44, -0.21, -0.05 + dz * 1.6),
                ]
                add_curved_tube(head_parent, f"Whisk_{sx}_{k}", wpts, 0.0065, mat_whisker)


def make_plush_fur_mat(name, base_rgb, spots=None, stripes=False, stripe_rgb=None, stripe_head_only=False, sheen=0.70):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = 0.62
    bsdf.inputs["Specular IOR Level"].default_value = 0.34
    bsdf.inputs["Subsurface Weight"].default_value = 0.25
    bsdf.inputs["Subsurface Scale"].default_value = 0.035
    bsdf.inputs["Sheen Weight"].default_value = sheen
    bsdf.inputs["Sheen Roughness"].default_value = 0.46
    bsdf.inputs["Sheen Tint"].default_value = (1.0, 0.98, 0.95, 1.0)

    tc = nt.nodes.new("ShaderNodeTexCoord")
    val_base = nt.nodes.new("ShaderNodeRGB")
    val_base.outputs[0].default_value = srgb_to_linear(base_rgb)
    col_sock = val_base.outputs[0]

    if stripes and stripe_rgb:
        wave = nt.nodes.new("ShaderNodeTexWave")
        wave.wave_type = "BANDS"
        wave.bands_direction = "Z"
        wave.inputs["Scale"].default_value = 4.6
        wave.inputs["Distortion"].default_value = 2.6
        wave.inputs["Detail"].default_value = 1.5
        nt.links.new(tc.outputs["Object"], wave.inputs["Vector"])

        ramp_w = nt.nodes.new("ShaderNodeValToRGB")
        ramp_w.color_ramp.elements[0].position = 0.60
        ramp_w.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        ramp_w.color_ramp.elements[1].position = 0.80
        ramp_w.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(wave.outputs["Fac"], ramp_w.inputs["Fac"])
        st_fac = ramp_w.outputs["Color"]

        if stripe_head_only:
            # Keep cheeks & muzzle clean; stripes on forehead/crown/sides!
            sep_xyz = nt.nodes.new("ShaderNodeSeparateXYZ")
            nt.links.new(tc.outputs["Object"], sep_xyz.inputs["Vector"])
            zr = nt.nodes.new("ShaderNodeValToRGB")
            zr.color_ramp.elements[0].position = 0.05
            zr.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
            zr.color_ramp.elements[1].position = 0.25
            zr.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
            nt.links.new(sep_xyz.outputs["Z"], zr.inputs["Fac"])
            mul_z = nt.nodes.new("ShaderNodeMath")
            mul_z.operation = "MULTIPLY"
            nt.links.new(st_fac, mul_z.inputs[0])
            nt.links.new(zr.outputs["Color"], mul_z.inputs[1])
            st_fac = mul_z.outputs["Value"]

        mix_st = nt.nodes.new("ShaderNodeMix")
        mix_st.data_type = "RGBA"
        mix_st.inputs[7].default_value = srgb_to_linear(stripe_rgb)
        nt.links.new(st_fac, mix_st.inputs["Factor"])
        nt.links.new(col_sock, mix_st.inputs[6])
        col_sock = mix_st.outputs[2]

    if spots:
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 6.5
        noise.inputs["Detail"].default_value = 3.0
        nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])

        for cx, cy, cz, rad, s_rgb in spots:
            dist = nt.nodes.new("ShaderNodeVectorMath")
            dist.operation = "DISTANCE"
            dist.inputs[1].default_value = (cx, cy, cz)
            nt.links.new(tc.outputs["Object"], dist.inputs[0])

            add_n = nt.nodes.new("ShaderNodeMath")
            add_n.operation = "ADD"
            mul_n = nt.nodes.new("ShaderNodeMath")
            mul_n.operation = "MULTIPLY"
            mul_n.inputs[1].default_value = 0.11
            nt.links.new(noise.outputs["Fac"], mul_n.inputs[0])
            nt.links.new(dist.outputs["Value"], add_n.inputs[0])
            nt.links.new(mul_n.outputs[0], add_n.inputs[1])

            ramp = nt.nodes.new("ShaderNodeValToRGB")
            ramp.color_ramp.elements[0].position = max(0.01, rad - 0.04)
            ramp.color_ramp.elements[0].color = (1.0, 1.0, 1.0, 1.0)
            ramp.color_ramp.elements[1].position = rad + 0.04
            ramp.color_ramp.elements[1].color = (0.0, 0.0, 0.0, 1.0)
            nt.links.new(add_n.outputs["Value"], ramp.inputs["Fac"])

            mix_s = nt.nodes.new("ShaderNodeMix")
            mix_s.data_type = "RGBA"
            mix_s.inputs[7].default_value = srgb_to_linear(s_rgb)
            nt.links.new(ramp.outputs["Color"], mix_s.inputs["Factor"])
            nt.links.new(col_sock, mix_s.inputs[6])
            col_sock = mix_s.outputs[2]

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 16
    ao.inputs["Distance"].default_value = 0.28
    ao_ramp = nt.nodes.new("ShaderNodeValToRGB")
    ao_ramp.color_ramp.elements[0].position = 0.06
    ao_ramp.color_ramp.elements[0].color = (0.64, 0.60, 0.58, 1.0)
    ao_ramp.color_ramp.elements[1].position = 0.88
    ao_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], ao_ramp.inputs["Fac"])

    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 1.0
    nt.links.new(col_sock, mix_ao.inputs[6])
    nt.links.new(ao_ramp.outputs["Color"], mix_ao.inputs[7])
    nt.links.new(mix_ao.outputs[2], bsdf.inputs["Base Color"])

    n_f = nt.nodes.new("ShaderNodeTexNoise")
    n_f.inputs["Scale"].default_value = 42.0
    n_f.inputs["Detail"].default_value = 4.0
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.022
    bump.inputs["Distance"].default_value = 0.015
    nt.links.new(tc.outputs["Object"], n_f.inputs["Vector"])
    nt.links.new(n_f.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def add_plush_cat_ear(parent, name, loc, rot_deg, scale, outer_mat, inner_mat):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=20, radius1=0.17, radius2=0.035, depth=0.31)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh); bm.free()
    for p in mesh.polygons: p.use_smooth = True
    eo = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(eo)
    eo.parent = parent
    eo.location = Vector(loc)
    eo.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    eo.scale = Vector((scale, scale * 0.62, scale))
    eo.data.materials.append(outer_mat)
    smooth_bevel(eo, bevel_w=0.025, bevel_segs=2, subsurf=1)
    add_ellipsoid(eo, name + "_in", (0.0, -0.062, -0.015), (0.075, 0.040, 0.11), inner_mat, sub=2)


def add_plush_limb(parent, name, hip, foot, r_hip, r_foot, mat, paw_mat):
    p0, p1 = Vector(hip), Vector(foot)
    d = p1 - p0
    ln = max(0.02, d.length)
    mid = (p0 + p1) * 0.5
    q = d.to_track_quat("Z", "Y").to_euler()
    add_ellipsoid(parent, name + "_hip", p0, (r_hip * 1.02, r_hip * 1.02, r_hip * 1.02), mat, sub=3)
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1.0)
    for v in bm.verts:
        t = v.co.z
        r = r_foot + (r_hip - r_foot) * (0.5 + 0.5 * t)
        pill = (1.0 - min(1.0, abs(t)) ** 6) * 0.12 + 0.88
        v.co.x *= r * pill
        v.co.y *= r * pill
        v.co.z *= (ln * 0.56)
    m = bpy.data.meshes.new(name); bm.to_mesh(m); bm.free()
    for p in m.polygons: p.use_smooth = True
    o = bpy.data.objects.new(name, m)
    bpy.context.scene.collection.objects.link(o)
    o.parent = parent; o.location = mid; o.rotation_euler = q
    o.data.materials.append(mat)
    add_ellipsoid(parent, name + "_paw", p1, (r_foot * 1.18, r_foot * 1.24, r_foot * 0.78), paw_mat, sub=3)


def build_villager_cat(scene, breed, phase):
    """Sculpt seamless Voxel-Remeshed Party-Animals Plush Chibi Cat facing +X."""
    if breed == 1:  # Ragdoll / Siamese (warm chocolate mask, ear/tail points, recessed sapphire eyes)
        m_body = make_plush_fur_mat("V1Body", (250, 236, 214),
                                    spots=[(0.18, 0.0, 0.22, 0.26, (158, 122, 98)), (-0.18, 0.0, 0.06, 0.28, (234, 214, 188))])
        m_head = make_plush_fur_mat("V1Head", (250, 236, 214),
                                    spots=[(0.24, 0.0, 0.00, 0.30, (140, 102, 78))])
        m_ear = make_plush_fur_mat("V1Ear", (128, 92, 70))
        m_paw = make_plush_fur_mat("V1Paw", (146, 110, 86))
        m_eye = make_tactile_mat("V1Eye", (32, 68, 128), roughness=0.04, spec=0.95, coat=0.7, coat_rough=0.04, ao_dark=0.90)
        t_col = m_ear; t_tip = m_paw
    elif breed == 2:  # Calico (bold clearly visible ginger & cocoa saddle patches in Torso local coords!)
        m_body = make_plush_fur_mat("V2Body", (254, 244, 228),
                                    spots=[
                                        (-0.02, -0.18, 0.10, 0.30, (238, 134, 52)),
                                        (-0.22, -0.12, -0.02, 0.24, (98, 68, 50)),
                                        (0.04, 0.18, 0.08, 0.30, (238, 134, 52)),
                                        (-0.20, 0.14, 0.04, 0.24, (98, 68, 50)),
                                    ])
        m_head = make_plush_fur_mat("V2Head", (254, 244, 228),
                                    spots=[
                                        (0.04, 0.22, 0.18, 0.32, (238, 134, 52)),
                                        (0.04, -0.22, 0.18, 0.30, (98, 68, 50)),
                                    ])
        m_ear = make_plush_fur_mat("V2EarO", (238, 134, 52))
        m_ear2 = make_plush_fur_mat("V2EarB", (98, 68, 50))
        m_paw = m_body
        m_eye = make_tactile_mat("V2Eye", (24, 20, 24), roughness=0.04, spec=0.95, coat=0.7, ao_dark=0.90)
        t_col = m_ear2; t_tip = m_ear
    else:  # Tuxedo (crisp white chest bib in Torso local coords!)
        m_body = make_plush_fur_mat("V3Body", (58, 62, 76),
                                    spots=[(0.26, 0.0, 0.02, 0.28, (252, 246, 236))])
        m_head = make_plush_fur_mat("V3Head", (58, 62, 76),
                                    spots=[(0.25, 0.0, -0.10, 0.28, (252, 246, 236)), (0.30, 0.0, 0.06, 0.14, (252, 246, 236))])
        m_ear = make_plush_fur_mat("V3Ear", (58, 62, 76))
        m_paw = make_plush_fur_mat("V3Paw", (252, 246, 236))
        m_eye = make_tactile_mat("V3Eye", (24, 20, 28), roughness=0.04, spec=0.95, coat=0.7, ao_dark=0.90)
        t_col = m_ear; t_tip = m_paw

    m_pink = make_plush_fur_mat("CheekPink", (252, 162, 170), sheen=0.30)
    m_nose = make_tactile_mat("NosePink", (244, 114, 134), roughness=0.28, sss=0.26)
    m_mouth = make_tactile_mat("MouthD", (102, 64, 56), roughness=0.45)
    m_whisk = make_tactile_mat("Whisk", (118, 86, 68), roughness=0.50)
    m_shine = make_tactile_mat("EyeShine", (255, 255, 255), emit_rgb=(255, 255, 255), emit_str=2.0)

    root = bpy.data.objects.new("CatRoot", None)
    scene.collection.objects.link(root)

    bob = math.fabs(math.sin(phase)) * 0.065
    sway = math.sin(phase) * 0.022

    t1 = add_ellipsoid(None, "T1", (0.0, sway * 0.5, 0.46 + bob), (0.38, 0.30, 0.29), None, sub=3)
    t2 = add_ellipsoid(None, "T2", (0.16, sway * 0.5, 0.60 + bob), (0.21, 0.22, 0.21), None, sub=3)
    torso = remesh_plush_union([t1, t2], "Torso", m_body, voxel_size=0.020)
    torso.parent = root

    f_l_x = 0.16 + math.sin(phase) * 0.105
    f_r_x = 0.16 + math.sin(phase + math.pi) * 0.105
    b_l_x = -0.16 + math.sin(phase + math.pi + 0.25) * 0.105
    b_r_x = -0.16 + math.sin(phase + 0.25) * 0.105

    f_l_z = 0.08 + max(0.0, math.cos(phase)) * 0.075
    f_r_z = 0.08 + max(0.0, math.cos(phase + math.pi)) * 0.075
    b_l_z = 0.08 + max(0.0, math.cos(phase + math.pi + 0.25)) * 0.075
    b_r_z = 0.08 + max(0.0, math.cos(phase + 0.25)) * 0.075

    add_plush_limb(root, "LegFL", (0.15, 0.15, 0.38 + bob), (f_l_x, 0.16, f_l_z), 0.125, 0.102, m_body, m_paw)
    add_plush_limb(root, "LegFR", (0.15, -0.15, 0.38 + bob), (f_r_x, -0.16, f_r_z), 0.125, 0.102, m_body, m_paw)
    add_plush_limb(root, "LegBL", (-0.15, 0.15, 0.38 + bob), (b_l_x, 0.16, b_l_z), 0.130, 0.102, m_body, m_paw)
    add_plush_limb(root, "LegBR", (-0.15, -0.15, 0.38 + bob), (b_r_x, -0.16, b_r_z), 0.130, 0.102, m_body, m_paw)

    tw = math.sin(phase + 0.5) * 0.18
    t_pts = [
        (-0.28, sway * 0.4, 0.48 + bob),
        (-0.50, tw * 0.5, 0.64 + bob),
        (-0.60, tw * 1.10, 0.90 + bob),
        (-0.44, tw * 0.80, 1.08 + bob),
    ]
    add_curved_tube(root, "Tail", t_pts, 0.088, t_col, tip_mat=t_tip)

    hx, hy, hz = 0.24, sway * 0.7, 0.89 + bob * 1.15
    head = bpy.data.objects.new("HeadPivot", None)
    scene.collection.objects.link(head); head.parent = root
    head.location = Vector((hx, hy, hz))
    head.rotation_euler = Euler((math.sin(phase) * 0.04, -0.04, math.cos(phase) * 0.04), "XYZ")

    hc = add_ellipsoid(None, "Cran", (0, 0, 0), (0.35, 0.41, 0.34), None, sub=3)
    cl = add_ellipsoid(None, "ChL", (0.13, 0.22, -0.07), (0.20, 0.18, 0.16), None, sub=3)
    cr = add_ellipsoid(None, "ChR", (0.13, -0.22, -0.07), (0.20, 0.18, 0.16), None, sub=3)
    mz = add_ellipsoid(None, "Muz", (0.26, 0.0, -0.08), (0.15, 0.18, 0.13), None, sub=3)
    h_mesh = remesh_plush_union([hc, cl, cr, mz], "PlushHead", m_head, voxel_size=0.014)
    h_mesh.parent = head

    ear_l_mat = m_ear
    ear_r_mat = m_ear2 if breed == 2 else m_ear
    add_plush_cat_ear(head, "EarL", (-0.02, 0.24, 0.30), (0, 14, 90), 1.05, ear_l_mat, m_pink)
    add_plush_cat_ear(head, "EarR", (-0.02, -0.24, 0.30), (0, -14, 90), 1.05, ear_r_mat, m_pink)

    # Flush non-bulging recessed eyes + dual catchlights
    for sy in (-1, 1):
        add_ellipsoid(head, f"Eye_{sy}", (0.296, sy * 0.150, 0.028), (0.048, 0.068, 0.080), m_eye, sub=3)
        add_ellipsoid(head, f"Sh1_{sy}", (0.335, sy * 0.134, 0.064), (0.018, 0.020, 0.024), m_shine, sub=2)
        add_ellipsoid(head, f"Sh2_{sy}", (0.335, sy * 0.168, -0.002), (0.010, 0.010, 0.011), m_shine, sub=2)
        add_ellipsoid(head, f"Blush_{sy}", (0.262, sy * 0.252, -0.08), (0.062, 0.068, 0.040), m_pink, sub=2)
    add_ellipsoid(head, "Nose", (0.372, 0.0, -0.042), (0.045, 0.056, 0.038), m_nose, sub=2)
    add_smile_and_whiskers(head, "+X", m_mouth, m_whisk)
    return root


def build_orange_worker_rig(scene, mode="hero", frame_idx=0):
    m_org = make_plush_fur_mat("WOrg", (242, 140, 52), stripes=True, stripe_rgb=(204, 96, 34),
                                spots=[(0.0, -0.26, -0.09, 0.22, (254, 238, 210))])
    m_org_head = make_plush_fur_mat("WOrgHead", (242, 140, 52), stripes=True, stripe_rgb=(204, 96, 34),
                                     stripe_head_only=True,
                                     spots=[(0.0, -0.27, -0.09, 0.24, (254, 238, 210))])
    m_wht = make_plush_fur_mat("WCream", (254, 238, 210))
    m_pink = make_plush_fur_mat("WPink", (252, 162, 170), sheen=0.30)
    m_nose = make_tactile_mat("WNose", (244, 112, 132), roughness=0.28, sss=0.26)
    m_eye = make_tactile_mat("WEye", (24, 20, 26), roughness=0.04, spec=0.95, coat=0.7)
    m_shine = make_tactile_mat("WShine", (255, 255, 255), emit_rgb=(255, 255, 255), emit_str=2.0)
    m_hat = make_tactile_mat("WHat", (254, 198, 46), roughness=0.22, coat=0.28, sss=0.16)
    m_denim = make_plush_fur_mat("WDenim", (74, 124, 194), sheen=0.35)
    m_belt = make_tactile_mat("WBelt", (124, 70, 36), roughness=0.45, ph_pack="brown_planks_04", normal_str=0.14)
    m_gold = make_tactile_mat("WGold", (250, 202, 62), roughness=0.22, metallic=0.55)
    m_mal_h = make_tactile_mat("WMalH", (176, 110, 58), roughness=0.44, ph_pack="brown_planks_04", normal_str=0.20)
    m_mal_g = make_tactile_mat("WMalG", (222, 174, 114), roughness=0.42, ph_pack="brown_planks_04", normal_str=0.14)
    m_mouth = make_tactile_mat("WMouth", (102, 62, 52), roughness=0.45)
    m_whisk = make_tactile_mat("WWhisk", (128, 86, 56), roughness=0.50)

    root = bpy.data.objects.new("WorkerRoot", None)
    scene.collection.objects.link(root)

    phase = frame_idx * (math.pi * 0.5)
    if mode == "walk":
        bob = math.fabs(math.sin(phase)) * 0.08
        body_rock = math.sin(phase) * 0.07
        leg_l_y = math.sin(phase) * 0.16
        leg_r_y = math.sin(phase + math.pi) * 0.16
        leg_l_z = 0.08 + max(0.0, math.cos(phase)) * 0.10
        leg_r_z = 0.08 + max(0.0, math.cos(phase + math.pi)) * 0.10
        arm_swing = math.sin(phase) * 14.0
        mal_ang = 24.0 + math.sin(phase) * 14.0
        mal_side_ang = 28.0
    elif mode == "work":
        # 4 distinct forward/outward hammering poses: ready -> high raise -> crisp strike -> bounce!
        work_poses = [
            (0.02, -0.03, -0.02, 0.02, 8.0, 26.0, 28.0),
            (0.06, -0.08, -0.04, 0.04, -10.0, 8.0, 34.0),
            (0.00, 0.09, 0.02, -0.02, 42.0, 74.0, 24.0),
            (0.03, 0.02, 0.00, 0.00, 22.0, 44.0, 26.0),
        ]
        bob, body_rock, leg_l_y, leg_r_y, arm_swing, mal_ang, mal_side_ang = work_poses[frame_idx % 4]
        leg_l_z, leg_r_z = 0.08, 0.08
    else:
        bob = 0.0; body_rock = 0.0
        leg_l_y, leg_r_y = -0.03, -0.03
        leg_l_z, leg_r_z = 0.08, 0.08
        arm_swing = 0.0
        mal_ang = 22.0
        mal_side_ang = 26.0

    tw = math.sin(phase + 0.4) * 0.14 if mode != "hero" else 0.0
    add_curved_tube(root, "Tail",
                    [(-0.20, 0.12, 0.30 + bob), (-0.44, 0.14 + tw, 0.44 + bob),
                     (-0.54, 0.10 + tw * 1.4, 0.72 + bob), (-0.36, 0.06 + tw, 0.92 + bob)],
                    0.090, m_org, tip_mat=m_wht)

    add_plush_limb(root, "LegL", (-0.15, 0.0, 0.30 + bob), (-0.16, leg_l_y, leg_l_z), 0.13, 0.11, m_denim, m_wht)
    add_plush_limb(root, "LegR", (0.15, 0.0, 0.30 + bob), (0.16, leg_r_y, leg_r_z), 0.13, 0.11, m_denim, m_wht)

    body_piv = bpy.data.objects.new("BodyPiv", None)
    scene.collection.objects.link(body_piv); body_piv.parent = root
    body_piv.location = (0, 0, 0.44 + bob)
    body_piv.rotation_euler = Euler((body_rock, 0, math.radians(-14 if mode == "hero" else 12)), "XYZ")

    add_ellipsoid(body_piv, "TorsoTop", (0, 0, 0.14), (0.33, 0.28, 0.28), m_org, sub=3)
    add_ellipsoid(body_piv, "DenimBib", (0, -0.04, 0.0), (0.35, 0.30, 0.30), m_denim, sub=3)
    add_ellipsoid(body_piv, "ChestCream", (0, -0.24, 0.18), (0.18, 0.12, 0.16), m_wht, sub=2)
    for sx in (-1, 1):
        add_ellipsoid(body_piv, f"Strap_{sx}", (sx * 0.16, -0.16, 0.18), (0.06, 0.12, 0.18), m_denim, sub=2)
        add_ellipsoid(body_piv, f"Btn_{sx}", (sx * 0.16, -0.31, 0.10), (0.038, 0.026, 0.038), m_gold, sub=2)
        arm = add_ellipsoid(body_piv, f"Arm_{sx}", (sx * 0.34, -0.06, 0.14), (0.13, 0.12, 0.16), m_org, sub=3,
                            rot_deg=(arm_swing if sx > 0 else -arm_swing * 0.4, 0, 0))
        add_ellipsoid(arm, f"Hand_{sx}", (0.28 if sx > 0 else -0.28, -0.42, -0.75), (0.68, 0.72, 0.50), m_wht, sub=2)
    add_ellipsoid(body_piv, "Belt", (0, 0, -0.04), (0.37, 0.32, 0.075), m_belt, sub=3)
    add_ellipsoid(body_piv, "Buckle", (0, -0.32, -0.04), (0.08, 0.04, 0.065), m_gold, sub=2)

    mal = bpy.data.objects.new("Mallet", None)
    scene.collection.objects.link(mal); mal.parent = body_piv
    mal.location = (0.43, -0.22, -0.02)
    mal.rotation_euler = Euler((math.radians(mal_ang), math.radians(mal_side_ang), 0), "XYZ")
    mal.scale = (0.86, 0.86, 0.86)
    bm1 = bmesh.new(); bmesh.ops.create_cone(bm1, cap_ends=True, cap_tris=False, segments=16, radius1=0.048, radius2=0.042, depth=0.62)
    m1 = bpy.data.meshes.new("MGrip"); bm1.to_mesh(m1); bm1.free()
    o1 = bpy.data.objects.new("MGrip", m1); scene.collection.objects.link(o1); o1.parent = mal
    o1.location = (0, 0, 0.28); o1.data.materials.append(m_mal_g); smooth_bevel(o1, 0.012, 2)
    bm2 = bmesh.new(); bmesh.ops.create_cone(bm2, cap_ends=True, cap_tris=False, segments=22, radius1=0.16, radius2=0.16, depth=0.40)
    m2 = bpy.data.meshes.new("MHead"); bm2.to_mesh(m2); bm2.free()
    o2 = bpy.data.objects.new("MHead", m2); scene.collection.objects.link(o2); o2.parent = mal
    o2.location = (0, 0, 0.58); o2.rotation_euler = (0, math.radians(90), 0); o2.data.materials.append(m_mal_h)
    smooth_bevel(o2, 0.035, 3)

    hp = bpy.data.objects.new("HeadPiv", None)
    scene.collection.objects.link(hp); hp.parent = root
    hp.location = (0.02, -0.02, 0.94 + bob * 1.1)
    hp.rotation_euler = Euler((body_rock * 0.5, 0, math.radians(-16 if mode == "hero" else 14)), "XYZ")

    hc = add_ellipsoid(None, "WCran", (0, 0, 0), (0.42, 0.36, 0.34), None, sub=3)
    cl = add_ellipsoid(None, "WChL", (-0.22, -0.14, -0.07), (0.20, 0.18, 0.15), None, sub=3)
    cr = add_ellipsoid(None, "WChR", (0.22, -0.14, -0.07), (0.20, 0.18, 0.15), None, sub=3)
    mz = add_ellipsoid(None, "WMuz", (0.0, -0.25, -0.08), (0.19, 0.16, 0.13), None, sub=3)
    h_mesh = remesh_plush_union([hc, cl, cr, mz], "WPlushHead", m_org_head, voxel_size=0.013)
    h_mesh.parent = hp

    for sx in (-1, 1):
        add_ellipsoid(hp, f"Blush_{sx}", (sx * 0.24, -0.21, -0.08), (0.072, 0.056, 0.044), m_pink, sub=2)
        add_ellipsoid(hp, f"Eye_{sx}", (sx * 0.155, -0.312, 0.024), (0.062, 0.052, 0.074), m_eye, sub=3)
        add_ellipsoid(hp, f"Sh1_{sx}", (sx * 0.140, -0.354, 0.056), (0.018, 0.016, 0.022), m_shine, sub=2)
        add_ellipsoid(hp, f"Sh2_{sx}", (sx * 0.172, -0.354, -0.004), (0.010, 0.010, 0.011), m_shine, sub=2)
        add_plush_cat_ear(hp, f"WEar_{sx}", (sx * 0.25, 0.02, 0.34), (10, -14 * sx, 0), 1.05, m_org, m_pink)
    add_ellipsoid(hp, "Nose", (0.0, -0.386, -0.042), (0.054, 0.042, 0.038), m_nose, sub=2)
    add_smile_and_whiskers(hp, "-Y", m_mouth, m_whisk)

    add_ellipsoid(hp, "HatDome", (0, 0.04, 0.22), (0.39, 0.36, 0.27), m_hat, sub=4)
    add_ellipsoid(hp, "HatBrim", (0, -0.17, 0.165), (0.38, 0.22, 0.055), m_hat, sub=3, rot_deg=(-8, 0, 0))
    add_ellipsoid(hp, "HatRidge", (0, 0.04, 0.48), (0.08, 0.28, 0.055), m_hat, sub=2)
    return root


def render_all_cats():
    for breed in (1, 2, 3):
        for view_name, cam_loc, cam_tgt, ortho_s in [
            ("side",  (1.05, -4.40, 1.38), (0.04, 0.0, 0.65), 1.94),
            ("front", (4.5, 0.0, 1.38),   (0.12, 0.0, 0.68), 1.84),
            ("back",  (-4.5, 0.0, 1.42),  (-0.08, 0.0, 0.68), 1.84),
        ]:
            for f in range(4):
                scene = reset_scene()
                setup_cycles(scene, res_x=256, res_y=256, samples=44, transparent=True, exposure=-0.16)
                setup_diorama_studio_lighting(scene, target=(0, 0, 0.65), scale=1.0, mode="day")
                if view_name == "front":
                    for o in bpy.data.objects:
                        if o.type == "LIGHT" and o.data.type == "AREA":
                            o.location = Vector((-o.location.y, o.location.x, o.location.z))
                elif view_name == "back":
                    for o in bpy.data.objects:
                        if o.type == "LIGHT" and o.data.type == "AREA":
                            o.location = Vector((o.location.y, -o.location.x, o.location.z))

                phase = f * (math.pi * 0.5)
                build_villager_cat(scene, breed, phase)
                add_camera(scene, cam_loc, cam_tgt, ortho=True, ortho_scale=ortho_s)
                scene.render.filepath = os.path.join(CAT_RAW, f"cat_v{breed}_{view_name}_f{f}.png")
                bpy.ops.render.render(write_still=True)
            print(f"Rendered 4 frames: cat_v{breed}_{view_name}")

    # Hero Standing Orange Carpenter Cat (padded camera so helmet ridge is NEVER clipped!)
    scene = reset_scene()
    setup_cycles(scene, res_x=440, res_y=480, samples=56, transparent=True, exposure=-0.16)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.65), scale=1.1, mode="day")
    build_orange_worker_rig(scene, mode="hero", frame_idx=0)
    add_camera(scene, (0.0, -4.4, 1.24), (0.0, 0.0, 0.68), ortho=True, ortho_scale=2.04)
    scene.render.filepath = os.path.join(CAT_RAW, "cat_hero_standing.png")
    bpy.ops.render.render(write_still=True)

    # Worker Walk & Work Sheets (4 frames each, generous framing!)
    for wmode in ("walk", "work"):
        for f in range(4):
            scene = reset_scene()
            setup_cycles(scene, res_x=256, res_y=256, samples=44, transparent=True, exposure=-0.16)
            setup_diorama_studio_lighting(scene, target=(0, 0, 0.65), scale=1.1, mode="day")
            build_orange_worker_rig(scene, mode=wmode, frame_idx=f)
            add_camera(scene, (0.0, -4.4, 1.24), (0.10, 0.0, 0.68), ortho=True, ortho_scale=2.12)
            scene.render.filepath = os.path.join(CAT_RAW, f"cat_worker_{wmode}_f{f}.png")
            bpy.ops.render.render(write_still=True)
        print(f"Rendered 4 frames: cat_worker_{wmode}")

    # Crisp 3D Mallet Icon
    scene = reset_scene()
    setup_cycles(scene, res_x=128, res_y=160, samples=44, transparent=True, exposure=-0.16)
    setup_diorama_studio_lighting(scene, target=(0, 0, 0.30), scale=1.0, mode="day")
    mh = make_tactile_mat("MalH", (176, 110, 58), roughness=0.44, ph_pack="brown_planks_04", normal_str=0.20)
    mg = make_tactile_mat("MalG", (222, 174, 114), roughness=0.42, ph_pack="brown_planks_04", normal_str=0.14)
    bm1 = bmesh.new(); bmesh.ops.create_cone(bm1, cap_ends=True, cap_tris=False, segments=18, radius1=0.055, radius2=0.045, depth=0.68)
    m1 = bpy.data.meshes.new("Handle"); bm1.to_mesh(m1); bm1.free()
    o1 = bpy.data.objects.new("Handle", m1); scene.collection.objects.link(o1)
    o1.location = (0, 0, 0.32); o1.data.materials.append(mg); smooth_bevel(o1, 0.015, 2)
    bm2 = bmesh.new(); bmesh.ops.create_cone(bm2, cap_ends=True, cap_tris=False, segments=22, radius1=0.17, radius2=0.17, depth=0.44)
    m2 = bpy.data.meshes.new("Head"); bm2.to_mesh(m2); bm2.free()
    o2 = bpy.data.objects.new("Head", m2); scene.collection.objects.link(o2)
    o2.location = (0, 0, 0.64); o2.rotation_euler = (0, math.radians(90), 0); o2.data.materials.append(mh)
    smooth_bevel(o2, 0.04, 3)
    add_camera(scene, (0.25, -3.0, 0.65), (0.0, 0.0, 0.42), ortho=True, ortho_scale=0.96)
    scene.render.filepath = os.path.join(CAT_RAW, "cat_mallet.png")
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    render_all_cats()
