import os
from PIL import Image

_REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS_DIR = os.environ.get("MEOW_ASSETS_DIR", os.path.join(_REPO_ROOT, "assets", "meowburg"))
CAT_RAW = os.path.join(os.environ["TEMP"], "meow3d_cats_v5_raw")


def assemble_sheet(prefix, out_name, cel_sz=(128, 128)):
    sheet = Image.new("RGBA", (cel_sz[0] * 4, cel_sz[1]), (0, 0, 0, 0))
    for f in range(4):
        fp = os.path.join(CAT_RAW, f"{prefix}_f{f}.png")
        if not os.path.exists(fp):
            print("Missing cat frame:", fp)
            return
        im = Image.open(fp).convert("RGBA").resize(cel_sz, Image.LANCZOS)
        sheet.paste(im, (f * cel_sz[0], 0), im)
    sheet.save(os.path.join(ASSETS_DIR, out_name))
    print("Saved sheet:", out_name, "bbox=", sheet.getbbox())


def main():
    for breed in (1, 2, 3):
        for view in ("side", "front", "back"):
            assemble_sheet(f"cat_v{breed}_{view}", f"cat_v{breed}_{view}_walk.png", (128, 128))
        s0 = Image.open(os.path.join(CAT_RAW, f"cat_v{breed}_side_f1.png")).convert("RGBA").resize((88, 88), Image.LANCZOS)
        s0.save(os.path.join(ASSETS_DIR, f"cat_villager_{breed}.png"))
        f0 = Image.open(os.path.join(CAT_RAW, f"cat_v{breed}_front_f1.png")).convert("RGBA").resize((88, 88), Image.LANCZOS)
        f0.save(os.path.join(ASSETS_DIR, f"cat_v{breed}_front.png"))
        b0 = Image.open(os.path.join(CAT_RAW, f"cat_v{breed}_back_f1.png")).convert("RGBA").resize((88, 88), Image.LANCZOS)
        b0.save(os.path.join(ASSETS_DIR, f"cat_v{breed}_back.png"))

    assemble_sheet("cat_worker_walk", "cat_worker_walk.png", (128, 128))
    assemble_sheet("cat_worker_work", "cat_worker_work.png", (128, 128))

    hero_p = os.path.join(CAT_RAW, "cat_hero_standing.png")
    if os.path.exists(hero_p):
        him = Image.open(hero_p).convert("RGBA")
        h_out = him.resize((164, 178), Image.LANCZOS)
        h_out.save(os.path.join(ASSETS_DIR, "cat_hero_standing.png"))
        him.resize((128, 148), Image.LANCZOS).save(os.path.join(ASSETS_DIR, "cat_worker.png"))
        print("Saved hero bbox=", h_out.getbbox())

    mal_p = os.path.join(CAT_RAW, "cat_mallet.png")
    if os.path.exists(mal_p):
        Image.open(mal_p).convert("RGBA").resize((64, 80), Image.LANCZOS).save(os.path.join(ASSETS_DIR, "cat_mallet.png"))
    print("Postprocessed all v5 3D plush cats!")


if __name__ == "__main__":
    main()
