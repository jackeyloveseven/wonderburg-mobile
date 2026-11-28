import os

assets_root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "assets"))
out_path = os.path.join(assets_root, "asset_index.txt")

entries = {}
for dp, _, fns in os.walk(assets_root):
    for fn in fns:
        if fn == "asset_index.txt":
            continue
        full = os.path.join(dp, fn)
        rel = os.path.relpath(full, assets_root).replace("\\", "/")
        low = rel.lower()
        entries[low] = rel
        stem, ext = os.path.splitext(low)
        if ext in (".png", ".jpg", ".ogg", ".txt", ".xml", ".met", ".cfg"):
            # Prefer .png over .jpg if both existed, though original game only has one per stem
            if stem not in entries or ext == ".png":
                entries[stem] = rel

with open(out_path, "w", encoding="utf-8", newline="\n") as f:
    for k in sorted(entries.keys()):
        f.write(f"{k}\t{entries[k]}\n")

print(f"Generated {out_path} with {len(entries)} keys")
