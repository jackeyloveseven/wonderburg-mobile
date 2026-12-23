"""
Editorial Tactile Toybox UI Generator (bencium-impact-designer aesthetic).
- Warm matte cardstock with subtle organic paper grain (zero sterile SaaS white).
- Crisp deep-espresso keylines + warm tactile hybrid shadows.
- Signature Midnight-Teal & Honey-Gold AI Accent (zero generic purple-pink AI slop).
- Asymmetric double-keylined sticker logo with playful -2.5 deg tilt.
"""

import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(REPO_ROOT, "assets", "meowburg"))


def _rounded_mask(w: int, h: int, r: int) -> Image.Image:
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, h - 1], radius=r, fill=255)
    return m


def _add_paper_grain(arr: np.ndarray, strength: float = 3.2, seed: int = 42) -> np.ndarray:
    rng = np.random.default_rng(seed)
    noise = rng.normal(0.0, strength, size=(arr.shape[0], arr.shape[1], 1)).astype(np.float32)
    out = arr.astype(np.float32)
    out[:, :, :3] = np.clip(out[:, :, :3] + noise, 0, 255)
    return out.astype(np.uint8)


def _draw_sparkle_star(draw: ImageDraw.ImageDraw, cx: float, cy: float, r_outer: float, r_inner: float, fill: tuple):
    pts = [
        (cx, cy - r_outer),
        (cx + r_inner, cy - r_inner),
        (cx + r_outer, cy),
        (cx + r_inner, cy + r_inner),
        (cx, cy + r_outer),
        (cx - r_inner, cy + r_inner),
        (cx - r_outer, cy),
        (cx - r_inner, cy - r_inner),
    ]
    draw.polygon(pts, fill=fill)


def make_editorial_pill(
    out_name: str,
    w: int,
    h: int,
    tl_rgb: tuple,
    br_rgb: tuple,
    lip_rgb: tuple,
    outer_rim_rgba: tuple = (46, 30, 18, 225),
    inner_rim_rgba: tuple = (255, 251, 240, 165),
    radius: int = 28,
    lip_px: int = 4,
    press_shift: int = 0,
    shadow_alpha: int = 62,
    ai_accent: bool = False,
    grain: float = 2.6,
):
    """Render a 3x supersampled editorial tactile cardstock/enamel pill."""
    S = 3
    W, H = w * S, h * S
    R = radius * S
    pad_x, pad_top, pad_bot = 6 * S, (4 + press_shift) * S, (9 - min(4, press_shift)) * S
    bx0, by0, bx1, by1 = pad_x, pad_top, W - pad_x, H - pad_bot
    bw, bh = bx1 - bx0, by1 - by0

    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))

    # 1. Warm hybrid offset shadow (0, +4px)
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([bx0, by0 + 4 * S, bx1, by1 + 6 * S], radius=R, fill=(42, 28, 16, shadow_alpha))
    sh = sh.filter(ImageFilter.GaussianBlur(radius=3 * S))
    canvas = Image.alpha_composite(canvas, sh)

    # 2. Tactile bottom depth lip
    if lip_px > 0:
        lip = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ImageDraw.Draw(lip).rounded_rectangle([bx0, by0 + lip_px * S, bx1, by1 + lip_px * S], radius=R, fill=lip_rgb + (255,))
        canvas = Image.alpha_composite(canvas, lip)

    # 3. Matte gradient + organic paper grain
    xx = np.linspace(0.0, 1.0, bw)[None, :]
    yy = np.linspace(0.0, 1.0, bh)[:, None]
    t = np.clip(xx * 0.55 + yy * 0.45, 0.0, 1.0) if ai_accent else yy
    grad = np.zeros((bh, bw, 4), dtype=np.uint8)
    for c in range(3):
        grad[:, :, c] = np.clip(tl_rgb[c] * (1.0 - t) + br_rgb[c] * t, 0, 255).astype(np.uint8)
    grad[:, :, 3] = 255
    if grain > 0:
        grad = _add_paper_grain(grad, strength=grain, seed=len(out_name) * 17)
    body = Image.fromarray(grad, mode="RGBA")
    body.putalpha(_rounded_mask(bw, bh, R))

    # 4. Crisp inner hairline + outer deep-espresso/gold keyline
    rim = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim)
    if inner_rim_rgba is not None:
        rd.rounded_rectangle([2 * S, 2 * S, bw - 1 - 2 * S, bh - 1 - 2 * S], radius=max(8, R - 2 * S), outline=inner_rim_rgba, width=max(1, int(1.0 * S)))
    rim_w = max(2, int((2.2 if ai_accent else 1.6) * S))
    rd.rounded_rectangle([0, 0, bw - 1, bh - 1], radius=R, outline=outer_rim_rgba, width=rim_w)
    body = Image.alpha_composite(body, rim)

    # 5. Golden 4-point compass sparkle emblem for Midnight-Teal AI pills
    if ai_accent:
        sp = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
        sd = ImageDraw.Draw(sp)
        _draw_sparkle_star(sd, 18 * S, bh * 0.50, 8.0 * S, 2.3 * S, (246, 183, 60, 255))
        _draw_sparkle_star(sd, 28 * S, bh * 0.30, 3.8 * S, 1.1 * S, (255, 240, 186, 235))
        body = Image.alpha_composite(body, sp)

    canvas.paste(body, (bx0, by0), body)
    out = canvas.resize((w, h), Image.Resampling.LANCZOS)
    out.save(os.path.join(ASSETS_DIR, out_name), "PNG")
    print(f"Saved {out_name} ({w}x{h})")


