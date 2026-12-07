"""
Animal Crossing x Party Animals soft-clay & candy-pill UI asset generator.
Eliminates all dashed-line borders and hard strokes, replacing them with
3x supersampled anti-aliased rounded capsules, soft velvet top highlights,
tactile 3D bottom lip shading, and gentle ambient drop shadows.
"""

import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(REPO_ROOT, "assets", "meowburg"))


def _rounded_mask(w: int, h: int, r: int) -> Image.Image:
    m = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(m)
    d.rounded_rectangle([0, 0, w - 1, h - 1], radius=r, fill=255)
    return m


def make_candy_button(
    out_name: str,
    w: int,
    h: int,
    top_rgb: tuple,
    bot_rgb: tuple,
    lip_rgb: tuple,
    rim_rgb: tuple,
    radius: int = 30,
    lip_px: int = 5,
    press_shift: int = 0,
    shadow_alpha: int = 72,
):
    """Render a 3x supersampled tactile 3D soft-clay candy capsule button."""
    S = 3
    W, H = w * S, h * S
    R = radius * S
    pad_x, pad_top, pad_bot = 6 * S, (4 + press_shift) * S, (9 - min(4, press_shift)) * S
    bx0, by0, bx1, by1 = pad_x, pad_top, W - pad_x, H - pad_bot
    bw, bh = bx1 - bx0, by1 - by0

    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))

    # 1. Soft ambient drop shadow beneath the capsule
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    sd.rounded_rectangle([bx0, by0 + 4 * S, bx1, by1 + 5 * S], radius=R, fill=(32, 42, 58, shadow_alpha))
    sh = sh.filter(ImageFilter.GaussianBlur(radius=4 * S))
    canvas = Image.alpha_composite(canvas, sh)

    # 2. Tactile 3D bottom lip (extruded soft-clay base)
    lip = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ld = ImageDraw.Draw(lip)
    ld.rounded_rectangle([bx0, by0 + lip_px * S, bx1, by1 + lip_px * S], radius=R, fill=lip_rgb + (255,))
    canvas = Image.alpha_composite(canvas, lip)

    # 3. Main capsule body with vertical velvet gradient
    body = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    yy = np.linspace(0.0, 1.0, bh)[:, None]
    grad = np.zeros((bh, bw, 4), dtype=np.uint8)
    for c in range(3):
        grad[:, :, c] = np.clip(top_rgb[c] * (1.0 - yy) + bot_rgb[c] * yy, 0, 255).astype(np.uint8)
    grad[:, :, 3] = 255
    body = Image.fromarray(grad, mode="RGBA")
    mask = _rounded_mask(bw, bh, R)
    body.putalpha(mask)

    # 4. Top glossy/velvet highlight band (soft inner sheen, zero hard borders)
    hi = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hi)
    hd.rounded_rectangle(
        [6 * S, 3 * S, bw - 6 * S, int(bh * 0.44)],
        radius=max(8, int(R * 0.72)),
        fill=(255, 255, 255, 72),
    )
    hi = hi.filter(ImageFilter.GaussianBlur(radius=2.5 * S))
    hi_arr = np.array(hi, dtype=np.uint8)
    hi_arr[:, :, 3] = np.minimum(hi_arr[:, :, 3], np.array(mask, dtype=np.uint8))
    body = Image.alpha_composite(body, Image.fromarray(hi_arr, mode="RGBA"))

    # 5. Subtle 1.5px inner rim for crisp readability against grass/snow/sky
    rim = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim)
    rd.rounded_rectangle([0, 0, bw - 1, bh - 1], radius=R, outline=rim_rgb + (180,), width=max(2, int(1.4 * S)))
    body = Image.alpha_composite(body, rim)

    canvas.paste(body, (bx0, by0), body)
    out = canvas.resize((w, h), Image.Resampling.LANCZOS)
    out_p = os.path.join(ASSETS_DIR, out_name)
    out.save(out_p, "PNG")
    print(f"Saved {out_name} ({w}x{h})")


def make_frosted_panel(
    out_name: str,
    w: int,
    h: int,
    bg_rgba: tuple = (254, 250, 240, 236),
    rim_rgba: tuple = (228, 214, 188, 220),
    lip_rgba: tuple = (212, 196, 168, 220),
    radius: int = 26,
    lip_px: int = 4,
    shadow_alpha: int = 62,
):
    """Render a 3x supersampled ACNH frosted-cream bubble panel (zero dashed lines)."""
    S = 3
    W, H = w * S, h * S
    R = radius * S
    pad = 6 * S
    bx0, by0, bx1, by1 = pad, pad, W - pad, H - pad - lip_px * S

    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    sd.rounded_rectangle([bx0, by0 + 4 * S, bx1, by1 + (lip_px + 4) * S], radius=R, fill=(28, 36, 52, shadow_alpha))
    sh = sh.filter(ImageFilter.GaussianBlur(radius=4 * S))
    canvas = Image.alpha_composite(canvas, sh)

    if lip_px > 0:
        lip = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ld = ImageDraw.Draw(lip)
        ld.rounded_rectangle([bx0, by0 + lip_px * S, bx1, by1 + lip_px * S], radius=R, fill=lip_rgba)
        canvas = Image.alpha_composite(canvas, lip)

    panel = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    pd = ImageDraw.Draw(panel)
    pd.rounded_rectangle([bx0, by0, bx1, by1], radius=R, fill=bg_rgba, outline=rim_rgba, width=max(2, int(1.5 * S)))
    canvas = Image.alpha_composite(canvas, panel)

    out = canvas.resize((w, h), Image.Resampling.LANCZOS)
    out.save(os.path.join(ASSETS_DIR, out_name), "PNG")
    print(f"Saved {out_name} ({w}x{h})")


