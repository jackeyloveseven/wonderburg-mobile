import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Euler, Matrix
import numpy as np

_REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(_REPO_ROOT, "assets", "meowburg"))
_PERSISTENT_CC0 = os.path.abspath(os.path.join(_REPO_ROOT, "..", "wonderburg-assets-cc0"))
_TEMP_CC0 = os.path.join(os.environ.get("TEMP", "."), "meowburg_3d_assets")
CC0_DIR = os.environ.get("MEOW_CC0_DIR") or (_PERSISTENT_CC0 if os.path.isdir(_PERSISTENT_CC0) else _TEMP_CC0)
PH_HDRI = os.path.join(CC0_DIR, "polyhaven", "hdri")
PH_TEX = os.path.join(CC0_DIR, "polyhaven", "tex")
KAY_DIR = os.path.join(CC0_DIR, "kaykit")
QUAT_DIR = os.path.join(CC0_DIR, "quaternius")


def srgb_to_linear(rgb):
    out = []
    for c in rgb[:3]:
        v = c / 255.0 if c > 1.0 else float(c)
        if v <= 0.04045:
            out.append(v / 12.92)
        else:
            out.append(((v + 0.055) / 1.055) ** 2.4)
    return (out[0], out[1], out[2], 1.0)


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    return bpy.context.scene


def setup_cycles(scene, res_x=512, res_y=512, samples=64, transparent=True,
                 exposure=0.05, look="AgX - Medium High Contrast"):
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for dt in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = dt
            prefs.get_devices()
            gpu_devs = [d for d in prefs.devices if d.type == dt]
            if gpu_devs:
                for d in prefs.devices:
                    d.use = (d.type == dt)
                break
        except Exception:
            pass
    scene.cycles.device = "GPU"
    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.012
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 3
    scene.cycles.transmission_bounces = 4
    scene.cycles.transparent_max_bounces = 6

    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = transparent
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA" if transparent else "RGB"
    scene.render.image_settings.color_depth = "8"

    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = look
    except Exception:
        scene.view_settings.look = "AgX - Base Contrast"
    scene.view_settings.exposure = exposure


def setup_hdri_world(scene, hdri_name="autumn_meadow_1k.hdr", strength=0.82, rot_z_deg=25.0):
    if not scene.world:
        scene.world = bpy.data.worlds.new("World")
    w = scene.world
    w.use_nodes = True
    nt = w.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    bg.inputs["Strength"].default_value = strength

    hp = os.path.join(PH_HDRI, hdri_name)
    if os.path.exists(hp):
        tc = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Rotation"].default_value = (0.0, 0.0, math.radians(rot_z_deg))
        env = nt.nodes.new("ShaderNodeTexEnvironment")
        env.image = bpy.data.images.load(hp, check_existing=True)
        nt.links.new(tc.outputs["Generated"], mp.inputs["Vector"])
        nt.links.new(mp.outputs["Vector"], env.inputs["Vector"])
        nt.links.new(env.outputs["Color"], bg.inputs["Color"])
    else:
        bg.inputs["Color"].default_value = srgb_to_linear((190, 224, 255))
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])


def setup_solid_world(scene, top_rgb=(172, 218, 255), bot_rgb=(255, 240, 214), strength=0.8):
    if not scene.world:
        scene.world = bpy.data.worlds.new("World")
    w = scene.world
    w.use_nodes = True
    nt = w.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    bg.inputs["Strength"].default_value = strength
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.0
    ramp.color_ramp.elements[0].color = srgb_to_linear(bot_rgb)
    ramp.color_ramp.elements[1].position = 0.72
    ramp.color_ramp.elements[1].color = srgb_to_linear(top_rgb)
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Z"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bg.inputs["Color"])
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])


def add_sun(scene, name="SunKey", rot_deg=(48.0, -16.0, -34.0), energy=3.0,
            angle_deg=11.0, color_rgb=(255, 242, 216)):
    ld = bpy.data.lights.new(name, type="SUN")
    ld.energy = energy
    ld.angle = math.radians(angle_deg)
    ld.color = srgb_to_linear(color_rgb)[:3]
    lo = bpy.data.objects.new(name, ld)
    scene.collection.objects.link(lo)
    lo.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    return lo


