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

# Target opaque height for every building sprite. The measured spread used to be
# 83..173px (2.1x) because min(max_w/bw, max_h/bh) only satisfies one axis. Rather
# than fight that, normalise on HEIGHT and cap width separately: buildings that are
# genuinely wide get slightly reduced rather than squashed.
TARGET_H = 150
TARGET_H_RANGE = (128, 168)   # clamp after height normalisation
MAX_W = 150                   # allow the wide shop models to keep their height

# Buildings whose source art ships with cold (blue/violet) hues that clash with the
# warm-orange town palette. Their cold pixels get rotated to 32 degrees.
COLD_HUE_FIX = {"shop_temple", "house_2", "house_6", "shop_garden"}


def strip_baked_shadow(canvas):
    """Remove the flat elliptical shadow that postprocess used to bake into every
    sprite (14 rows, centre x=133, RGB 28/32/42, max alpha 69). Measured identical
    across all 10 buildings -- it was a stretched template, not a rendered shadow,
    and it sat 14px below the real ground line, which polluted the y=203 anchor.
    Shadows are drawn by the engine from soft_shadow.png instead."""
    arr = np.array(canvas, dtype=np.float32)
    alpha = arr[:, :, 3]
    solid_rows = np.where((alpha >= 128).any(axis=1))[0]
    if len(solid_rows) == 0:
        return canvas
    ground = int(solid_rows[-1])
    # Anything below the solid ground line is the baked ellipse; drop it.
    arr[ground + 1:, :, 3] = 0.0
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA")


def shift_cold_hues(canvas, target_hue=32.0, sat_boost=1.12, hue_window=(100.0, 275.0)):
    """Rotate cold (blue/violet) hues toward the warm palette.

    KayKit's five colour families all ship a byte-identical atlas, so the blue roof on
    building_church_blue comes from where the model's UVs land in that shared atlas --
    swapping the image cannot change it. This repaints the rendered pixels instead:
    anything in the cold hue window gets rotated to target_hue while keeping its
    lightness, which preserves all the shading and detail.
    """
    arr = np.array(canvas, dtype=np.float32)
    rgb = arr[:, :, :3] / 255.0
    mx = rgb.max(axis=2)
    mn = rgb.min(axis=2)
    delta = mx - mn
    sat = np.where(mx > 1e-6, delta / np.maximum(mx, 1e-6), 0.0)
    # hue in degrees
    r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
    hue = np.zeros_like(mx)
    nz = delta > 1e-6
    idx = nz & (mx == r)
    hue[idx] = (60.0 * ((g[idx] - b[idx]) / delta[idx])) % 360.0
    idx = nz & (mx == g)
    hue[idx] = 60.0 * ((b[idx] - r[idx]) / delta[idx]) + 120.0
    idx = nz & (mx == b)
    hue[idx] = 60.0 * ((r[idx] - g[idx]) / delta[idx]) + 240.0

    lo, hi = hue_window
    mask = nz & (hue >= lo) & (hue <= hi) & (sat > 0.10)
    if not mask.any():
        return canvas

    # HSL round-trip for the masked pixels only.
    out = arr.copy()
    hh = hue[mask] / 360.0
    ss = np.clip(sat[mask] * sat_boost, 0.0, 1.0)
    ll = ((mx[mask] + mn[mask]) * 0.5)
    nh = np.full_like(hh, target_hue / 360.0)
    # hsl -> rgb
    q = np.where(ll < 0.5, ll * (1.0 + ss), ll + ss - ll * ss)
    p = 2.0 * ll - q
    def _h2c(t):
        t = np.mod(t, 1.0)
        return np.where(t < 1.0 / 6.0, p + (q - p) * 6.0 * t,
               np.where(t < 0.5, q,
               np.where(t < 2.0 / 3.0, p + (q - p) * (2.0 / 3.0 - t) * 6.0, p)))
    nr = _h2c(nh + 1.0 / 3.0)
    ng = _h2c(nh)
    nb = _h2c(nh - 1.0 / 3.0)
    out[:, :, 0][mask] = np.clip(nr * 255.0, 0, 255)
    out[:, :, 1][mask] = np.clip(ng * 255.0, 0, 255)
    out[:, :, 2][mask] = np.clip(nb * 255.0, 0, 255)
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGBA")