def make_wood_signboard(out_name: str = "ui_signboard.png", w: int = 460, h: int = 168):
    """Render a sculpted ACNH warm-wood signboard with subtle gold corner rivets (zero harsh black lines)."""
    S = 2
    W, H = w * S, h * S
    R = 28 * S
    pad = 8 * S
    bx0, by0, bx1, by1 = pad, pad, W - pad, H - pad - 6 * S

    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    sd.rounded_rectangle([bx0, by0 + 5 * S, bx1, by1 + 10 * S], radius=R, fill=(28, 36, 52, 85))
    sh = sh.filter(ImageFilter.GaussianBlur(radius=5 * S))
    canvas = Image.alpha_composite(canvas, sh)

    # Outer caramel wood lip & frame
    d_base = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    db = ImageDraw.Draw(d_base)
    db.rounded_rectangle([bx0, by0 + 5 * S, bx1, by1 + 5 * S], radius=R, fill=(148, 88, 42, 255))
    db.rounded_rectangle([bx0, by0, bx1, by1], radius=R, fill=(214, 148, 78, 255), outline=(176, 112, 52, 255), width=2 * S)
    # Inner warm cream plaque
    in_pad = 12 * S
    db.rounded_rectangle(
        [bx0 + in_pad, by0 + in_pad, bx1 - in_pad, by1 - in_pad],
        radius=max(12, R - 10 * S),
        fill=(254, 246, 224, 255),
        outline=(232, 206, 160, 255),
        width=2 * S,
    )
    # 4 cute golden corner studs
    stud_off = 22 * S
    for sx in (bx0 + stud_off, bx1 - stud_off):
        for sy in (by0 + stud_off, by1 - stud_off):
            r_s = 5 * S
            db.ellipse([sx - r_s, sy - r_s, sx + r_s, sy + r_s], fill=(242, 186, 68, 255), outline=(184, 126, 36, 255), width=S)

    # Top-center cute golden paw-crest medallion on the wood rim
    cx, cy = W // 2, by0 + 10 * S
    db.ellipse([cx - 16 * S, cy - 12 * S, cx + 16 * S, cy + 12 * S], fill=(248, 198, 82, 255), outline=(184, 126, 36, 255), width=max(2, S))
    db.ellipse([cx - 6 * S, cy - 2 * S, cx + 6 * S, cy + 7 * S], fill=(166, 98, 42, 255))
    for tx, ty in ((-7, -5), (-2, -8), (3, -8), (8, -5)):
        db.ellipse([cx + (tx - 2) * S, cy + (ty - 2) * S, cx + (tx + 2) * S, cy + (ty + 2) * S], fill=(166, 98, 42, 255))

    canvas = Image.alpha_composite(canvas, d_base)
    out = canvas.resize((w, h), Image.Resampling.LANCZOS)
    out.save(os.path.join(ASSETS_DIR, out_name), "PNG")
    print(f"Saved {out_name} ({w}x{h})")


def main():
    # Green candy buttons (ACNH mint-leaf green)
    make_candy_button("ui_btn_green.png",      280, 74, (132, 214, 108), (94, 182, 74),  (68, 142, 52), (82, 156, 62))
    make_candy_button("ui_btn_green_over.png", 280, 74, (148, 226, 124), (108, 196, 86), (76, 154, 58), (96, 174, 72))
    make_candy_button("ui_btn_green_down.png", 280, 74, (116, 198, 92),  (84, 168, 66),  (64, 134, 48), (74, 146, 56), lip_px=2, press_shift=3)

    # Amber candy buttons (Party Animals honey-tangerine)
    make_candy_button("ui_btn_amber.png",      280, 74, (254, 206, 94),  (242, 166, 52), (198, 124, 32), (218, 146, 46))
    make_candy_button("ui_btn_amber_over.png", 280, 74, (255, 220, 118), (248, 182, 72), (210, 136, 40), (230, 160, 58))
    make_candy_button("ui_btn_amber_down.png", 280, 74, (240, 190, 78),  (226, 150, 42), (186, 114, 28), (206, 136, 42), lip_px=2, press_shift=3)

    # Cream candy buttons (soft milky ivory, zero dashed lines)
    make_candy_button("ui_btn_cream.png",      280, 74, (255, 253, 246), (248, 240, 222), (216, 200, 172), (228, 214, 188))
    make_candy_button("ui_btn_cream_over.png", 280, 74, (255, 255, 252), (252, 246, 232), (224, 208, 182), (236, 222, 196))
    make_candy_button("ui_btn_cream_down.png", 280, 74, (246, 240, 226), (238, 228, 208), (204, 188, 160), (218, 204, 178), lip_px=2, press_shift=3)

    # Floating HUD pill, frosted panels, card slot, and signboard
    make_frosted_panel("ui_pill_hud.png",   200, 56, bg_rgba=(255, 253, 247, 242), rim_rgba=(226, 212, 186, 230), lip_rgba=(208, 192, 162, 225), radius=24, lip_px=3, shadow_alpha=54)
    make_frosted_panel("ui_panel_cream.png", 360, 220, bg_rgba=(254, 251, 244, 232), rim_rgba=(228, 214, 188, 220), lip_rgba=(210, 194, 164, 215), radius=26, lip_px=4, shadow_alpha=64)
    make_frosted_panel("ui_card_slot.png",  180, 132, bg_rgba=(255, 252, 245, 242), rim_rgba=(224, 208, 180, 230), lip_rgba=(204, 186, 156, 230), radius=22, lip_px=4, shadow_alpha=58)
    make_wood_signboard("ui_signboard.png", 460, 168)


if __name__ == "__main__":
    main()
