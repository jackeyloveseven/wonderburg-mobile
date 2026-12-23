import os
from PIL import Image

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(REPO_ROOT, "assets", "meowburg"))
PLUSH_RAW = os.path.join(os.environ.get("TEMP", "."), "meow3d_plush_v6_raw")


def main():
    for sp in (4, 5, 6):
        for view in ("side", "front", "back"):
            strip = Image.new("RGBA", (1024, 128), (0, 0, 0, 0))
            for f in range(8):
                raw = os.path.join(PLUSH_RAW, f"cat_v{sp}_{view}_f{f}.png")
                if not os.path.exists(raw):
                    raise FileNotFoundError(raw)
                im = Image.open(raw).convert("RGBA").resize((128, 128), Image.LANCZOS)
                strip.paste(im, (f * 128, 0))
            out = os.path.join(ASSETS_DIR, f"cat_v{sp}_{view}_walk.png")
            strip.save(out)
            print(f"Saved {out} size={strip.size}")


if __name__ == "__main__":
    main()
