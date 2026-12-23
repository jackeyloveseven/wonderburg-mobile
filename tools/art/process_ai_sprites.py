"""
Commercial-grade AI sprite & backdrop post-processor for Meowburg 2.5D assets.
Handles edge-connected white-background flood removal, white-halo decontamination,
consistent 256x256 building footprint normalization, warm window glow extraction,
seasonal foliage variants (day/maple/snow), and sky-alpha feathered terrain backdrops.
"""

import argparse
import os
import shutil
from collections import deque
import numpy as np
from PIL import Image, ImageDraw, ImageFilter


REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(REPO_ROOT, "assets", "meowburg"))


def flood_remove_white_bg(img: Image.Image, lum_thresh: float = 228.0, sat_thresh: float = 26.0,
                          remove_interior_white: bool = False) -> Image.Image:
    """Remove exterior near-white background via border flood-fill and decontaminate fringe pixels."""
    rgba = np.array(img.convert("RGBA"), dtype=np.float32)
    h, w, _ = rgba.shape
    rgb = rgba[:, :, :3]

    # Luminance & saturation (max-min channel)
    lum = 0.299 * rgb[:, :, 0] + 0.587 * rgb[:, :, 1] + 0.114 * rgb[:, :, 2]
    sat = np.max(rgb, axis=2) - np.min(rgb, axis=2)
    cand = (lum >= lum_thresh) & (sat <= sat_thresh)

    bg_mask = np.zeros((h, w), dtype=bool)
    q = deque()
    for x in range(w):
        if cand[0, x]:
            bg_mask[0, x] = True
            q.append((0, x))
        if cand[h - 1, x] and not bg_mask[h - 1, x]:
            bg_mask[h - 1, x] = True
            q.append((h - 1, x))
    for y in range(1, h - 1):
        if cand[y, 0] and not bg_mask[y, 0]:
            bg_mask[y, 0] = True
            q.append((y, 0))
        if cand[y, w - 1] and not bg_mask[y, w - 1]:
            bg_mask[y, w - 1] = True
            q.append((y, w - 1))

    while q:
        cy, cx = q.popleft()
        for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
            if 0 <= ny < h and 0 <= nx < w and not bg_mask[ny, nx] and cand[ny, nx]:
                bg_mask[ny, nx] = True
                q.append((ny, nx))

    if remove_interior_white:
        # Also punch out enclosed pure-white studio holes (e.g. inside scaffolding frames, rope gaps, lamp scrolls)
        interior_white = (lum >= 242.0) & (sat <= 12.0)
        bg_mask = bg_mask | interior_white

    # Build soft alpha around the foreground/background boundary
    alpha = np.where(bg_mask, 0.0, 255.0).astype(np.float32)

    # Dilate bg_mask by 2px to soften anti-aliased white fringes and decontaminate RGB
    bg_img = Image.fromarray((bg_mask * 255).astype(np.uint8), mode="L")
    bg_dilated = np.array(bg_img.filter(ImageFilter.MaxFilter(5)), dtype=np.float32) > 128.0
    fringe = (~bg_mask) & bg_dilated

    # Distance to pure white on fringe pixels determines partial transparency
    dist_white = np.sqrt(np.sum((255.0 - rgb) ** 2, axis=2)) / 441.67
    fringe_alpha = np.clip((dist_white - 0.04) / 0.22, 0.0, 1.0) * 255.0
    alpha = np.where(fringe, np.minimum(alpha, fringe_alpha), alpha)

    # Color decontamination on semi-transparent fringe so white background never halos
    a_norm = np.clip(alpha / 255.0, 0.0, 1.0)[:, :, None]
    decontam = np.where(
        (a_norm > 0.04) & (a_norm < 0.98),
        np.clip((rgb - (1.0 - a_norm) * 255.0) / np.maximum(a_norm, 0.14), 0.0, 255.0),
        rgb,
    )
    rgba[:, :, :3] = decontam
    rgba[:, :, 3] = np.where(bg_mask, 0.0, alpha)

    # Slight 0.6px blur on alpha only for clean edges, then clamp tiny specks
    out = Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), mode="RGBA")
    a_ch = out.getchannel("A").filter(ImageFilter.GaussianBlur(radius=0.5))
    a_arr = np.array(a_ch, dtype=np.uint8)
    a_arr[a_arr < 14] = 0
    out.putalpha(Image.fromarray(a_arr, mode="L"))
    return out