def make_cardstock_panel(
    out_name: str,
    w: int,
    h: int,
    bg_rgba: tuple = (252, 246, 234, 242),
    rim_rgba: tuple = (78, 52, 32, 195),
    radius: int = 24,
    shadow_alpha: int = 62,
):
    """Render a 3x supersampled warm matte cardstock panel with paper grain & espresso hairline."""
    S = 3
    W, H = w * S, h * S
    R = radius * S
    pad = 6 * S
    bx0, by0, bx1, by1 = pad, pad, W - pad, H - pad - 3 * S
    bw, bh = bx1 - bx0, by1 - by0

    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([bx0, by0 + 4 * S, bx1, by1 + 6 * S], radius=R, fill=(42, 28, 16, shadow_alpha))
    sh = sh.filter(ImageFilter.GaussianBlur(radius=3.5 * S))
    canvas = Image.alpha_composite(canvas, sh)

    arr = np.zeros((bh, bw, 4), dtype=np.uint8)
    arr[:, :, 0] = bg_rgba[0]
    arr[:, :, 1] = bg_rgba[1]
    arr[:, :, 2] = bg_rgba[2]
    arr[:, :, 3] = bg_rgba[3]
    arr = _add_paper_grain(arr, strength=3.0, seed=len(out_name) * 31)
    card = Image.fromarray(arr, mode="RGBA")
    card.putalpha(_rounded_mask(bw, bh, R))
    # Preserve panel translucency inside mask
    c_arr = np.array(card, dtype=np.uint8)
    c_arr[:, :, 3] = np.minimum(c_arr[:, :, 3], bg_rgba[3])
    card = Image.fromarray(c_arr, mode="RGBA")

    rim = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    ImageDraw.Draw(rim).rounded_rectangle([0, 0, bw - 1, bh - 1], radius=R, outline=rim_rgba, width=max(2, int(1.4 * S)))
    card = Image.alpha_composite(card, rim)

    canvas.paste(card, (bx0, by0), card)
    out = canvas.resize((w, h), Image.Resampling.LANCZOS)
    out.save(os.path.join(ASSETS_DIR, out_name), "PNG")
    print(f"Saved {out_name} ({w}x{h})")


def _load_cn_font(size: int) -> ImageFont.FreeTypeFont:
    for p in (r"C:\Windows\Fonts\msyhbd.ttc", r"C:\Windows\Fonts\simhei.ttf", r"C:\Windows\Fonts\msyh.ttc"):
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, size=size)
            except Exception:
                pass
    return ImageFont.load_default()


