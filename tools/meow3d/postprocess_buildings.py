import os
import sys
import numpy as np
from PIL import Image, ImageFilter

_REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(_REPO_ROOT, "assets", "meowburg"))
RAW_BLDG = os.path.join(os.environ["TEMP"], "meow3d_bldg_v5_raw")

TARGETS = {
    "plot_empty":      (102, 74,  204, False),
    "plot_empty_snow": (102, 74,  204, False),
    "plot_scaffold":   (126, 166, 204, False),
    "house_1":         (112, 134, 204, True),
    "house_2":         (110, 140, 204, True),
    "house_3":         (112, 162, 204, True),
    "house_4":         (114, 144, 204, True),
    "house_5":         (116, 174, 204, True),
    "house_6":         (120, 176, 204, True),
    "shop_workshop":   (116, 144, 204, True),
    "shop_garden":     (112, 142, 204, True),
    "shop_temple":     (108, 178, 204, True),
    "shop_special":    (118, 136, 204, True),
}


def feather_plot_pad(canvas):
    """Feather the outer edge of the low empty-plot disc pad so it blends organically onto meadow/snow (NO sharp sticker outline!)"""
    arr = np.array(canvas, dtype=np.float32)
    yy, xx = np.mgrid[0:256, 0:256].astype(np.float32)
    # Keep wooden stakes & plaque 100% opaque above y=166; gently fade low flat ground disc below y=164 radially!
    d = np.hypot((xx - 128.0) / 48.0, (yy - 180.0) / 22.0)
    pad_fade = np.clip(1.0 - np.clip((d - 0.56) / 0.44, 0.0, 1.0), 0.0, 1.0) ** 1.4
    low_mask = np.clip((yy - 160.0) / 8.0, 0.0, 1.0)
    # Only attenuate pixels that look like turf/snow ground pad (not brown wooden stake feet around corners)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
    is_wood = (r > g + 16) & (r > b + 28)
    att = np.where(is_wood, 1.0, 1.0 - low_mask * (1.0 - 0.16 * pad_fade))
    arr[:, :, 3] = np.clip(a * att, 0.0, 255.0)
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def add_soft_contact_shadow(canvas, cx, cy, rx, ry, max_alpha=86):
    arr = np.zeros((256, 256, 4), dtype=np.float32)
    yy, xx = np.mgrid[0:256, 0:256].astype(np.float32)
    d2 = ((xx - (cx + 5.0)) / max(1.0, rx)) ** 2 + ((yy - (cy + 2.0)) / max(1.0, ry)) ** 2
    a = np.clip(np.exp(-d2 * 2.15) * max_alpha, 0.0, max_alpha)
    arr[:, :, 0] = 28.0
    arr[:, :, 1] = 32.0
    arr[:, :, 2] = 42.0
    arr[:, :, 3] = a
    sh = Image.fromarray(arr.astype(np.uint8), "RGBA")
    return Image.alpha_composite(sh, canvas)


def process_one(name, max_w, max_h, base_y, has_glow):
    day_p = os.path.join(RAW_BLDG, f"{name}_day.png")
    if not os.path.exists(day_p):
        print("MISSING:", day_p)
        return
    im = Image.open(day_p).convert("RGBA")
    bbox = im.getbbox()
    if not bbox:
        print("EMPTY:", day_p)
        return

    x0, y0, x1, y1 = bbox
    bw, bh = x1 - x0, y1 - y0
    sc = min(max_w / max(1, bw), max_h / max(1, bh))
    nw = max(1, int(round(bw * sc)))
    nh = max(1, int(round(bh * sc)))

    crop_day = im.crop(bbox).resize((nw, nh), Image.LANCZOS)
    ox = int(round(128.0 - nw * 0.5))
    oy = int(round(base_y - nh))

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    canvas.paste(crop_day, (ox, oy), crop_day)

    if name in ("plot_empty", "plot_empty_snow"):
        canvas = feather_plot_pad(canvas)
    else:
        canvas = add_soft_contact_shadow(canvas, 128.0, base_y - 6.0, nw * 0.44, 12.5, max_alpha=86)

    out_day = os.path.join(ASSETS_DIR, f"{name}.png")
    canvas.save(out_day)
    print(f"Saved {name}.png bbox={canvas.getbbox()}")

    glow_p = os.path.join(RAW_BLDG, f"{name}_glow.png")
    if has_glow and os.path.exists(glow_p):
        gim = Image.open(glow_p).convert("RGBA")
        crop_g = gim.crop(bbox).resize((nw, nh), Image.LANCZOS)
        g_canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
        g_canvas.paste(crop_g, (ox, oy), crop_g)
        halo = g_canvas.filter(ImageFilter.GaussianBlur(radius=3.5))
        h_arr = np.array(halo, dtype=np.float32)
        h_arr[:, :, 3] *= 0.60
        halo_soft = Image.fromarray(np.clip(h_arr, 0, 255).astype(np.uint8), "RGBA")
        g_final = Image.alpha_composite(halo_soft, g_canvas)
        g_final.save(os.path.join(ASSETS_DIR, f"{name}_glow.png"))
        print(f"  Saved {name}_glow.png bbox={g_final.getbbox()}")


if __name__ == "__main__":
    only = [a for a in sys.argv[1:] if not a.startswith("-")]
    for nm, (mw, mh, by, hg) in TARGETS.items():
        if only and nm not in only:
            continue
        process_one(nm, mw, mh, by, hg)
