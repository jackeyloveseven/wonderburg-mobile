import math
import os
import sys
import numpy as np
from PIL import Image

_REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(_REPO_ROOT, "assets", "meowburg"))
TEMP = os.environ["TEMP"]


def main():
    roads_only = ("--roads-only" in sys.argv)
    # 1. Coast feathering (44px soft sand-to-meadow fade!)
    raw_coast = os.path.join(TEMP, "_coast_v5_raw.png")
    if (not roads_only) and os.path.exists(raw_coast):
        im = Image.open(raw_coast).convert("RGBA")
        arr = np.array(im, dtype=np.float32)
        fade = np.clip(np.linspace(0.0, 1.0, 44, dtype=np.float32), 0.0, 1.0)[:, None]
        arr[:44, :, 3] *= (fade ** 1.2)
        Image.fromarray(arr.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "coast_shore.png"))
        print("Saved v5 coast_shore.png")

    # 2. Road earthen/moss shoulder tile (128x56)
    W, H = 128, 56
    arr = np.zeros((H, W, 4), dtype=np.float32)
    yy = np.linspace(-1.0, 1.0, H, dtype=np.float32)[:, None]
    xx = np.linspace(0.0, math.pi * 2.0, W, dtype=np.float32)[None, :]
    wobble = 0.06 * np.sin(xx * 2.0) + 0.04 * np.cos(xx * 3.0)
    dist = np.abs(yy - wobble)
    alpha = np.clip(1.0 - np.clip((dist - 0.54) / 0.44, 0.0, 1.0), 0.0, 1.0) ** 1.4
    arr[:, :, 0] = 174.0 - 16.0 * dist
    arr[:, :, 1] = 152.0 - 10.0 * dist
    arr[:, :, 2] = 112.0 - 12.0 * dist
    arr[:, :, 3] = alpha * 185.0
    Image.fromarray(arr.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "road_seg_base.png"))

    # 3. Cobble flagstone strip (128x44) with soft 8px end feathering for seamless corners
    raw_cob = os.path.join(TEMP, "_cobble_v5_raw.png")
    if os.path.exists(raw_cob):
        cim = Image.open(raw_cob).convert("RGBA").resize((128, 44), Image.LANCZOS)
        carr = np.array(cim, dtype=np.float32)
        cy = np.abs(np.linspace(-1.0, 1.0, 44, dtype=np.float32))[:, None]
        carr[:, :, 3] *= np.clip(1.0 - np.clip((cy - 0.72) / 0.28, 0.0, 1.0), 0.0, 1.0)
        ex = np.minimum(np.arange(128, dtype=np.float32) + 1.0, 128.0 - np.arange(128, dtype=np.float32)) / 8.0
        carr[:, :, 3] *= np.clip(ex, 0.0, 1.0)[None, :]
        Image.fromarray(carr.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "road_seg_cobble.png"))
        cim.resize((96, 44), Image.LANCZOS).save(os.path.join(ASSETS_DIR, "road_stone.png"))
        print("Saved v5 cobble & road_stone")

    # 3b. Dedicated Vertical Cobble strip (44x128) with soft 8px vertical end feathering
    raw_cob_v = os.path.join(TEMP, "_cobble_v_v5_raw.png")
    if os.path.exists(raw_cob_v):
        cvim = Image.open(raw_cob_v).convert("RGBA").resize((44, 128), Image.LANCZOS)
        cvarr = np.array(cvim, dtype=np.float32)
        cx = np.abs(np.linspace(-1.0, 1.0, 44, dtype=np.float32))[None, :]
        cvarr[:, :, 3] *= np.clip(1.0 - np.clip((cx - 0.72) / 0.28, 0.0, 1.0), 0.0, 1.0)
        ey = np.minimum(np.arange(128, dtype=np.float32) + 1.0, 128.0 - np.arange(128, dtype=np.float32)) / 8.0
        cvarr[:, :, 3] *= np.clip(ey, 0.0, 1.0)[:, None]
        Image.fromarray(cvarr.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "road_seg_cobble_v.png"))
        print("Saved v5 road_seg_cobble_v.png")

    # 4. Node cap rosette (64x64)
    raw_cap = os.path.join(TEMP, "_cap_v5_raw.png")
    if os.path.exists(raw_cap):
        cap_im = Image.open(raw_cap).convert("RGBA").resize((64, 64), Image.LANCZOS)
        cap_arr = np.array(cap_im, dtype=np.float32)
        yy, xx = np.mgrid[0:64, 0:64].astype(np.float32)
        rad = np.hypot((xx - 31.5) / 31.5, (yy - 31.5) / 31.5)
        cap_arr[:, :, 3] *= np.clip(1.0 - np.clip((rad - 0.72) / 0.28, 0.0, 1.0), 0.0, 1.0)
        Image.fromarray(cap_arr.astype(np.uint8), "RGBA").save(os.path.join(ASSETS_DIR, "road_node_cap.png"))

    # 5. Title crops
    wide_p = os.path.join(ASSETS_DIR, "title_wide_bg.jpg")
    if (not roads_only) and os.path.exists(wide_p):
        im_w = Image.open(wide_p).convert("RGB")
        im_c = im_w.crop((165, 0, 165 + 1376, 768))
        im_c.save(os.path.join(ASSETS_DIR, "title_bg.jpg"), quality=94)
        im_c.save(os.path.join(ASSETS_DIR, "bg_meadow.jpg"), quality=92)
        print("Saved title_bg.jpg & bg_meadow.jpg")

    # Report top margins on all bg_hills_far* and bg_meadow_* to prove ZERO top-edge clipping!
    for fn in ("bg_hills_far.png", "bg_hills_far_maple.png", "bg_hills_far_snow.png", "bg_hills_far_night.png",
               "bg_meadow_ground.png", "bg_meadow_maple.png", "bg_meadow_snow.png", "bg_meadow_night.png"):
        p = os.path.join(ASSETS_DIR, fn)
        if os.path.exists(p):
            im = Image.open(p)
            print(f"  {fn:26s} size={im.size} bbox={im.getbbox()}")


if __name__ == "__main__":
    main()