def add_outline(canvas, width=1, darken=0.92):
    """Add an inner 1px outline tinted from the sprite's own local colour.

    Measured contrast against meadow/slab backgrounds was as low as 3.1 (shop_workshop
    on slab) because the art has no outline at all -- edge-vs-interior value delta was
    -0.06..+0.002, i.e. no dark line anywhere. An inner outline keeps the silhouette
    size (and therefore the anchor) unchanged.

    darken=0.92 keeps the edge/interior luminance ratio around 0.75: the original art
    already sat at 0.87 (soft, anti-aliased edges), so anything below ~0.6 reads as a
    dirty black fringe rather than a drawn outline."""
    arr = np.array(canvas, dtype=np.float32)
    alpha = arr[:, :, 3]
    solid = alpha >= 128
    if not solid.any():
        return canvas
    # Edge = solid pixel with at least one non-solid 4-neighbour.
    pad = np.pad(solid, 1, constant_values=False)
    interior = (pad[1:-1, 1:-1] & pad[:-2, 1:-1] & pad[2:, 1:-1] &
                pad[1:-1, :-2] & pad[1:-1, 2:])
    edge = solid & ~interior
    if width > 1:
        for _ in range(width - 1):
            p = np.pad(edge, 1, constant_values=False)
            edge = (p[1:-1, 1:-1] | p[:-2, 1:-1] | p[2:, 1:-1] |
                    p[1:-1, :-2] | p[1:-1, 2:]) & solid
    rgb = arr[:, :, :3]
    # Local tint: average colour of the solid neighbourhood, darkened. Using a fixed
    # black would look grubby on the pastel palette.
    k = np.ones((3, 3), dtype=np.float32) / 9.0
    local = np.stack([
        np.convolve(rgb[:, :, c].ravel(), k.ravel(), mode="same").reshape(rgb.shape[:2])
        for c in range(3)
    ], axis=-1)
    out = rgb.copy()
    out[edge] = local[edge] * darken
    arr[:, :, :3] = np.clip(out, 0, 255)
    arr[edge, 3] = np.maximum(arr[edge, 3], 235)
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA")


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

    # Normalise on HEIGHT, then clamp width. The previous min(max_w/bw, max_h/bh)
    # silently satisfied only the tighter axis, which is why the shipped sprites had a
    # 2.1x height spread (83..173px) even though every entry had a target.
    is_plot = name in ("plot_empty", "plot_empty_snow", "plot_scaffold")
    want_h = max_h if is_plot else TARGET_H
    sc = want_h / max(1, bh)
    nw = max(1, int(round(bw * sc)))
    nh = max(1, int(round(bh * sc)))
    # Cap width so a very wide model does not overflow the plot footprint.
    w_cap = max_w if is_plot else MAX_W
    if nw > w_cap:
        sc2 = w_cap / max(1, nw)
        nw = w_cap
        nh = max(1, int(round(nh * sc2)))
    if not is_plot:
        nh = int(max(TARGET_H_RANGE[0], min(TARGET_H_RANGE[1], nh)))
        sc_h = nh / max(1, (y1 - y0))
        nw = max(1, int(round(bw * sc_h)))
        if nw > MAX_W:
            nw = MAX_W
            nh = max(1, int(round((y1 - y0) * (nw / max(1, bw)))))

    # Downscale through premultiplied alpha. Straight-alpha LANCZOS pulls the RGB of
    # transparent neighbours (which render as near-black in a film-transparent pass)
    # into the edge pixels, producing a dark fringe.
    crop_day = im.crop(bbox).convert("RGBa").resize((nw, nh), Image.LANCZOS).convert("RGBA")
    ox = int(round(128.0 - nw * 0.5))
    oy = int(round(base_y - nh))

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    canvas.paste(crop_day, (ox, oy), crop_day)

    if name in ("plot_empty", "plot_empty_snow"):
        canvas = feather_plot_pad(canvas)
    else:
        # No baked shadow: it was a stretched template shared by all 10 sprites and sat
        # below the real ground line. The engine draws soft_shadow.png instead.
        canvas = strip_baked_shadow(canvas)
        if name in COLD_HUE_FIX:
            canvas = shift_cold_hues(canvas)
        canvas = add_outline(canvas, width=1, darken=0.92)

    out_day = os.path.join(ASSETS_DIR, f"{name}.png")
    canvas.save(out_day)
    print(f"Saved {name}.png bbox={canvas.getbbox()} size={nw}x{nh}")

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