def add_ground_shadow(canvas: Image.Image, bbox, opacity: int = 165, y_pad: int = 2) -> Image.Image:
    """Composite a 2-layer silhouette-matched ground shadow (tight contact AO + directional cast shadow)."""
    x0, y0, x1, y1 = bbox
    w, h = canvas.size
    a_ch = canvas.getchannel("A")
    a_arr = np.array(a_ch, dtype=np.float32)

    # Layer 1: Tight Contact AO hugging the bottom 22% silhouette
    ao_cut_y = max(y0, int(y1 - max(10.0, (y1 - y0) * 0.22)))
    ao_mask = np.zeros((h, w), dtype=np.float32)
    ao_mask[ao_cut_y:y1, :] = a_arr[ao_cut_y:y1, :]
    shift_y = min(2, max(0, h - 1 - y1))
    if shift_y > 0:
        ao_shifted = np.zeros_like(ao_mask)
        ao_shifted[shift_y:, :] = ao_mask[:-shift_y, :]
        ao_mask = ao_shifted
    ao_img = Image.fromarray(np.clip(ao_mask * (opacity / 255.0), 0, 255).astype(np.uint8), mode="L")
    ao_img = ao_img.filter(ImageFilter.GaussianBlur(radius=2.2))
    ao_rgba = Image.new("RGBA", (w, h), (20, 28, 36, 0))
    ao_rgba.putalpha(ao_img)

    # Layer 2: Directional Cast Shadow (bottom 50% squashed 0.42x, shifted +9,+5 for top-left sun)
    cast_y0 = max(y0, (y0 + y1) // 2)
    bot_crop = a_ch.crop((x0, cast_y0, x1, y1))
    bw, bh = bot_crop.size
    sh_h = max(6, int(round(bh * 0.42)))
    squashed = bot_crop.resize((bw, sh_h), Image.Resampling.BILINEAR)
    cast_mask = Image.new("L", (w, h), 0)
    dx = min(x0 + 9, max(0, w - bw))
    dy = min(y1 - sh_h + 5 + y_pad, max(0, h - sh_h))
    cast_mask.paste(squashed, (dx, dy))
    cast_mask = cast_mask.filter(ImageFilter.GaussianBlur(radius=6.5))
    cast_arr = np.array(cast_mask, dtype=np.float32) * 0.36
    cast_rgba = Image.new("RGBA", (w, h), (24, 32, 44, 0))
    cast_rgba.putalpha(Image.fromarray(np.clip(cast_arr, 0, 255).astype(np.uint8), mode="L"))

    combined_sh = Image.alpha_composite(cast_rgba, ao_rgba)
    return Image.alpha_composite(combined_sh, canvas)


def extract_window_glow(sprite: Image.Image) -> Image.Image:
    """Extract warm lit window pixels inside the building body into a soft night-glow overlay."""
    arr = np.array(sprite, dtype=np.float32)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]

    # Erode alpha by 3px so exterior edge highlights are never treated as windows
    a_eroded = np.array(sprite.getchannel("A").filter(ImageFilter.MinFilter(7)), dtype=np.float32) > 180.0

    # Strict saturated amber window core: excludes sunlit cream plaster walls & caramel wood beams
    # (Cream plaster has high B >= 150 and low R-B <= 85; lit amber windows have R >= 238, B <= 122, R-B >= 118)
    warm_win = a_eroded & (r >= 238.0) & (g >= 158.0) & (g <= 238.0) & (b <= 122.0) & ((r - b) >= 118.0)
    bright_amber = a_eroded & (r >= 248.0) & (g >= 205.0) & (b <= 148.0) & ((r - b) >= 102.0) & ((g - b) >= 62.0)
    raw_mask = warm_win | bright_amber

    # Morphological opening (3x3 erode -> 3x3 dilate) removes 1-2px thin sunlit wood-beam edges
    # while keeping solid window panes intact!
    m_img = Image.fromarray((raw_mask * 255).astype(np.uint8), mode="L")
    m_open = m_img.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.MaxFilter(3))
    opened_mask = np.array(m_open, dtype=np.uint8) > 128
    min_comp = 10
    if np.any(opened_mask):
        raw_mask = opened_mask
    else:
        min_comp = 4

    # Remove tiny isolated highlight specks via BFS
    h, w = raw_mask.shape
    visited = np.zeros((h, w), dtype=bool)
    mask = np.zeros((h, w), dtype=bool)
    ys, xs = np.where(raw_mask)
    for sy, sx in zip(ys, xs):
        if visited[sy, sx]:
            continue
        comp = []
        q = deque([(int(sy), int(sx))])
        visited[sy, sx] = True
        while q:
            cy, cx = q.popleft()
            comp.append((cy, cx))
            for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
                if 0 <= ny < h and 0 <= nx < w and not visited[ny, nx] and raw_mask[ny, nx]:
                    visited[ny, nx] = True
                    q.append((ny, nx))
        if len(comp) >= min_comp:
            for cy, cx in comp:
                mask[cy, cx] = True

    glow_arr = np.zeros_like(arr)
    glow_arr[mask, 0] = 255.0
    glow_arr[mask, 1] = np.clip(g[mask] * 1.02, 175.0, 232.0)
    glow_arr[mask, 2] = 110.0
    glow_arr[mask, 3] = 225.0

    core_img = Image.fromarray(np.clip(glow_arr, 0, 255).astype(np.uint8), mode="RGBA")
    halo_img = core_img.filter(ImageFilter.GaussianBlur(radius=4.5))
    halo_arr = np.array(halo_img, dtype=np.float32)
    halo_arr[:, :, 3] = np.clip(halo_arr[:, :, 3] * 1.20, 0.0, 175.0)
    halo_img = Image.fromarray(halo_arr.astype(np.uint8), mode="RGBA")
    return Image.alpha_composite(halo_img, core_img)