def add_area_light(scene, name, loc, target, energy, size, color_rgb=(255, 248, 232)):
    ld = bpy.data.lights.new(name, type="AREA")
    ld.energy = energy
    ld.size = size
    ld.color = srgb_to_linear(color_rgb)[:3]
    lo = bpy.data.objects.new(name, ld)
    scene.collection.objects.link(lo)
    lo.location = Vector(loc)
    direction = Vector(target) - lo.location
    lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    return lo


def add_point_light(scene, name, loc, energy, radius=0.18, color_rgb=(255, 196, 102)):
    ld = bpy.data.lights.new(name, type="POINT")
    ld.energy = energy
    ld.shadow_soft_size = radius
    ld.color = srgb_to_linear(color_rgb)[:3]
    lo = bpy.data.objects.new(name, ld)
    scene.collection.objects.link(lo)
    lo.location = Vector(loc)
    return lo


def setup_diorama_studio_lighting(scene, target=(0, 0, 0.7), scale=1.0, mode="day"):
    if mode == "night":
        setup_hdri_world(scene, "blaubeuren_night_1k.hdr", strength=0.72, rot_z_deg=45.0)
        add_sun(scene, "MoonSun", rot_deg=(46.0, -18.0, -32.0), energy=1.35, angle_deg=14.0, color_rgb=(156, 198, 255))
        add_area_light(scene, "NightRim", (3.8 * scale, 4.8 * scale, 4.5 * scale), target,
                       energy=120.0 * (scale ** 2), size=3.5 * scale, color_rgb=(132, 186, 255))
    elif mode == "maple":
        setup_hdri_world(scene, "belfast_sunset_1k.hdr", strength=0.78, rot_z_deg=20.0)
        add_sun(scene, "SunsetKey", rot_deg=(54.0, -14.0, -38.0), energy=2.8, angle_deg=10.0, color_rgb=(255, 224, 178))
        add_area_light(scene, "SkyFill", (4.5 * scale, -3.5 * scale, 4.0 * scale), target,
                       energy=95.0 * (scale ** 2), size=6.0 * scale, color_rgb=(196, 206, 255))
    else:
        setup_hdri_world(scene, "autumn_meadow_1k.hdr", strength=0.82, rot_z_deg=35.0)
        add_sun(scene, "SunKey", rot_deg=(47.0, -16.0, -32.0), energy=3.05, angle_deg=11.0, color_rgb=(255, 244, 218))
        add_area_light(scene, "CoolFill", (5.2 * scale, -3.2 * scale, 4.2 * scale), target,
                       energy=85.0 * (scale ** 2), size=6.0 * scale, color_rgb=(188, 224, 255))
        add_area_light(scene, "WarmRim", (3.6 * scale, 5.2 * scale, 4.8 * scale), target,
                       energy=115.0 * (scale ** 2), size=3.8 * scale, color_rgb=(255, 236, 196))


def _find_tex_file(pack_name, suffix):
    d = os.path.join(PH_TEX, pack_name)
    if not os.path.isdir(d):
        return None
    for fn in os.listdir(d):
        if suffix in fn.lower() and fn.lower().endswith((".jpg", ".png")):
            return os.path.join(d, fn)
    return None