def make_editorial_logo(out_name: str = "ui_signboard.png", w: int = 460, h: int = 168):
    """Render an editorial double-keylined sticker logo with playful -2.5 deg tilt & Midnight-Teal pill."""
    S = 3
    W, H = w * S, h * S
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))

    font_title = _load_cn_font(58 * S)
    font_sub = _load_cn_font(15 * S)
    title_txt = "喵喵筑梦镇"
    sub_txt = "MEOWBURG · 筑梦物语"

    tmp = ImageDraw.Draw(canvas)
    tb = tmp.textbbox((0, 0), title_txt, font=font_title)
    tw, th = tb[2] - tb[0], tb[3] - tb[1]
    tx = (W - tw) // 2 - tb[0] - 8 * S
    ty = 20 * S - tb[1]

    # Build unrotated title sticker layer for clean double keyline
    title_layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    td = ImageDraw.Draw(title_layer)
    # Outer espresso keyline (#3B2818)
    td.text((tx, ty), title_txt, font=font_title, fill=(59, 40, 24, 255), stroke_width=10 * S, stroke_fill=(59, 40, 24, 255))
    # Inner warm-ivory cushion (#FFFBF0)
    td.text((tx, ty), title_txt, font=font_title, fill=(255, 251, 240, 255), stroke_width=6 * S, stroke_fill=(255, 251, 240, 255))

    # Warm tangerine-honey gradient fill
    mask_im = Image.new("L", (W, H), 0)
    ImageDraw.Draw(mask_im).text((tx, ty), title_txt, font=font_title, fill=255)
    yy = np.linspace(0.0, 1.0, H)[:, None]
    t_fill = np.clip((yy - 0.12) / 0.42, 0.0, 1.0)
    top_c, bot_c = (255, 186, 66), (236, 98, 56)
    g_arr = np.zeros((H, W, 4), dtype=np.uint8)
    for c in range(3):
        g_arr[:, :, c] = np.clip(top_c[c] * (1.0 - t_fill) + bot_c[c] * t_fill, 0, 255).astype(np.uint8)
    g_arr[:, :, 3] = np.array(mask_im, dtype=np.uint8)
    title_layer = Image.alpha_composite(title_layer, Image.fromarray(g_arr, mode="RGBA"))

    # Golden sparkle accents
    acc = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ad = ImageDraw.Draw(acc)
    _draw_sparkle_star(ad, tx + tw + 20 * S, ty + 16 * S, 9.5 * S, 2.6 * S, (246, 183, 60, 255))
    _draw_sparkle_star(ad, tx - 16 * S, ty + 28 * S, 6.5 * S, 1.8 * S, (255, 251, 240, 245))
    title_layer = Image.alpha_composite(title_layer, acc)

    # Playful -2.5 deg editorial tilt + warm offset drop shadow
    tilted = title_layer.rotate(2.5, resample=Image.Resampling.BICUBIC, center=(W // 2, H // 2 - 10 * S))
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sh_alpha = tilted.split()[3]
    sh_solid = Image.new("RGBA", (W, H), (42, 28, 16, 110))
    sh.paste(sh_solid, (3 * S, 5 * S), sh_alpha)
    sh = sh.filter(ImageFilter.GaussianBlur(radius=2.5 * S))
    canvas = Image.alpha_composite(canvas, sh)
    canvas = Image.alpha_composite(canvas, tilted)

    # Asymmetric Midnight-Teal + Gold rim pill subtitle tucked slightly right
    sb = tmp.textbbox((0, 0), sub_txt, font=font_sub)
    sw, sh_t = sb[2] - sb[0], sb[3] - sb[1]
    pw, ph = sw + 34 * S, sh_t + 16 * S
    px0, py0 = (W - pw) // 2 + 24 * S, ty + th + 18 * S

    pill_sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(pill_sh).rounded_rectangle([px0, py0 + 3 * S, px0 + pw, py0 + ph + 4 * S], radius=ph // 2, fill=(24, 34, 42, 90))
    pill_sh = pill_sh.filter(ImageFilter.GaussianBlur(radius=2 * S))
    canvas = Image.alpha_composite(canvas, pill_sh)

    pill = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    pd = ImageDraw.Draw(pill)
    pd.rounded_rectangle([px0, py0, px0 + pw, py0 + ph], radius=ph // 2, fill=(26, 83, 98, 250), outline=(246, 183, 60, 255), width=2 * S)
    pd.text((px0 + (pw - sw) // 2 - sb[0], py0 + (ph - sh_t) // 2 - sb[1]), sub_txt, font=font_sub, fill=(255, 251, 240, 255))
    canvas = Image.alpha_composite(canvas, pill)

    out = canvas.resize((w, h), Image.Resampling.LANCZOS)
    out.save(os.path.join(ASSETS_DIR, out_name), "PNG")
    print(f"Saved {out_name} ({w}x{h})")


def main():
    # Primary Botanical Forest-Emerald CTA with espresso keyline
    make_editorial_pill("ui_btn_green.png",      280, 74, (36, 162, 102), (24, 128, 78), (18, 92, 56))
    make_editorial_pill("ui_btn_green_over.png", 280, 74, (46, 178, 114), (32, 144, 88), (22, 106, 64))
    make_editorial_pill("ui_btn_green_down.png", 280, 74, (28, 142, 88),  (20, 112, 68), (14, 82, 48), lip_px=2, press_shift=3)

    # Signature Editorial AI Accent: Deep Midnight-Teal + Honey-Gold rim + compass star
    make_editorial_pill("ui_btn_amber.png",      280, 74, (26, 83, 98), (16, 57, 69), (10, 38, 46), outer_rim_rgba=(246, 183, 60, 255), inner_rim_rgba=None, ai_accent=True)
    make_editorial_pill("ui_btn_amber_over.png", 280, 74, (34, 98, 116), (22, 70, 84), (14, 48, 58), outer_rim_rgba=(255, 206, 98, 255), inner_rim_rgba=None, ai_accent=True)
    make_editorial_pill("ui_btn_amber_down.png", 280, 74, (20, 68, 82),  (12, 46, 56), (8, 30, 38),  outer_rim_rgba=(232, 166, 48, 255), inner_rim_rgba=None, lip_px=2, press_shift=3, ai_accent=True)

    # Warm Matte Cardstock Utility Pills
    make_editorial_pill("ui_btn_cream.png",      280, 74, (253, 248, 238), (244, 235, 218), (206, 190, 166), outer_rim_rgba=(78, 52, 32, 205), inner_rim_rgba=(255, 255, 255, 190), shadow_alpha=54)
    make_editorial_pill("ui_btn_cream_over.png", 280, 74, (255, 252, 245), (250, 242, 228), (216, 200, 176), outer_rim_rgba=(78, 52, 32, 225), inner_rim_rgba=(255, 255, 255, 210), shadow_alpha=54)
    make_editorial_pill("ui_btn_cream_down.png", 280, 74, (244, 236, 220), (234, 222, 202), (194, 178, 154), outer_rim_rgba=(78, 52, 32, 205), inner_rim_rgba=(255, 255, 255, 150), lip_px=2, press_shift=3, shadow_alpha=42)

    # Warm Matte Cardstock HUD Pills, Panels & Card Slots
    make_cardstock_panel("ui_pill_hud.png",    200, 56,  bg_rgba=(252, 246, 234, 244), rim_rgba=(78, 52, 32, 195), radius=24, shadow_alpha=52)
    make_cardstock_panel("ui_panel_cream.png", 360, 220, bg_rgba=(252, 246, 234, 238), rim_rgba=(78, 52, 32, 185), radius=24, shadow_alpha=62)
    make_cardstock_panel("ui_card_slot.png",   180, 132, bg_rgba=(253, 248, 238, 245), rim_rgba=(78, 52, 32, 195), radius=22, shadow_alpha=56)
    make_editorial_logo("ui_signboard.png", 460, 168)


if __name__ == "__main__":
    main()