def process_building(in_path: str, out_name: str):
    raw = Image.open(in_path)
    cut = flood_remove_white_bg(raw)
    bbox = cut.getbbox()
    if not bbox:
        raise RuntimeError(f"Empty foreground after cutout: {in_path}")
    crop = cut.crop(bbox)
    cw, ch = crop.size

    # Normalize onto 256x256: target height ~150px, max width 166px, bottom anchored at y=204
    target_h = 150.0
    target_w = 166.0
    scale = min(target_h / ch, target_w / cw)
    nw = max(16, int(round(cw * scale)))
    nh = max(16, int(round(ch * scale)))
    resized = crop.resize((nw, nh), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    px = (256 - nw) // 2
    py = 204 - nh
    canvas.paste(resized, (px, py), resized)

    nb = canvas.getbbox()
    final_bldg = add_ground_shadow(canvas, nb, opacity=165, y_pad=2)
    glow_bldg = extract_window_glow(canvas)

    out_day = os.path.join(ASSETS_DIR, f"{out_name}.png")
    out_glow = os.path.join(ASSETS_DIR, f"{out_name}_glow.png")
    final_bldg.save(out_day, "PNG")
    glow_bldg.save(out_glow, "PNG")
    print(f"Saved {out_name}.png bbox={final_bldg.getbbox()} glow_bbox={glow_bldg.getbbox()}")


def make_seasonal_foliage_variants(day_img: Image.Image):
    """Create cohesive autumn maple and snowy winter variants from a cut-out day tree/bush."""
    arr = np.array(day_img, dtype=np.float32)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
    fg = a > 20

    # Foliage mask: greenness G - R > -6 and not dark brown trunk
    leaf = fg & ((g - r) > -8.0) & (g > b * 0.95) & (g > 45.0)

    # 1. Maple variant: shift foliage to warm tangerine/amber/gold while keeping trunks warm cocoa
    maple = arr.copy()
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    m_r = np.clip(lum * 1.48 + 38.0, 0, 255)
    m_g = np.clip(lum * 0.88 + 12.0, 0, 230)
    m_b = np.clip(lum * 0.34, 0, 140)
    maple[leaf, 0] = m_r[leaf]
    maple[leaf, 1] = m_g[leaf]
    maple[leaf, 2] = m_b[leaf]
    maple_img = Image.fromarray(np.clip(maple, 0, 255).astype(np.uint8), mode="RGBA")

    # 2. Snow variant: cool spruce teal + bright snowy cap on upper bright foliage regions
    h, w, _ = arr.shape
    yy = np.linspace(0.0, 1.0, h)[:, None]
    snow = arr.copy()
    # Cool spruce foliage base
    snow[leaf, 0] = np.clip(r[leaf] * 0.62, 0, 255)
    snow[leaf, 1] = np.clip(g[leaf] * 0.86 + 10.0, 0, 255)
    snow[leaf, 2] = np.clip(b[leaf] * 1.08 + 26.0, 0, 255)

    # Top-facing snow cap where pixels sit in upper half or are sunlit top facets
    snow_w = np.clip((0.72 - yy) * 1.8 + (lum - 135.0) / 140.0, 0.0, 1.0)
    snow_w = np.where(leaf, snow_w, 0.0)
    snow[:, :, 0] = snow[:, :, 0] * (1.0 - snow_w) + 236.0 * snow_w
    snow[:, :, 1] = snow[:, :, 1] * (1.0 - snow_w) + 245.0 * snow_w
    snow[:, :, 2] = snow[:, :, 2] * (1.0 - snow_w) + 255.0 * snow_w
    snow_img = Image.fromarray(np.clip(snow, 0, 255).astype(np.uint8), mode="RGBA")

    return maple_img, snow_img


def process_foliage(in_path: str, out_name: str, out_w: int, out_h: int):
    raw = Image.open(in_path)
    cut = flood_remove_white_bg(raw)
    bbox = cut.getbbox()
    if not bbox:
        raise RuntimeError(f"Empty foliage cutout: {in_path}")
    crop = cut.crop(bbox)
    cw, ch = crop.size

    pad_x = 12
    pad_top = 12
    pad_bot = 8
    scale = min((out_w - 2 * pad_x) / cw, (out_h - pad_top - pad_bot) / ch)
    nw = max(12, int(round(cw * scale)))
    nh = max(12, int(round(ch * scale)))
    resized = crop.resize((nw, nh), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (out_w, out_h), (0, 0, 0, 0))
    px = (out_w - nw) // 2
    py = out_h - pad_bot - nh
    canvas.paste(resized, (px, py), resized)

    nb = canvas.getbbox()
    day_final = add_ground_shadow(canvas, nb, opacity=150, y_pad=1)
    maple_cut, snow_cut = make_seasonal_foliage_variants(canvas)
    maple_final = add_ground_shadow(maple_cut, nb, opacity=150, y_pad=1)
    snow_final = add_ground_shadow(snow_cut, nb, opacity=142, y_pad=1)

    day_p = os.path.join(ASSETS_DIR, f"{out_name}.png")
    day_final.save(day_p, "PNG")
    maple_final.save(os.path.join(ASSETS_DIR, f"{out_name}_maple.png"), "PNG")
    snow_final.save(os.path.join(ASSETS_DIR, f"{out_name}_snow.png"), "PNG")
    if out_name == "tree_1":
        shutil.copyfile(day_p, os.path.join(ASSETS_DIR, "prop_tree.png"))
    print(f"Saved {out_name} ({out_w}x{out_h}) bbox={day_final.getbbox()}")


def process_bg(in_path: str, out_file: str, out_w: int, out_h: int, top_feather: int = 0, top_sky_alpha: bool = False, crop_y_bias: float = 0.5):
    im = Image.open(in_path).convert("RGBA" if out_file.lower().endswith(".png") else "RGB")
    sw, sh = im.size
    scale = max(out_w / sw, out_h / sh)
    nw = int(round(sw * scale))
    nh = int(round(sh * scale))
    resized = im.resize((nw, nh), Image.Resampling.LANCZOS)
    x0 = (nw - out_w) // 2
    y0 = int(round((nh - out_h) * crop_y_bias))
    cropped = resized.crop((x0, y0, x0 + out_w, y0 + out_h))

    if out_file.lower().endswith(".png"):
        arr = np.array(cropped, dtype=np.float32)
        if top_sky_alpha:
            # Remove flat pale-blue/white sky pixels connected to the top edge cleanly
            rgb = arr[:, :, :3]
            top_col = np.median(rgb[:4, :, :], axis=(0, 1))
            dist = np.sqrt(np.sum((rgb - top_col) ** 2, axis=2))
            sky_cand = (dist < 26.0) & (rgb[:, :, 2] >= rgb[:, :, 1] - 4.0) & (np.arange(out_h)[:, None] < int(out_h * 0.72))
            bg_mask = np.zeros((out_h, out_w), dtype=bool)
            q = deque()
            for x in range(out_w):
                if sky_cand[0, x]:
                    bg_mask[0, x] = True
                    q.append((0, x))
            while q:
                cy, cx = q.popleft()
                for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
                    if 0 <= ny < out_h and 0 <= nx < out_w and not bg_mask[ny, nx] and sky_cand[ny, nx]:
                        bg_mask[ny, nx] = True
                        q.append((ny, nx))
            a_ch = Image.fromarray(np.where(bg_mask, 0, 255).astype(np.uint8), mode="L")
            a_ch = a_ch.filter(ImageFilter.GaussianBlur(radius=3.5))
            arr[:, :, 3] = np.array(a_ch, dtype=np.float32)
        if top_feather > 0:
            yy = np.linspace(0.0, 1.0, top_feather)[:, None]
            arr[:top_feather, :, 3] *= yy
        out_im = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA")
        out_p = os.path.join(ASSETS_DIR, out_file)
        out_im.save(out_p, "PNG")
    else:
        out_p = os.path.join(ASSETS_DIR, out_file)
        cropped.convert("RGB").save(out_p, "JPEG", quality=94)
    print(f"Saved bg {out_file} ({out_w}x{out_h})")


def process_hills_seasons(in_day_path: str):
    """Build bg_hills_far.png (1744x220 RGBA) and cohesive maple/snow/night variants."""
    process_bg(in_day_path, "bg_hills_far.png", 1744, 220, top_feather=10, top_sky_alpha=True, crop_y_bias=0.66)
    day_p = os.path.join(ASSETS_DIR, "bg_hills_far.png")
    arr = np.array(Image.open(day_p).convert("RGBA"), dtype=np.float32)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
    fg = a > 12

    # Maple: warm golden-russet distant foothills
    maple = arr.copy()
    maple[fg, 0] = np.clip(r[fg] * 1.24 + 24.0, 0, 255)
    maple[fg, 1] = np.clip(g[fg] * 0.94 + 8.0, 0, 255)
    maple[fg, 2] = np.clip(b[fg] * 0.62, 0, 255)
    Image.fromarray(maple.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "bg_hills_far_maple.png"), "PNG")

    # Snow: crisp cool alpine blue-white distant ridges
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    snow = arr.copy()
    snow[fg, 0] = np.clip(lum[fg] * 0.62 + 88.0, 0, 255)
    snow[fg, 1] = np.clip(lum[fg] * 0.68 + 94.0, 0, 255)
    snow[fg, 2] = np.clip(lum[fg] * 0.72 + 104.0, 0, 255)
    Image.fromarray(snow.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "bg_hills_far_snow.png"), "PNG")

    # Night: deep moonlit indigo hills
    night = arr.copy()
    night[fg, 0] = np.clip(r[fg] * 0.28 + 6.0, 0, 255)
    night[fg, 1] = np.clip(g[fg] * 0.36 + 12.0, 0, 255)
    night[fg, 2] = np.clip(b[fg] * 0.68 + 32.0, 0, 255)
    Image.fromarray(night.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "bg_hills_far_night.png"), "PNG")
    print("Saved all 4 seasonal bg_hills_far variants (1744x220)")