def make_tactile_mat(name, rgb, roughness=0.52, sss=0.16, spec=0.48, coat=0.0, coat_rough=0.25,
                     sheen=0.10, sheen_tint=(1.0, 1.0, 1.0, 1.0), metallic=0.0,
                     ao_dark=0.66, ao_dist=0.35, ph_pack=None, tex_scale=2.2,
                     tex_tint_mix=0.20, normal_str=0.35, bump_amp=0.025, bump_scale=16.0,
                     emit_rgb=None, emit_str=0.0, alpha=1.0, transmission=0.0, ior=1.45):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")

    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["IOR"].default_value = ior
    bsdf.inputs["Specular IOR Level"].default_value = spec
    bsdf.inputs["Subsurface Weight"].default_value = sss
    bsdf.inputs["Subsurface Scale"].default_value = 0.035
    bsdf.inputs["Subsurface Radius"].default_value = (1.0, 0.85, 0.7)
    bsdf.inputs["Coat Weight"].default_value = coat
    bsdf.inputs["Coat Roughness"].default_value = coat_rough
    bsdf.inputs["Sheen Weight"].default_value = sheen
    bsdf.inputs["Sheen Roughness"].default_value = 0.55
    bsdf.inputs["Sheen Tint"].default_value = sheen_tint
    bsdf.inputs["Alpha"].default_value = alpha
    bsdf.inputs["Transmission Weight"].default_value = transmission
    if emit_rgb is not None and emit_str > 0.0:
        bsdf.inputs["Emission Color"].default_value = srgb_to_linear(emit_rgb)
        bsdf.inputs["Emission Strength"].default_value = emit_str

    lin = srgb_to_linear(rgb)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (tex_scale, tex_scale, tex_scale)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])

    diff_path = _find_tex_file(ph_pack, "_diff_") if ph_pack else None
    nor_path = _find_tex_file(ph_pack, "_nor_") if ph_pack else None
    if diff_path:
        t_diff = nt.nodes.new("ShaderNodeTexImage")
        t_diff.image = bpy.data.images.load(diff_path, check_existing=True)
        t_diff.projection = "BOX"
        t_diff.projection_blend = 0.25
        nt.links.new(mp.outputs["Vector"], t_diff.inputs["Vector"])
        mix_t = nt.nodes.new("ShaderNodeMix")
        mix_t.data_type = "RGBA"
        mix_t.blend_type = "MULTIPLY"
        mix_t.inputs["Factor"].default_value = tex_tint_mix
        mix_t.inputs[6].default_value = lin
        nt.links.new(t_diff.outputs["Color"], mix_t.inputs[7])
        base_col_sock = mix_t.outputs[2]
    else:
        val_rgb = nt.nodes.new("ShaderNodeRGB")
        val_rgb.outputs[0].default_value = lin
        base_col_sock = val_rgb.outputs[0]

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 16
    ao.inputs["Distance"].default_value = ao_dist
    nt.links.new(base_col_sock, ao.inputs["Color"])

    ao_dark_col = nt.nodes.new("ShaderNodeMix")
    ao_dark_col.data_type = "RGBA"
    ao_dark_col.blend_type = "MULTIPLY"
    ao_dark_col.inputs["Factor"].default_value = 1.0
    ao_ramp = nt.nodes.new("ShaderNodeValToRGB")
    ao_ramp.color_ramp.elements[0].position = 0.08
    ao_ramp.color_ramp.elements[0].color = (ao_dark, ao_dark * 0.96, ao_dark * 0.92, 1.0)
    ao_ramp.color_ramp.elements[1].position = 0.92
    ao_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], ao_ramp.inputs["Fac"])
    nt.links.new(base_col_sock, ao_dark_col.inputs[6])
    nt.links.new(ao_ramp.outputs["Color"], ao_dark_col.inputs[7])
    nt.links.new(ao_dark_col.outputs[2], bsdf.inputs["Base Color"])

    if nor_path and normal_str > 0.001:
        t_nor = nt.nodes.new("ShaderNodeTexImage")
        t_nor.image = bpy.data.images.load(nor_path, check_existing=True)
        t_nor.image.colorspace_settings.name = "Non-Color"
        t_nor.projection = "BOX"
        t_nor.projection_blend = 0.25
        nt.links.new(mp.outputs["Vector"], t_nor.inputs["Vector"])
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.inputs["Strength"].default_value = normal_str
        nt.links.new(t_nor.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    elif bump_amp > 0.001:
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = bump_scale
        noise.inputs["Detail"].default_value = 4.0
        noise.inputs["Roughness"].default_value = 0.55
        bump = nt.nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = bump_amp
        bump.inputs["Distance"].default_value = 0.02
        nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def upgrade_cc0_textured_mat(mat, saturation=1.18, value_gain=1.12, roughness=0.52,
                             sss=0.14, coat=0.06, ao_dark=0.66, ao_dist=0.35,
                             ph_normal_pack=None, normal_str=0.22, tex_scale=2.5):
    if not mat or not mat.use_nodes:
        return
    nt = mat.node_tree
    bsdf = None
    for n in nt.nodes:
        if n.type == "BSDF_PRINCIPLED":
            bsdf = n
            break
    if not bsdf:
        return

    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Subsurface Weight"].default_value = sss
    bsdf.inputs["Subsurface Scale"].default_value = 0.03
    bsdf.inputs["Coat Weight"].default_value = coat
    bsdf.inputs["Coat Roughness"].default_value = 0.30
    bsdf.inputs["Specular IOR Level"].default_value = 0.45

    base_inp = bsdf.inputs["Base Color"]
    hsv = nt.nodes.new("ShaderNodeHueSaturation")
    hsv.inputs["Saturation"].default_value = saturation
    hsv.inputs["Value"].default_value = value_gain
    if base_inp.is_linked:
        src_sock = base_inp.links[0].from_socket
        nt.links.remove(base_inp.links[0])
        nt.links.new(src_sock, hsv.inputs["Color"])
    else:
        hsv.inputs["Color"].default_value = tuple(base_inp.default_value)

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 16
    ao.inputs["Distance"].default_value = ao_dist
    ao_ramp = nt.nodes.new("ShaderNodeValToRGB")
    ao_ramp.color_ramp.elements[0].position = 0.08
    ao_ramp.color_ramp.elements[0].color = (ao_dark, ao_dark * 0.96, ao_dark * 0.92, 1.0)
    ao_ramp.color_ramp.elements[1].position = 0.90
    ao_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], ao_ramp.inputs["Fac"])

    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 1.0
    nt.links.new(hsv.outputs["Color"], mix_ao.inputs[6])
    nt.links.new(ao_ramp.outputs["Color"], mix_ao.inputs[7])
    nt.links.new(mix_ao.outputs[2], base_inp)

    if ph_normal_pack and not bsdf.inputs["Normal"].is_linked:
        nor_path = _find_tex_file(ph_normal_pack, "_nor_")
        if nor_path:
            tc = nt.nodes.new("ShaderNodeTexCoord")
            mp = nt.nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (tex_scale, tex_scale, tex_scale)
            t_nor = nt.nodes.new("ShaderNodeTexImage")
            t_nor.image = bpy.data.images.load(nor_path, check_existing=True)
            t_nor.image.colorspace_settings.name = "Non-Color"
            t_nor.projection = "BOX"
            t_nor.projection_blend = 0.25
            nmap = nt.nodes.new("ShaderNodeNormalMap")
            nmap.inputs["Strength"].default_value = normal_str
            nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
            nt.links.new(mp.outputs["Vector"], t_nor.inputs["Vector"])
            nt.links.new(t_nor.outputs["Color"], nmap.inputs["Color"])
            nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])


