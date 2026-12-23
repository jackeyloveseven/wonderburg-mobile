import os
import sys
import numpy as np
from PIL import Image, ImageFilter

_REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(_REPO_ROOT, "assets", "meowburg"))
RAW_PROPS = os.path.join(os.environ["TEMP"], "meow3d_props_v5_raw")


def add_ground_ao(im, rx_frac=0.28, ry=8.5, max_alpha=66):
    w, h = im.size
    bbox = im.getbbox()
    if not bbox:
        return im
    cx = (bbox[0] + bbox[2]) * 0.5
    cy = min(h - ry - 1, bbox[3] - 3.0)
    rx = max(10.0, (bbox[2] - bbox[0]) * rx_frac)

    arr = np.zeros((h, w, 4), dtype=np.float32)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    d2 = ((xx - cx) / rx) ** 2 + ((yy - cy) / ry) ** 2
    a = np.clip(np.exp(-d2 * 2.1) * max_alpha, 0.0, max_alpha)
    arr[:, :, 0] = 28.0
    arr[:, :, 1] = 32.0
    arr[:, :, 2] = 42.0
    arr[:, :, 3] = a
    sh = Image.fromarray(arr.astype(np.uint8), "RGBA")
    return Image.alpha_composite(sh, im)


def build_glow_textures():
    W, H = 64, 32
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    d2 = ((xx - 31.5) / 28.0) ** 2 + ((yy - 15.5) / 13.0) ** 2
    a = np.clip(np.exp(-d2 * 2.4) * 185.0, 0.0, 185.0)
    sh = np.zeros((H, W, 4), dtype=np.float32)
    sh[:, :, 0] = 28.0; sh[:, :, 1] = 32.0; sh[:, :, 2] = 42.0; sh[:, :, 3] = a
    Image.fromarray(sh.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "soft_shadow.png"))

    LW, LH = 256, 192
    yy, xx = np.mgrid[0:LH, 0:LW].astype(np.float32)
    d = np.hypot((xx - (LW * 0.5 - 0.5)) / (LW * 0.48), (yy - (LH * 0.5 - 0.5)) / (LH * 0.48))
    falloff = np.exp(-d * d * 3.2) * np.clip(1.0 - d, 0.0, 1.0)
    lp = np.zeros((LH, LW, 4), dtype=np.float32)
    lp[:, :, 0] = 255.0
    lp[:, :, 1] = 194.0 + 28.0 * falloff
    lp[:, :, 2] = 104.0 + 42.0 * falloff
    lp[:, :, 3] = np.clip(falloff * 158.0, 0.0, 255.0)
    Image.fromarray(lp.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "light_pool_warm.png"))

    GW, GH = 128, 128
    yy, xx = np.mgrid[0:GH, 0:GW].astype(np.float32)
    d = np.hypot((xx - 63.5) / 60.0, (yy - 63.5) / 60.0)
    gfall = np.exp(-d * d * 3.0) * np.clip(1.0 - d, 0.0, 1.0)
    gl = np.zeros((GH, GW, 4), dtype=np.float32)
    gl[:, :, 0] = 255.0; gl[:, :, 1] = 216.0 + 24.0 * gfall; gl[:, :, 2] = 132.0 + 56.0 * gfall
    gl[:, :, 3] = np.clip(gfall * 172.0, 0.0, 255.0)
    gl_im = Image.fromarray(gl.astype(np.uint8), "RGBA")
    gl_im.save(os.path.join(ASSETS_DIR, "house_warm_glow.png"))
    gl_im.save(os.path.join(ASSETS_DIR, "weather_glow.png"))


def main():
    glows_only = "--glows-only" in sys.argv
    trees_only = "--trees" in sys.argv
    if not trees_only:
        build_glow_textures()
    if glows_only:
        print("Saved softened glow textures (--glows-only).")
        return

    foliage_targets = {
        "tree_1": (140, 158, 0.24, 8.0),
        "tree_2": (136, 152, 0.24, 8.0),
        "tree_3": (136, 152, 0.28, 8.5),
        "bush_1": (144, 102, 0.36, 7.5),
    }
    for base, (w, h, rxf, ry) in foliage_targets.items():
        for tag in ("", "_maple", "_snow"):
            src = os.path.join(RAW_PROPS, f"{base}{tag}.png")
            if not os.path.exists(src):
                continue
            im = Image.open(src).convert("RGBA").resize((w, h), Image.LANCZOS)
            im = add_ground_ao(im, rx_frac=rxf, ry=ry, max_alpha=68 if tag != "_snow" else 78)
            im.save(os.path.join(ASSETS_DIR, f"{base}{tag}.png"))
            if base == "tree_1" and tag == "":
                im.save(os.path.join(ASSETS_DIR, "prop_tree.png"))
            print(f"Saved {base}{tag}.png bbox={im.getbbox()}")

    if trees_only:
        return

    resizes = [
        ("prop_pass_arch.png", (128, 96)),
        ("prop_lamp.png", (64, 128)),
        ("prop_lamp_glow.png", (64, 128)),
        ("prop_flowerpot.png", (32, 32)),
        ("prop_lantern_porch.png", (32, 32)),
        ("weather_cloud.png", (256, 112)),
        ("sky_moon.png", (128, 128)),
        ("sign_sale.png", (92, 96)),
        ("spirit_yarn.png", (96, 96)),
    ]
    for fn, sz in resizes:
        src = os.path.join(RAW_PROPS, fn)
        if not os.path.exists(src):
            print("Missing raw prop:", src); continue
        im = Image.open(src).convert("RGBA").resize(sz, Image.LANCZOS)
        if fn == "prop_lamp_glow.png":
            halo = im.filter(ImageFilter.GaussianBlur(radius=3.5))
            im = Image.alpha_composite(halo, im)
        im.save(os.path.join(ASSETS_DIR, fn))
        print("Saved prop:", fn, "bbox=", im.getbbox())


if __name__ == "__main__":
    main()