def process_plot_empty(in_path: str):
    """Build plot_empty.png and snow-dusted plot_empty_snow.png (256x256, bottom y=204)."""
    raw = Image.open(in_path)
    cut = flood_remove_white_bg(raw, lum_thresh=222.0, sat_thresh=28.0, remove_interior_white=True)
    bbox = cut.getbbox()
    if not bbox:
        raise RuntimeError(f"Empty cutout: {in_path}")
    crop = cut.crop(bbox)
    cw, ch = crop.size

    # Compact low-profile lot matching house plinth width (~136px wide, <=88px tall), bottom at y=204
    scale = min(136.0 / cw, 88.0 / ch)
    nw = max(16, int(round(cw * scale)))
    nh = max(16, int(round(ch * scale)))
    resized = crop.resize((nw, nh), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    px = (256 - nw) // 2
    py = 204 - nh
    canvas.paste(resized, (px, py), resized)

    nb = canvas.getbbox()
    day_final = add_ground_shadow(canvas, nb, opacity=148, y_pad=1)
    day_final.save(os.path.join(ASSETS_DIR, "plot_empty.png"), "PNG")

    # Derive snow-dusted variant: cool frosty tint + snow highlights on top-facing bright surfaces
    arr = np.array(canvas, dtype=np.float32)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
    fg = a > 20
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    h, w, _ = arr.shape
    yy = np.linspace(0.0, 1.0, h)[:, None]
    snow_w = np.clip((lum - 138.0) / 115.0 + (0.78 - yy) * 0.45, 0.0, 0.78)
    snow_w = np.where(fg, snow_w, 0.0)
    snow = arr.copy()
    snow[fg, 0] = np.clip(r[fg] * 0.88, 0, 255)
    snow[fg, 1] = np.clip(g[fg] * 0.94 + 6.0, 0, 255)
    snow[fg, 2] = np.clip(b[fg] * 1.04 + 14.0, 0, 255)
    snow[:, :, 0] = snow[:, :, 0] * (1.0 - snow_w) + 238.0 * snow_w
    snow[:, :, 1] = snow[:, :, 1] * (1.0 - snow_w) + 246.0 * snow_w
    snow[:, :, 2] = snow[:, :, 2] * (1.0 - snow_w) + 255.0 * snow_w
    snow_canvas = Image.fromarray(np.clip(snow, 0, 255).astype(np.uint8), "RGBA")
    snow_final = add_ground_shadow(snow_canvas, nb, opacity=138, y_pad=1)
    snow_final.save(os.path.join(ASSETS_DIR, "plot_empty_snow.png"), "PNG")
    print(f"Saved plot_empty.png & plot_empty_snow.png bbox={day_final.getbbox()}")


def process_plot_scaffold(in_path: str):
    """Build plot_scaffold.png (256x256, bottom y=204)."""
    raw = Image.open(in_path)
    cut = flood_remove_white_bg(raw, lum_thresh=226.0, sat_thresh=26.0, remove_interior_white=True)
    bbox = cut.getbbox()
    if not bbox:
        raise RuntimeError(f"Empty cutout: {in_path}")
    crop = cut.crop(bbox)
    cw, ch = crop.size
    scale = min(150.0 / cw, 142.0 / ch)
    nw = max(16, int(round(cw * scale)))
    nh = max(16, int(round(ch * scale)))
    resized = crop.resize((nw, nh), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    px = (256 - nw) // 2
    py = 204 - nh
    canvas.paste(resized, (px, py), resized)
    nb = canvas.getbbox()
    final_im = add_ground_shadow(canvas, nb, opacity=155, y_pad=2)
    final_im.save(os.path.join(ASSETS_DIR, "plot_scaffold.png"), "PNG")
    print(f"Saved plot_scaffold.png bbox={final_im.getbbox()}")


def process_prop(in_path: str, out_file: str, out_w: int, out_h: int,
                 pad_x: int = 8, pad_top: int = 6, pad_bot: int = 6,
                 shadow_opacity: int = 0, lum_thresh: float = 228.0, sat_thresh: float = 26.0,
                 center_v: bool = False, remove_interior_white: bool = False):
    """Generic isolated sprite processor for props, icons, clouds, and mascots."""
    raw = Image.open(in_path)
    cut = flood_remove_white_bg(raw, lum_thresh=lum_thresh, sat_thresh=sat_thresh,
                                remove_interior_white=remove_interior_white)
    bbox = cut.getbbox()
    if not bbox:
        raise RuntimeError(f"Empty cutout: {in_path}")
    crop = cut.crop(bbox)
    cw, ch = crop.size
    scale = min((out_w - 2 * pad_x) / cw, (out_h - pad_top - pad_bot) / ch)
    nw = max(8, int(round(cw * scale)))
    nh = max(8, int(round(ch * scale)))
    resized = crop.resize((nw, nh), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (out_w, out_h), (0, 0, 0, 0))
    px = (out_w - nw) // 2
    py = ((out_h - nh) // 2) if center_v else (out_h - pad_bot - nh)
    canvas.paste(resized, (px, py), resized)
    if shadow_opacity > 0:
        canvas = add_ground_shadow(canvas, canvas.getbbox(), opacity=shadow_opacity, y_pad=1)
    out_p = os.path.join(ASSETS_DIR, out_file)
    canvas.save(out_p, "PNG")
    print(f"Saved {out_file} ({out_w}x{out_h}) bbox={canvas.getbbox()}")
    return canvas


def process_lamp(in_path: str):
    """Build prop_lamp.png (64x128) and warm glowing prop_lamp_glow.png (64x128)."""
    canvas = process_prop(in_path, "prop_lamp.png", 64, 128, pad_x=4, pad_top=4, pad_bot=6,
                          shadow_opacity=115, remove_interior_white=True)
    # Extract warm amber lantern glow from upper 58% of lamp sprite
    arr = np.array(canvas, dtype=np.float32)
    r, g, b, a = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2], arr[:, :, 3]
    h, w, _ = arr.shape
    upper = np.arange(h)[:, None] < int(h * 0.56)
    warm = upper & (a > 120) & (r >= 215) & (g >= 150) & ((r - b) >= 48)
    glow = np.zeros_like(arr)
    if np.any(warm):
        glow[warm, 0] = 255.0
        glow[warm, 1] = 226.0
        glow[warm, 2] = 132.0
        glow[warm, 3] = 240.0
        ys, xs = np.where(warm)
        cx, cy = float(np.mean(xs)), float(np.mean(ys))
    else:
        cx, cy = w * 0.56, h * 0.34
    core = Image.fromarray(np.clip(glow, 0, 255).astype(np.uint8), "RGBA")
    # Add rich multi-layered warm amber lantern halo centered on the actual lantern glass
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    outer = np.clip(1.0 - d / 30.0, 0.0, 1.0) ** 1.9
    inner = np.clip(1.0 - d / 13.0, 0.0, 1.0) ** 1.4
    halo_arr = np.zeros((h, w, 4), dtype=np.float32)
    halo_arr[:, :, 0] = 255.0
    halo_arr[:, :, 1] = 205.0 + inner * 36.0
    halo_arr[:, :, 2] = 102.0 + inner * 76.0
    halo_arr[:, :, 3] = np.clip(outer * 145.0 + inner * 125.0, 0.0, 235.0)
    final_glow = Image.alpha_composite(Image.fromarray(halo_arr.astype(np.uint8), "RGBA"), core)
    final_glow.save(os.path.join(ASSETS_DIR, "prop_lamp_glow.png"), "PNG")
    print(f"Saved prop_lamp_glow.png center=({cx:.1f},{cy:.1f}) bbox={final_glow.getbbox()}")


def process_road(in_path: str):
    """Build chunky, plump 2.5-row seamless road_seg_cobble.png (128x44), road_seg_cobble_v.png (44x128),
    road_node_cap.png (64x64), and soft earth road_seg_base.png (128x56)."""
    raw = Image.open(in_path)
    cut = flood_remove_white_bg(raw, lum_thresh=232.0, sat_thresh=22.0)
    bbox = cut.getbbox()
    if not bbox:
        raise RuntimeError(f"Empty road cutout: {in_path}")
    x0, y0, x1, y1 = bbox
    bw, bh = x1 - x0, y1 - y0

    # Take a tight horizontal span (~34% of width) and only the top ~16% + bottom ~16% bands
    # (~1.5 rows each, blended in the middle -> 2.5 to 3 chunky rows total) so each stone is
    # plump (~12-16px) like the house stone plinths instead of noisy tiny 4px bricks!
    cx0 = x0 + int(bw * 0.14)
    cx1 = x0 + int(bw * 0.48)
    band_h = max(24, int(bh * 0.165))
    top_band = np.array(cut.crop((cx0, y0, cx1, y0 + band_h)), dtype=np.float32)
    bot_band = np.array(cut.crop((cx0, y1 - band_h, cx1, y1)), dtype=np.float32)

    v_ov = min(20, band_h // 3)
    out_bh = band_h * 2 - v_ov
    merged = np.zeros((out_bh, cx1 - cx0, 4), dtype=np.float32)
    merged[:band_h, :, :] = top_band
    vt = np.linspace(0.0, 1.0, v_ov, dtype=np.float32)[:, None, None]
    vb = 0.5 - 0.5 * np.cos(np.pi * vt)
    ov_start = band_h - v_ov
    merged[ov_start:band_h, :, :] = top_band[ov_start:, :, :] * (1.0 - vb) + bot_band[:v_ov, :, :] * vb
    merged[band_h:, :, :] = bot_band[v_ov:, :, :]

    # Gently lift dark chocolate mortar shadows into warm sunlit sandy-earth mortar so the road
    # reads as cozy Animal Crossing cobblestones rather than harsh high-contrast brick rails.
    fg = merged[:, :, 3] > 20
    lum = 0.299 * merged[:, :, 0] + 0.587 * merged[:, :, 1] + 0.114 * merged[:, :, 2]
    dark_w = np.clip((135.0 - lum) / 85.0, 0.0, 1.0) * fg
    merged[:, :, 0] = merged[:, :, 0] * (1.0 - 0.36 * dark_w) + 178.0 * (0.36 * dark_w)
    merged[:, :, 1] = merged[:, :, 1] * (1.0 - 0.36 * dark_w) + 148.0 * (0.36 * dark_w)
    merged[:, :, 2] = merged[:, :, 2] * (1.0 - 0.36 * dark_w) + 116.0 * (0.36 * dark_w)

    crop = Image.fromarray(np.clip(merged, 0, 255).astype(np.uint8), "RGBA")

    # Resize to 144x38 so we can cross-fade 16px on left/right into a perfectly tileable 128px strip
    target_h = 38
    target_w = 144
    strip = crop.resize((target_w, target_h), Image.Resampling.LANCZOS)
    arr = np.array(strip, dtype=np.float32)

    # Seamless horizontal cross-fade of 16px overlap
    ov = 16
    w_out = target_w - ov  # 128
    tiled = arr[:, :w_out, :].copy()
    t = np.linspace(0.0, 1.0, ov, dtype=np.float32)[None, :, None]
    blend = 0.5 - 0.5 * np.cos(np.pi * t)
    tiled[:, :ov, :] = arr[:, w_out:, :] * (1.0 - blend) + arr[:, :ov, :] * blend

    # Place centered vertically onto 128x44 with a subtle grounded contact shadow under the stones
    h_canvas = Image.new("RGBA", (128, 44), (0, 0, 0, 0))
    h_strip_im = Image.fromarray(np.clip(tiled, 0, 255).astype(np.uint8), "RGBA")
    y_off = (44 - target_h) // 2
    sh_a = h_strip_im.getchannel("A").filter(ImageFilter.GaussianBlur(radius=2.0))
    sh_layer = Image.new("RGBA", (128, 44), (36, 28, 20, 0))
    sh_a_full = Image.new("L", (128, 44), 0)
    sh_a_full.paste(Image.fromarray((np.array(sh_a, dtype=np.float32) * 0.38).astype(np.uint8), "L"), (0, min(44 - target_h, y_off + 2)))
    sh_layer.putalpha(sh_a_full)
    h_canvas.paste(h_strip_im, (0, y_off), h_strip_im)
    h_canvas = Image.alpha_composite(sh_layer, h_canvas)
    h_canvas.save(os.path.join(ASSETS_DIR, "road_seg_cobble.png"), "PNG")

    # Vertical strip (44x128): rotate 90 degrees CCW so chunky stones run cleanly vertically
    v_canvas = h_canvas.transpose(Image.Transpose.ROTATE_90)
    v_canvas.save(os.path.join(ASSETS_DIR, "road_seg_cobble_v.png"), "PNG")

    # Round intersection cap (64x64): extract a square patch of chunky stones with clean radial feathering
    sq_src = h_strip_im.crop((34, 0, 94, target_h)).resize((58, 58), Image.Resampling.LANCZOS)
    sq_arr = np.array(sq_src, dtype=np.float32)
    yy, xx = np.mgrid[0:58, 0:58]
    rad = np.sqrt((xx - 28.5) ** 2 + (yy - 28.5) ** 2) / 28.5
    rmask = np.clip((1.0 - rad) / 0.24, 0.0, 1.0)
    sq_arr[:, :, 3] *= rmask
    cap = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    cap.paste(Image.fromarray(np.clip(sq_arr, 0, 255).astype(np.uint8), "RGBA"), (3, 3))
    cap.save(os.path.join(ASSETS_DIR, "road_node_cap.png"), "PNG")

    # Soft warm-earth & ambient-occlusion under-bedding (128x56) so cobbles sit naturally into grass/snow
    base = np.zeros((56, 128, 4), dtype=np.float32)
    by = np.abs(np.linspace(-1.0, 1.0, 56))[:, None]
    edge_a = np.clip((1.0 - by) / 0.38, 0.0, 1.0) ** 1.4
    base[:, :, 0] = 148.0
    base[:, :, 1] = 124.0
    base[:, :, 2] = 96.0
    base[:, :, 3] = edge_a * 92.0
    Image.fromarray(np.clip(base, 0, 255).astype(np.uint8), "RGBA").save(
        os.path.join(ASSETS_DIR, "road_seg_base.png"), "PNG"
    )
    print("Saved chunky 2.5-row road_seg_cobble.png, road_seg_cobble_v.png, road_node_cap.png, road_seg_base.png")


def make_soft_storybook_cloud():
    """Synthesize a silky painterly cumulus weather_cloud.png (256x112) replacing lumpy Blender metaballs."""
    w, h = 256, 112
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)

    # Overlapping soft cumulus puffs (cx, cy, rx, ry)
    puffs = [
        (72, 68, 46, 26),
        (114, 52, 48, 36),
        (158, 56, 44, 32),
        (194, 70, 40, 24),
        (132, 74, 68, 22),
    ]
    density = np.zeros((h, w), dtype=np.float32)
    for cx, cy, rx, ry in puffs:
        d = np.sqrt(((xx - cx) / rx) ** 2 + ((yy - cy) / ry) ** 2)
        p = np.clip(1.0 - d, 0.0, 1.0)
        p = p * p * (3.0 - 2.0 * p)  # smoothstep
        density = np.maximum(density, p)

    # Soften silhouette gently for painted storybook feel
    alpha_im = Image.fromarray(np.clip(density * 255.0, 0, 255).astype(np.uint8), "L")
    alpha_im = alpha_im.filter(ImageFilter.GaussianBlur(radius=3.2))
    a = np.array(alpha_im, dtype=np.float32) / 255.0
    a = np.clip((a - 0.14) / 0.58, 0.0, 1.0)
    a = a * a * (3.0 - 2.0 * a)

    # Vertical sunlit cream-white top -> delicate pastel sky-blue underside shading
    yn = np.clip((yy - 22.0) / 72.0, 0.0, 1.0)
    shade = yn ** 1.35
    r = 255.0 * (1.0 - shade) + 216.0 * shade
    g = 253.0 * (1.0 - shade) + 230.0 * shade
    b = 248.0 * (1.0 - shade) + 246.0 * shade

    rgba = np.zeros((h, w, 4), dtype=np.float32)
    rgba[:, :, 0] = r
    rgba[:, :, 1] = g
    rgba[:, :, 2] = b
    rgba[:, :, 3] = a * 238.0
    out_p = os.path.join(ASSETS_DIR, "weather_cloud.png")
    Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA").save(out_p, "PNG")
    print("Saved silky storybook weather_cloud.png (256x112)")


def enhance_lamp_glow():
    """Upgrade prop_lamp_glow.png (64x128) to a richer warm golden-amber lantern bloom."""
    w, h = 64, 128
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    # Lantern head sits near x=32, y=28
    dist = np.sqrt((xx - 32.0) ** 2 + (yy - 28.0) ** 2)
    core = np.clip(1.0 - dist / 11.0, 0.0, 1.0) ** 1.6
    halo = np.clip(1.0 - dist / 28.0, 0.0, 1.0) ** 2.2
    rgba = np.zeros((h, w, 4), dtype=np.float32)
    rgba[:, :, 0] = 255.0
    rgba[:, :, 1] = 212.0 + 36.0 * core
    rgba[:, :, 2] = 112.0 + 88.0 * core
    rgba[:, :, 3] = np.clip(halo * 165.0 + core * 145.0, 0.0, 245.0)
    out_p = os.path.join(ASSETS_DIR, "prop_lamp_glow.png")
    Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA").save(out_p, "PNG")
    print("Saved enhanced warm prop_lamp_glow.png (64x128)")


def acnh_tune_world_assets():
    # 1. Soften bg_meadow_ground.png (-18% neon green saturation, warmer matcha tone)
    meadow_p = os.path.join(ASSETS_DIR, "bg_meadow_ground.png")
    if os.path.exists(meadow_p):
        im = Image.open(meadow_p).convert("RGBA")
        arr = np.array(im, dtype=np.float32)
        rgb = arr[:, :, :3]
        lum = 0.299 * rgb[:, :, 0] + 0.587 * rgb[:, :, 1] + 0.114 * rgb[:, :, 2]
        # Reduce saturation by 18% and warm up slightly toward ACNH matcha
        rgb_desat = lum[:, :, None] + (rgb - lum[:, :, None]) * 0.82
        rgb_warm = np.stack([
            np.clip(rgb_desat[:, :, 0] * 1.03 + 6.0, 0, 255),
            np.clip(rgb_desat[:, :, 1] * 0.99 + 4.0, 0, 255),
            np.clip(rgb_desat[:, :, 2] * 0.96 + 4.0, 0, 255),
        ], axis=-1)
        arr[:, :, :3] = rgb_warm
        Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA").save(meadow_p, "PNG")
        print("ACNH-tuned bg_meadow_ground.png")

    # 2. Aerial perspective haze on distant hills
    for fname, haze_rgb, blend in (
        ("bg_hills_far.png", np.array([206.0, 232.0, 248.0], dtype=np.float32), 0.22),
        ("bg_hills_far_maple.png", np.array([246.0, 214.0, 182.0], dtype=np.float32), 0.18),
    ):
        hp = os.path.join(ASSETS_DIR, fname)
        if os.path.exists(hp):
            im = Image.open(hp).convert("RGBA")
            arr = np.array(im, dtype=np.float32)
            arr[:, :, :3] = arr[:, :, :3] * (1.0 - blend) + haze_rgb[None, None, :] * blend
            Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA").save(hp, "PNG")
            print(f"ACNH-tuned {fname} (aerial haze {int(blend * 100)}%)")

    # 3. Lighten and soft-feather sand-cream cobble paths
    sand_target = np.array([236.0, 224.0, 198.0], dtype=np.float32)
    for rname in ("road_seg_cobble.png", "road_seg_cobble_v.png", "road_node_cap.png", "road_seg_base.png"):
        rp = os.path.join(ASSETS_DIR, rname)
        if os.path.exists(rp):
            im = Image.open(rp).convert("RGBA")
            arr = np.array(im, dtype=np.float32)
            # Lift dark stone shadows & shift toward warm sand-cream
            rgb = arr[:, :, :3]
            arr[:, :, :3] = np.clip(rgb * 0.68 + sand_target[None, None, :] * 0.36, 0, 255)
            # Soft-feather alpha slightly along outer edge via alpha blur
            a_img = Image.fromarray(np.clip(arr[:, :, 3], 0, 255).astype(np.uint8), mode="L")
            a_blur = a_img.filter(ImageFilter.GaussianBlur(radius=1.2))
            a_soft = np.minimum(arr[:, :, 3], np.array(a_blur, dtype=np.float32) * 1.05)
            arr[:, :, 3] = np.clip(a_soft, 0, 255)
            Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA").save(rp, "PNG")
            print(f"ACNH-tuned {rname}")


def _plush_style_frame(frame: Image.Image) -> Image.Image:
    """Soften low-poly shading into plush clay + warm rim + contact shadow."""
    im = frame.convert("RGBA")
    bbox = im.getbbox()
    if not bbox:
        return im
    arr = np.array(im, dtype=np.float32)
    alpha = arr[:, :, 3]
    fg = alpha > 24

    # 1. Soft clay surface smoothing on interior RGB + slight warm shadow lift
    rgb_img = Image.fromarray(np.clip(arr[:, :, :3], 0, 255).astype(np.uint8), mode="RGB")
    soft_rgb = np.array(rgb_img.filter(ImageFilter.GaussianBlur(radius=0.85)), dtype=np.float32)
    # Mix 28% soft clay smoothing, lift harsh darks slightly toward warm cocoa
    blended = arr[:, :, :3] * 0.72 + soft_rgb * 0.28
    blended = np.where(fg[:, :, None], np.clip(blended * 0.94 + 14.0, 0, 255), arr[:, :, :3])

    # 2. Gentle top-left warm sunlight tint to match Party Animals / ACNH hero lighting
    h, w, _ = arr.shape
    yy = np.linspace(1.0, 0.0, h)[:, None]
    warm_lift = np.where(fg, yy * 10.0, 0.0)
    blended[:, :, 0] = np.clip(blended[:, :, 0] + warm_lift * 1.0, 0, 255)
    blended[:, :, 1] = np.clip(blended[:, :, 1] + warm_lift * 0.75, 0, 255)
    blended[:, :, 2] = np.clip(blended[:, :, 2] + warm_lift * 0.35, 0, 255)
    arr[:, :, :3] = blended

    # 3. Clean alpha edge anti-aliasing & add soft ground contact shadow under paws
    styled = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA")
    sb = styled.getbbox()
    if sb:
        styled = add_ground_shadow(styled, sb, opacity=128, y_pad=0)
    return styled


def plush_unify_cats():
    import glob
    targets = sorted(glob.glob(os.path.join(ASSETS_DIR, "cat_v*.png")) +
                     glob.glob(os.path.join(ASSETS_DIR, "cat_villager_*.png")))
    for p in targets:
        im = Image.open(p).convert("RGBA")
        w, h = im.size
        if h == 128 and w > 128 and w % 128 == 0:
            n_frames = w // 128
            out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            for i in range(n_frames):
                cell = im.crop((i * 128, 0, (i + 1) * 128, 128))
                out.paste(_plush_style_frame(cell), (i * 128, 0))
            out.save(p, "PNG")
            print(f"Plush-unified sheet {os.path.basename(p)} ({n_frames} frames)")
        else:
            _plush_style_frame(im).save(p, "PNG")
            print(f"Plush-unified sprite {os.path.basename(p)} ({w}x{h})")


def modern_world_palette():
    # 1. Shift bg_meadow_ground.png toward fresh pastel emerald-mint (Heartopia x ACNH)
    meadow_p = os.path.join(ASSETS_DIR, "bg_meadow_ground.png")
    if os.path.exists(meadow_p):
        im = Image.open(meadow_p).convert("RGBA")
        arr = np.array(im, dtype=np.float32)
        r, g, b = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2]
        # Reduce muddy yellow-red bias, lift crisp mint-green & soft sky-blue bounce
        arr[:, :, 0] = np.clip(r * 0.90 + 8.0, 0, 255)
        arr[:, :, 1] = np.clip(g * 1.03 + 4.0, 0, 255)
        arr[:, :, 2] = np.clip(b * 1.12 + 12.0, 0, 255)
        Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA").save(meadow_p, "PNG")
        print("Modernized bg_meadow_ground.png -> fresh pastel emerald-mint")

    # 2. Brighten cobble paths toward clean warm-ivory garden flagstones
    ivory = np.array([246.0, 240.0, 226.0], dtype=np.float32)
    for rname in ("road_seg_cobble.png", "road_seg_cobble_v.png", "road_node_cap.png", "road_seg_base.png"):
        rp = os.path.join(ASSETS_DIR, rname)
        if os.path.exists(rp):
            im = Image.open(rp).convert("RGBA")
            arr = np.array(im, dtype=np.float32)
            arr[:, :, :3] = np.clip(arr[:, :, :3] * 0.78 + ivory[None, None, :] * 0.24, 0, 255)
            Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA").save(rp, "PNG")
            print(f"Modernized {rname} -> clean ivory flagstones")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--building", nargs=2, metavar=("IN_PNG", "OUT_NAME"))
    ap.add_argument("--foliage", nargs=4, metavar=("IN_PNG", "OUT_NAME", "W", "H"))
    ap.add_argument("--bg", nargs=4, metavar=("IN_PNG", "OUT_FILE", "W", "H"))
    ap.add_argument("--hills-seasons", metavar="IN_DAY_PNG")
    ap.add_argument("--plot-empty", metavar="IN_PNG")
    ap.add_argument("--plot-scaffold", metavar="IN_PNG")
    ap.add_argument("--lamp", metavar="IN_PNG")
    ap.add_argument("--road", metavar="IN_PNG")
    ap.add_argument("--soft-cloud", action="store_true")
    ap.add_argument("--warm-lamp-glow", action="store_true")
    ap.add_argument("--prop", nargs=4, metavar=("IN_PNG", "OUT_FILE", "W", "H"))
    ap.add_argument("--pad", nargs=3, type=int, default=[8, 6, 6], metavar=("X", "TOP", "BOT"))
    ap.add_argument("--shadow", type=int, default=0)
    ap.add_argument("--lum-thresh", type=float, default=228.0)
    ap.add_argument("--sat-thresh", type=float, default=26.0)
    ap.add_argument("--center-v", action="store_true")
    ap.add_argument("--interior-white", action="store_true")
    ap.add_argument("--re-glow-all", action="store_true")
    ap.add_argument("--top-feather", type=int, default=0)
    ap.add_argument("--top-sky-alpha", action="store_true")
    ap.add_argument("--crop-y-bias", type=float, default=0.5)
    ap.add_argument("--acnh-tune", action="store_true")
    ap.add_argument("--plush-cats", action="store_true")
    ap.add_argument("--modern-world", action="store_true")
    args = ap.parse_args()

    if args.building:
        process_building(args.building[0], args.building[1])
    elif args.foliage:
        process_foliage(args.foliage[0], args.foliage[1], int(args.foliage[2]), int(args.foliage[3]))
    elif args.bg:
        process_bg(args.bg[0], args.bg[1], int(args.bg[2]), int(args.bg[3]),
                   top_feather=args.top_feather, top_sky_alpha=args.top_sky_alpha, crop_y_bias=args.crop_y_bias)
    elif args.hills_seasons:
        process_hills_seasons(args.hills_seasons)
    elif args.plot_empty:
        process_plot_empty(args.plot_empty)
    elif args.plot_scaffold:
        process_plot_scaffold(args.plot_scaffold)
    elif args.lamp:
        process_lamp(args.lamp)
    elif args.road:
        process_road(args.road)
    elif args.soft_cloud:
        make_soft_storybook_cloud()
    elif args.warm_lamp_glow:
        enhance_lamp_glow()
    elif args.re_glow_all:
        for bname in ("house_1", "house_2", "house_3", "house_4", "house_5", "house_6",
                      "shop_workshop", "shop_garden", "shop_temple", "shop_special"):
            src_p = os.path.join(ASSETS_DIR, f"{bname}.png")
            if os.path.exists(src_p):
                g_im = extract_window_glow(Image.open(src_p).convert("RGBA"))
                g_im.save(os.path.join(ASSETS_DIR, f"{bname}_glow.png"), "PNG")
                print(f"Re-extracted {bname}_glow.png bbox={g_im.getbbox()}")
    elif args.acnh_tune:
        acnh_tune_world_assets()
    elif args.plush_cats:
        plush_unify_cats()
    elif args.modern_world:
        modern_world_palette()
    elif args.prop:
        process_prop(args.prop[0], args.prop[1], int(args.prop[2]), int(args.prop[3]),
                     pad_x=args.pad[0], pad_top=args.pad[1], pad_bot=args.pad[2],
                     shadow_opacity=args.shadow, lum_thresh=args.lum_thresh, sat_thresh=args.sat_thresh,
                     center_v=args.center_v, remove_interior_white=args.interior_white)


if __name__ == "__main__":
    main()