def upgrade_kaykit_nature_mat(mat, mode="day", maple_hue=0.40, snow_thresh=0.30, is_far=False):
    """
    Upgrade KayKit Forest / Medieval-Hexagon foliage materials with:
    - Greenness mask (G > R) so trunks stay warm cocoa wood while canopies shift seasonally!
    - Real 3D World-Normal Snow Accumulation on upward surfaces in snow mode!
    - Smooth Party-Animals plush clay subsurface scattering + soft AO crevices!
    """
    if not mat or not mat.use_nodes:
        return
    nt = mat.node_tree
    bsdf = None
    for n in nt.nodes:
        if n.type == "BSDF_PRINCIPLED":
            bsdf = n
            break
    if not bsdf:
        return

    bsdf.inputs["Roughness"].default_value = 0.84 if mode != "snow" else 0.72
    bsdf.inputs["Subsurface Weight"].default_value = 0.24
    bsdf.inputs["Subsurface Scale"].default_value = 0.035
    bsdf.inputs["Coat Weight"].default_value = 0.0
    bsdf.inputs["Coat Roughness"].default_value = 0.28
    bsdf.inputs["Specular IOR Level"].default_value = 0.14
    bsdf.inputs["Sheen Weight"].default_value = 0.38

    base_inp = bsdf.inputs["Base Color"]
    if base_inp.is_linked:
        orig_col = base_inp.links[0].from_socket
        nt.links.remove(base_inp.links[0])
    else:
        rgb_n = nt.nodes.new("ShaderNodeRGB")
        rgb_n.outputs[0].default_value = tuple(base_inp.default_value)
        orig_col = rgb_n.outputs[0]

    # Detect green foliage pixels (G - R > 0.02) vs warm wood trunk (R >= G)
    sep_rgb = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(orig_col, sep_rgb.inputs["Color"])
    sub_gr = nt.nodes.new("ShaderNodeMath")
    sub_gr.operation = "SUBTRACT"
    nt.links.new(sep_rgb.outputs["Green"], sub_gr.inputs[0])
    nt.links.new(sep_rgb.outputs["Red"], sub_gr.inputs[1])
    leaf_mask = nt.nodes.new("ShaderNodeValToRGB")
    leaf_mask.color_ramp.elements[0].position = 0.005
    leaf_mask.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
    leaf_mask.color_ramp.elements[1].position = 0.055
    leaf_mask.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(sub_gr.outputs["Value"], leaf_mask.inputs["Fac"])

    # Seasonal leaf re-coloring
    leaf_hsv = nt.nodes.new("ShaderNodeHueSaturation")
    nt.links.new(orig_col, leaf_hsv.inputs["Color"])
    leaf_out = leaf_hsv.outputs["Color"]
    if mode == "maple":
        # Shift lush emerald green -> vivid autumn tangerine / honey-gold / burnt coral!
        leaf_hsv.inputs["Hue"].default_value = maple_hue - 0.14
        leaf_hsv.inputs["Saturation"].default_value = 1.25
        leaf_hsv.inputs["Value"].default_value = 1.12 * (0.94 if is_far else 1.0)
        mix_aut = nt.nodes.new("ShaderNodeMix")
        mix_aut.data_type = "RGBA"
        mix_aut.inputs["Factor"].default_value = 0.42
        aut_rgb = (238, 124, 42) if maple_hue < 0.355 else (244, 166, 48)
        mix_aut.inputs[7].default_value = srgb_to_linear(aut_rgb)
        nt.links.new(leaf_hsv.outputs["Color"], mix_aut.inputs[6])
        leaf_out = mix_aut.outputs[2]
    elif mode == "snow":
        # Frosty cool spruce-teal beneath snow blanket
        leaf_hsv.inputs["Hue"].default_value = 0.54
        leaf_hsv.inputs["Saturation"].default_value = 0.85
        leaf_hsv.inputs["Value"].default_value = 0.78
    elif mode == "night":
        leaf_hsv.inputs["Hue"].default_value = 0.53
        leaf_hsv.inputs["Saturation"].default_value = 0.62
        leaf_hsv.inputs["Value"].default_value = 0.36
    else:
        leaf_hsv.inputs["Hue"].default_value = 0.50
        leaf_hsv.inputs["Saturation"].default_value = 1.16
        leaf_hsv.inputs["Value"].default_value = 1.08 * (0.94 if is_far else 1.0)

    # Trunk stays rich warm clay-wood (darkened gently at night)
    trunk_hsv = nt.nodes.new("ShaderNodeHueSaturation")
    nt.links.new(orig_col, trunk_hsv.inputs["Color"])
    trunk_hsv.inputs["Saturation"].default_value = 1.02 if mode != "night" else 0.65
    trunk_hsv.inputs["Value"].default_value = 0.96 if mode != "night" else 0.38

    mix_lt = nt.nodes.new("ShaderNodeMix")
    mix_lt.data_type = "RGBA"
    nt.links.new(leaf_mask.outputs["Color"], mix_lt.inputs["Factor"])
    nt.links.new(trunk_hsv.outputs["Color"], mix_lt.inputs[6])
    nt.links.new(leaf_out, mix_lt.inputs[7])
    col_sock = mix_lt.outputs[2]

    # World-normal snow accumulation on upward-facing foliage surfaces!
    if mode == "snow":
        geom = nt.nodes.new("ShaderNodeNewGeometry")
        sep_n = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(geom.outputs["Normal"], sep_n.inputs["Vector"])
        sn_ramp = nt.nodes.new("ShaderNodeValToRGB")
        sn_ramp.color_ramp.elements[0].position = max(0.05, snow_thresh - 0.14)
        sn_ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        sn_ramp.color_ramp.elements[1].position = min(0.95, snow_thresh + 0.14)
        sn_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(sep_n.outputs["Z"], sn_ramp.inputs["Fac"])

        # Restrict snow cap mainly to canopy & upper curves (not undersides of trunks)
        mul_sn = nt.nodes.new("ShaderNodeMath")
        mul_sn.operation = "MULTIPLY"
        nt.links.new(sn_ramp.outputs["Color"], mul_sn.inputs[0])
        nt.links.new(leaf_mask.outputs["Color"], mul_sn.inputs[1])

        mix_sn = nt.nodes.new("ShaderNodeMix")
        mix_sn.data_type = "RGBA"
        mix_sn.inputs[7].default_value = srgb_to_linear((234, 244, 255))
        nt.links.new(mul_sn.outputs["Value"], mix_sn.inputs["Factor"])
        nt.links.new(col_sock, mix_sn.inputs[6])
        col_sock = mix_sn.outputs[2]

    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 16
    ao.inputs["Distance"].default_value = 0.45
    ao_ramp = nt.nodes.new("ShaderNodeValToRGB")
    ao_ramp.color_ramp.elements[0].position = 0.08
    ao_dark = 0.68 if mode == "snow" else 0.60
    ao_ramp.color_ramp.elements[0].color = (ao_dark, ao_dark * 0.96, ao_dark * 0.94, 1.0)
    ao_ramp.color_ramp.elements[1].position = 0.90
    ao_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], ao_ramp.inputs["Fac"])

    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 1.0
    nt.links.new(col_sock, mix_ao.inputs[6])
    nt.links.new(ao_ramp.outputs["Color"], mix_ao.inputs[7])
    nt.links.new(mix_ao.outputs[2], base_inp)


