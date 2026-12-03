import math
import os
import sys
import bpy
from mathutils import Euler, Vector

SCRATCH = os.path.dirname(os.path.abspath(__file__))
if SCRATCH not in sys.path:
    sys.path.insert(0, SCRATCH)

from pbr_clay_core import reset_scene, setup_cycles, setup_diorama_studio_lighting, make_tactile_mat, add_camera, srgb_to_linear
from build_3d_cats import (
    add_ellipsoid, remesh_plush_union, add_curved_tube,
    add_plush_cat_ear, add_plush_limb, make_plush_fur_mat
)

PLUSH_RAW = os.path.join(os.environ.get("TEMP", "."), "meow3d_plush_v6_raw")
os.makedirs(PLUSH_RAW, exist_ok=True)


def make_velvet_fuzz_mat(name, base_rgb, rim_rgb=(255, 248, 236), spots=None):
    """Principled plush shader enhanced with a soft Layer-Weight Fresnel velvet rim."""
    mat = make_plush_fur_mat(name, base_rgb, spots=spots, sheen=0.95)
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Roughness"].default_value = 0.86
    bsdf.inputs["Sheen Roughness"].default_value = 0.68
    bsdf.inputs["Sheen Tint"].default_value = srgb_to_linear(rim_rgb)

    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.28
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.62
    ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
    ramp.color_ramp.elements[1].position = 0.96
    ramp.color_ramp.elements[1].color = (0.18, 0.18, 0.18, 1.0)
    nt.links.new(lw.outputs["Facing"], ramp.inputs["Fac"])

    prev_link = bsdf.inputs["Base Color"].links[0].from_socket
    mix_rim = nt.nodes.new("ShaderNodeMix")
    mix_rim.data_type = "RGBA"
    mix_rim.inputs[7].default_value = srgb_to_linear(rim_rgb)
    nt.links.new(ramp.outputs["Color"], mix_rim.inputs["Factor"])
    nt.links.new(prev_link, mix_rim.inputs[6])
    nt.links.new(mix_rim.outputs[2], bsdf.inputs["Base Color"])
    return mat


def build_plush_friend(scene, species_idx, phase):
    """
    species_idx:
      4 = Shiba Inu (golden-tan + cream cheeks/brows + curly tail + red bandana)
      5 = Fluffy Fox (russet-orange + cream chest + dark paws + puffy white-tip tail)
      6 = Honey Bear (round caramel bear + round bear ears + mint bandana + stubby tail)
    """
    root = bpy.data.objects.new(f"Plush_{species_idx}", None)
    scene.collection.objects.link(root)

    m_cream = make_velvet_fuzz_mat("CreamFur", (252, 240, 214), (255, 250, 236))
    m_pink = make_velvet_fuzz_mat("BlushPink", (248, 176, 178), (255, 224, 226))
    m_dark = make_velvet_fuzz_mat("DarkCocoa", (66, 46, 38), (120, 96, 84))

    m_eye = make_tactile_mat("Eye", (22, 16, 18), roughness=0.14, sss=0.0)
    m_shine = make_tactile_mat("Shine", (255, 255, 255), roughness=0.08, sss=0.0)
    m_nose = make_tactile_mat("Nose", (46, 30, 32), roughness=0.28, sss=0.0)

    if species_idx == 4:
        m_coat = make_velvet_fuzz_mat("ShibaTan", (228, 136, 44), (255, 224, 162),
                                      spots=[(0.0, 0.0, -0.22, 0.30, (252, 240, 214))])
        m_paw = m_cream
        m_acc = make_velvet_fuzz_mat("RedBandana", (226, 46, 46), (255, 164, 152))
    elif species_idx == 5:
        m_dark = make_velvet_fuzz_mat("DarkCocoa", (46, 28, 22), (104, 78, 68))
        m_coat = make_velvet_fuzz_mat("FoxRusset", (224, 78, 26), (255, 186, 128),
                                      spots=[(0.26, 0.0, -0.14, 0.24, (254, 244, 224))])
        m_paw = m_dark
        m_acc = m_cream
    else:
        m_cream = make_velvet_fuzz_mat("HoneySnout", (236, 202, 156), (255, 232, 198))
        m_coat = make_velvet_fuzz_mat("BearCocoa", (124, 74, 42), (192, 140, 96),
                                      spots=[(0.24, 0.0, -0.06, 0.24, (226, 186, 140))])
        m_paw = m_coat
        m_acc = make_velvet_fuzz_mat("MintBandana", (58, 196, 168), (186, 248, 232))

    walk_bob = abs(math.sin(phase)) * 0.055
    body_yaw = math.sin(phase) * 0.055
    body_roll = math.cos(phase) * 0.052

    torso = add_ellipsoid(None, "Torso", (0.0, 0.0, 0.50 + walk_bob), (0.37, 0.26, 0.27), None, sub=3)
    chest = add_ellipsoid(None, "Chest", (0.18, 0.0, 0.56 + walk_bob), (0.23, 0.22, 0.24), None, sub=3)
    rump = add_ellipsoid(None, "Rump", (-0.21, 0.0, 0.50 + walk_bob), (0.24, 0.24, 0.24), None, sub=3)
    body = remesh_plush_union([torso, chest, rump], "PlushBody", m_coat, voxel_size=0.014)
    body.parent = root
    body.rotation_euler = Euler((body_roll, 0, body_yaw), "XYZ")

    # Cozy neck bandana / fluffy scarf (parented to root so world Z=0.66 lands cleanly on the neck)
    add_ellipsoid(root, "NeckBand", (0.24, 0.0, 0.66 + walk_bob), (0.22, 0.22, 0.072), m_acc, sub=3, rot_deg=(0, 22, 0))

    # 4 legs with alternating diagonal gait
    leg_defs = [
        ("FL", (0.20, -0.145, 0.36), phase),
        ("FR", (0.20,  0.145, 0.36), phase + math.pi),
        ("BL", (-0.22, -0.150, 0.35), phase + math.pi),
        ("BR", (-0.22,  0.150, 0.35), phase),
    ]
    for lname, (hx, hy, hz), lph in leg_defs:
        stride = math.sin(lph) * 0.145
        lift = max(0.0, math.cos(lph)) * 0.105
        add_plush_limb(root, lname, (hx, hy, hz + walk_bob), (hx + stride, hy, 0.058 + lift),
                       0.098, 0.072, m_coat, m_paw)

    # Species-specific plush tail
    sw = math.sin(phase * 1.2) * 0.14
    if species_idx == 4:
        # Curly upright Shiba tail
        tpts = [(-0.40, 0.0, 0.52 + walk_bob), (-0.54, sw * 0.4, 0.68 + walk_bob),
                (-0.48, sw * 0.8, 0.84 + walk_bob), (-0.34, sw * 0.9, 0.78 + walk_bob)]
        add_curved_tube(root, "ShibaTail", tpts, 0.085, m_coat, tip_mat=m_cream)
    elif species_idx == 5:
        # Big fluffy Fox brush tail with white tip
        tpts = [(-0.38, 0.0, 0.48 + walk_bob), (-0.58, sw * 0.6, 0.56 + walk_bob),
                (-0.74, sw * 1.0, 0.72 + walk_bob)]
        add_curved_tube(root, "FoxTail", tpts, 0.125, m_coat, tip_mat=m_cream)
    else:
        # Cute stubby Honey Bear pom-pom tail
        add_ellipsoid(root, "BearTail", (-0.43, sw * 0.3, 0.46 + walk_bob), (0.11, 0.11, 0.11), m_cream, sub=3)

    # Head Pivot
    hp = bpy.data.objects.new("HeadPiv", None)
    scene.collection.objects.link(hp)
    hp.parent = root
    hp.location = (0.31, 0.0, 0.84 + walk_bob * 1.15)
    hp.rotation_euler = Euler((0, math.sin(phase) * 0.035, math.cos(phase) * 0.045), "XYZ")

    hc = add_ellipsoid(None, "Cran", (0, 0, 0), (0.30, 0.32, 0.28), None, sub=3)
    cl = add_ellipsoid(None, "ChL", (0.12, -0.17, -0.06), (0.16, 0.15, 0.14), None, sub=3)
    cr = add_ellipsoid(None, "ChR", (0.12, 0.17, -0.06), (0.16, 0.15, 0.14), None, sub=3)
    mz = add_ellipsoid(None, "Muz", (0.25, 0.0, -0.065), (0.14, 0.14, 0.11), None, sub=3)
    head = remesh_plush_union([hc, cl, cr, mz], "PlushHead", m_coat, voxel_size=0.013)
    head.parent = hp

    # Cream muzzle / cheeks overlay for Shiba & Fox & Bear
    add_ellipsoid(hp, "MuzCream", (0.28, 0.0, -0.08), (0.115, 0.125, 0.095), m_cream, sub=3)
    for sy in (-1, 1):
        add_ellipsoid(hp, f"Blush_{sy}", (0.18, sy * 0.19, -0.07), (0.042, 0.062, 0.038), m_pink, sub=2)
        add_ellipsoid(hp, f"Eye_{sy}", (0.255, sy * 0.125, 0.025), (0.048, 0.052, 0.062), m_eye, sub=3)
        add_ellipsoid(hp, f"Sh1_{sy}", (0.296, sy * 0.112, 0.052), (0.014, 0.015, 0.018), m_shine, sub=2)
        if species_idx == 4:
            # Cute Shiba cream eyebrows
            add_ellipsoid(hp, f"Brow_{sy}", (0.245, sy * 0.115, 0.11), (0.025, 0.040, 0.024), m_cream, sub=2)

        if species_idx == 6:
            # Round Honey Bear ears
            add_ellipsoid(hp, f"BearEar_{sy}", (-0.02, sy * 0.24, 0.24), (0.085, 0.115, 0.115), m_coat, sub=3)
            add_ellipsoid(hp, f"BearEarIn_{sy}", (0.04, sy * 0.24, 0.23), (0.045, 0.068, 0.068), m_cream, sub=2)
        else:
            ear_sc = 1.05 if species_idx == 5 else 0.90
            ear_outer = m_dark if species_idx == 5 else m_coat
            add_plush_cat_ear(hp, f"Ear_{sy}", (-0.02, sy * 0.21, 0.29),
                              (12 * sy, -10, 90), ear_sc, ear_outer, m_pink)

    add_ellipsoid(hp, "Nose", (0.375, 0.0, -0.038), (0.044, 0.050, 0.036), m_nose, sub=2)
    return root