def make_holdout_mat(name="HoldoutMat"):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    ho = nt.nodes.new("ShaderNodeHoldout")
    nt.links.new(ho.outputs["Holdout"], out.inputs["Surface"])
    return mat


def add_camera(scene, loc, target, ortho=True, ortho_scale=3.0, lens=45.0):
    cd = bpy.data.cameras.new("Cam")
    if ortho:
        cd.type = "ORTHO"
        cd.ortho_scale = ortho_scale
    else:
        cd.type = "PERSP"
        cd.lens = lens
    co = bpy.data.objects.new("Cam", cd)
    scene.collection.objects.link(co)
    co.location = Vector(loc)
    direction = Vector(target) - co.location
    co.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = co
    return co


def import_gltf_pack(rel_path, parent=None, loc=(0, 0, 0), rot_deg=(0, 0, 0), scale=(1, 1, 1)):
    fp = rel_path if os.path.isabs(rel_path) else os.path.join(CC0_DIR, rel_path)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=fp)
    added = [o for o in bpy.data.objects if o not in before]
    roots = [o for o in added if o.parent is None]
    meshes = [o for o in added if o.type == "MESH"]
    holder = bpy.data.objects.new(os.path.basename(fp), None)
    bpy.context.scene.collection.objects.link(holder)
    for r in roots:
        r.parent = holder
    if parent is not None:
        holder.parent = parent
    holder.location = Vector(loc)
    holder.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    holder.scale = Vector(scale)
    bpy.context.view_layer.update()
    return holder, meshes


def smooth_bevel(obj, bevel_w=0.015, bevel_segs=2, subsurf=0):
    if obj.type != "MESH":
        return
    for p in obj.data.polygons:
        p.use_smooth = True
    if bevel_w > 0.0:
        bv = obj.modifiers.new("Bevel", "BEVEL")
        bv.width = bevel_w
        bv.segments = bevel_segs
        bv.limit_method = "ANGLE"
        bv.angle_limit = math.radians(32.0)
        bv.harden_normals = False
    if subsurf > 0:
        ss = obj.modifiers.new("Subsurf", "SUBSURF")
        ss.levels = subsurf
        ss.render_levels = subsurf