def render_plush_friends():
    for sp in (4, 5, 6):
        for view_name, cam_loc, cam_tgt, ortho_s in [
            ("side",  (1.05, -4.40, 1.38), (0.04, 0.0, 0.65), 1.94),
            ("front", (4.5, 0.0, 1.38),   (0.12, 0.0, 0.68), 1.84),
            ("back",  (-4.5, 0.0, 1.42),  (-0.08, 0.0, 0.68), 1.84),
        ]:
            for f in range(8):
                scene = reset_scene()
                setup_cycles(scene, res_x=256, res_y=256, samples=36, transparent=True, exposure=-0.14)
                setup_diorama_studio_lighting(scene, target=(0, 0, 0.65), scale=1.0, mode="day")
                if view_name == "front":
                    for o in bpy.data.objects:
                        if o.type == "LIGHT" and o.data.type == "AREA":
                            o.location = Vector((-o.location.y, o.location.x, o.location.z))
                elif view_name == "back":
                    for o in bpy.data.objects:
                        if o.type == "LIGHT" and o.data.type == "AREA":
                            o.location = Vector((o.location.y, -o.location.x, o.location.z))

                phase = f * (math.pi * 2.0 / 8.0)
                build_plush_friend(scene, sp, phase)
                add_camera(scene, cam_loc, cam_tgt, ortho=True, ortho_scale=ortho_s)
                scene.render.filepath = os.path.join(PLUSH_RAW, f"cat_v{sp}_{view_name}_f{f}.png")
                bpy.ops.render.render(write_still=True)
            print(f"Rendered 8 frames: cat_v{sp}_{view_name}")


if __name__ == "__main__":
    render_plush_friends()
