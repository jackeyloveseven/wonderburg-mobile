"""
AI Asset Generator Client for Meowburg 2.5D Commercial Art Overhaul.
Reads AI_IMAGE_API_KEY and AI_IMAGE_API_BASE from environment variables (never hardcoded).
"""

import argparse
import base64
import json
import os
import sys
import time
import urllib.error
import urllib.request
import uuid

RAW_DIR = r"C:\Users\machine\.gemini\antigravity\brain\b7bf72b6-086d-4ba3-a6de-d5b7613a1e70\scratch\ai_raw"
REF_HOUSE1 = r"C:\Users\machine\.gemini\antigravity\brain\b7bf72b6-086d-4ba3-a6de-d5b7613a1e70\raw_house_1_1796572881530.jpg"
UA = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"

STYLE_BASE = (
    "Commercial-grade Nintendo Animal Crossing New Horizons and Party Animals 3D miniature diorama style, "
    "soft velvety matte clay and painted caramel wood textures, warm top-left 45-degree sunlight, "
    "gentle blue-grey ambient shadows, ZERO black ink outlines, ZERO low-poly flat facets, ultra clean handcrafted toybox craft."
)

ISOLATED_BG = (
    "CRITICAL BACKGROUND RULE: Single isolated object perfectly centered on a PURE FLAT SOLID #FFFFFF WHITE background, "
    "NO ground patch, NO grass floor, NO cast shadow on the floor, NO border, NO text, crisp complete silhouette with generous pure white margin on all 4 sides."
)

ASSETS = {
    # --- Backdrops (1536x1024 landscape) ---
    "raw_meadow_day": (
        "bg", "1536x1024", None,
        "Wide top-down 3/4 isometric diorama terrain backdrop (38-degree pitch) for a cozy town-builder game. "
        "Top 18% strip: soft pale sky-blue transition along the top edge behind gentle sunlit rolling green foothills covered in soft fluffy layered oak and pine trees along the upper ridge. "
        "Bottom 82%: a wide, gently undulating sunlit lush spring meadow with soft velvety grass texture, subtle clover patches, warm sunlit clearing, and tiny pastel wildflowers and small mossy pebbles near the edges and corners. "
        "CRITICAL: Keep the central playable meadow completely OPEN and CLEAN (NO houses, NO roads, NO fences, NO characters, NO UI, NO text). " + STYLE_BASE
    ),
    "raw_meadow_maple": (
        "bg", "1536x1024", "raw_meadow_day.png",
        "Wide top-down 3/4 isometric diorama terrain backdrop (38-degree pitch) in warm golden autumn season. "
        "Top 18% strip: soft warm pale-lavender-blue sky edge behind gentle rolling hills covered in glowing amber, tangerine, and honey-gold autumn maple and pine trees along the upper ridge. "
        "Bottom 82%: a wide, gently undulating sunlit autumn meadow in warm olive-gold and mossy sage tones with scattered fallen orange maple leaves and tiny pebbles near edges and corners. "
        "CRITICAL: Central playable meadow MUST remain completely OPEN and CLEAN (NO houses, NO roads, NO fences, NO characters, NO UI, NO text). " + STYLE_BASE
    ),
    "raw_meadow_snow": (
        "bg", "1536x1024", "raw_meadow_day.png",
        "Wide top-down 3/4 isometric diorama terrain backdrop (38-degree pitch) in bright crisp winter snow season. "
        "Top 18% strip: clear pale winter-blue sky edge behind gentle snow-blanketed rolling hills with frosted spruce-teal pine trees topped with fluffy white snow caps along the upper ridge. "
        "Bottom 82%: a wide, gently undulating sunlit snowy meadow with bright warm-white snow highlights and clean cool sky-blue shadows (vivid and luminous, NEVER muddy grey), tiny snow-dusted pebbles near corners. "
        "CRITICAL: Central playable area MUST remain completely OPEN and CLEAN (NO houses, NO roads, NO fences, NO characters, NO UI, NO text). " + STYLE_BASE
    ),
    "raw_meadow_night": (
        "bg", "1536x1024", "raw_meadow_day.png",
        "Wide top-down 3/4 isometric diorama terrain backdrop (38-degree pitch) in peaceful starlit moonlight night. "
        "Top 18% strip: deep midnight indigo sky edge behind moonlit rolling hills with dark sapphire-teal woodland silhouettes along the upper ridge. "
        "Bottom 82%: a wide, gently undulating moonlit deep-blue-green meadow bathed in soft cool silver-blue moonlight and subtle atmospheric depth, tiny glowing firefly specks near edges. "
        "CRITICAL: Central playable area MUST remain completely OPEN and CLEAN (NO houses, NO roads, NO fences, NO characters, NO UI, NO text). " + STYLE_BASE
    ),
    "raw_hills_far_day": (
        "bg", "1536x1024", None,
        "Wide panoramic distant rolling green hills and soft fluffy layered pine & oak treeline silhouette strip for a 2.5D diorama horizon. "
        "The bottom 45% shows gentle layered blue-green and spring-green hills topped with fluffy rounded clay trees; "
        "the top 55% is a clean flat solid pale sky-blue (#C8E4F8) empty sky with generous margin above all treetops. NO houses, NO roads, NO clouds, NO text. " + STYLE_BASE
    ),
    "raw_title_wide": (
        "bg", "1536x1024", None,
        "Cheerful 16:9 storybook 3D diorama title screen panorama of a cozy hillside meadow village under a bright sky-blue gradient with soft fluffy marshmallow clouds. "
        "Rolling lush spring-green foothills with layered fluffy clay woodland in the background, a curving warm cobblestone garden path in the foreground, and open sunny grass lawns on the left-center where game UI and animated cottages will be placed. "
        "NO text, NO UI, NO characters, NO houses blocking the foreground. " + STYLE_BASE
    ),

    # --- Foliage (1024x1024 isolated white bg) ---
    "raw_tree_1": (
        "foliage", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature lush oak tree, sculpted from plump layered matte clay leaf clusters in sunlit spring-green with warm yellow-green top highlights and soft forest-green underside depth, smooth warm cocoa-brown clay wood trunk with subtle roots. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_tree_2": (
        "foliage", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature cozy tiered pine/cedar tree, sculpted from 4 plush overlapping rounded pine-bough tiers in fresh spruce-emerald green clay with soft sunlit tips, warm cocoa-brown trunk. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_tree_3": (
        "foliage", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature charming twin-canopy fruit tree in bright meadow-green clay leaves dotted with cute glossy coral-red clay apples/berries, smooth warm wood trunk. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_bush_1": (
        "foliage", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric low wide plump flowering garden bush sculpted from layered matte spring-green clay foliage puffs dotted with tiny pastel pink, cream, and yellow blossoms and red berries. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),

    # --- Buildings (1024x1024 isolated white bg, referencing house_1) ---
    "raw_house_3": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature two-story coral-crimson timber-framed cat country house matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Rich coral-red scalloped clay roof tiles with subtle cute cat-ear dormer & ridge ornament, stone chimney, warm pale-butter plaster walls, caramel timber beams, arched wooden front door facing bottom-right, glowing warm amber windows with miniature flower boxes facing bottom-left, tiny wooden bench by the door. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_house_4": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature sage-green roofed garden cat villa matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Soft muted sage-green scalloped clay roof tiles with subtle cute cat-ear dormer, creamy plaster walls, caramel timber beams, cozy side floral pergola trellis with pastel roses, arched wooden front door facing bottom-right, glowing warm amber windows with flower boxes facing bottom-left. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_house_5": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature pastel sky-blue roofed windmill cat manor matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Soft dusty sky-blue scalloped clay roof tiles with cute cat-ear ridge ornament, warm ivory plaster and caramel timber-framed two-story tower, charming 4-blade wooden & cream-canvas windmill sails mounted on the front-left gable, arched wooden door facing bottom-right, glowing warm amber windows. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_house_6": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature berry-crimson luxury three-story cat inn matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Deep berry-rose scalloped clay roof tiles with cute cat-ear dormer and tiny golden finial orb on the ridge, ivory plaster walls, caramel timber framing, cozy 2nd-floor wooden balcony railing, multiple glowing warm amber windows with flower boxes, arched wooden inn door facing bottom-right. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_shop_workshop": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature cozy timber carpenter workshop matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Warm caramel-orange scalloped clay roof tiles with cat-ear ridge ornament, stone furnace chimney, open side wooden lean-to shed sheltering neatly stacked wooden logs and tiny workbench, glowing warm amber window, arched wooden door facing bottom-right. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_shop_garden": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature octagonal sage-green clay garden pavilion & flower conservatory matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Sculpted sage-green pitched pavilion roof with cute cat-ear peak ornament, caramel timber pillars, cream balustrade, lush pastel clay flower beds wrapping the base, warm glowing central hanging lantern. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_shop_temple": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature broad two-tier golden-amber roofed wishing cat shrine matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Warm golden-amber scalloped clay roof tiers with cute cat-ear ridge ornament, ivory plaster sanctuary walls, caramel timber pillars, hanging shiny golden cat bell under the front eaves, glowing warm amber windows and arched shrine door. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_shop_special": (
        "buildings", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature pastel rose-pink cat bakery & market shop matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Warm rose-pink scalloped clay roof tiles with cat-ear dormer, cute pink-and-cream striped fabric awning over a large glowing warm bakery showcase window with flower box, arched wooden door facing bottom-right with warm hanging porch lantern. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),

    # --- Commercial Polish Props, Plots, Road, Clouds & Hero Mascot ---
    "raw_plot_empty": (
        "polish", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature empty building construction lot matching the exact camera angle, footprint proportions, and warm tactile clay style of the reference house's cobblestone base. "
        "A low neat rectangular warm-earth and smooth cobblestone-edged foundation pad bordered at the corners by four short chunky caramel-wood corner stakes linked with soft woven twine, "
        "a cute small caramel-wood signboard on the front-left with a sculpted orange cat-paw emblem (NO text), a tiny neat stack of 3 mini wooden planks and two tiny tufts of spring wildflowers at the back corner. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_plot_scaffold": (
        "polish", "1024x1024", REF_HOUSE1,
        "Single 3/4 isometric miniature cozy house-under-construction wooden scaffolding frame matching the exact camera angle, cobblestone plinth base, and tactile clay style of the reference image. "
        "Chunky handcrafted caramel-wood timber framing poles and plank platforms rising from a cobblestone foundation pad, a cute short wooden ladder leaning on the front-right, neat stack of roof tiles and lumber beside it, tiny cheerful pastel fabric pennant flags strung along the top rail. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_prop_pass_arch": (
        "polish", "1024x1024", REF_HOUSE1,
        "Single 3/4 front-view miniature cozy village entrance wooden archway gate matching the tactile clay & caramel-wood style of the reference image. "
        "Two sturdy carved caramel-wood pillars seated on mossy cobblestone plinths with tiny pastel flowerpots, supporting a curved pitched gate roof covered in warm coral-terracotta scalloped clay tiles with a cute cat-ear ridge ornament and a warm glowing amber hanging lantern centered under the arch. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_prop_lamp": (
        "polish", "1024x1024", REF_HOUSE1,
        "Single 3/4 miniature cozy village streetlamp matching the tactile clay storybook style of the reference image. "
        "A graceful dark matte-bronze wrought-iron lamppost rooted in a small rounded cobblestone base with two tiny pastel blossoms, curving gently at the top into a scroll hook holding a warm glowing golden-amber glass lantern with a cute tiny cat-ear finial cap. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_weather_cloud": (
        "polish", "1536x1024", None,
        "Single wide horizontal fluffy storybook cumulus cloud floating centered in the frame. "
        "Soft velvety matte marshmallow puffs with warm sunlit cream-white top highlights and gentle pastel sky-blue underside shading, painterly Nintendo Animal Crossing diorama sky aesthetic, ZERO harsh shiny plastic speculars, ZERO outlines. "
        + ISOLATED_BG
    ),
    "raw_icon_leaky_cloud": (
        "polish", "1024x1024", REF_HOUSE1,
        "Single cute miniature plump matte-clay slate-blue raincloud with three tiny glossy sky-blue teardrop raindrops floating gently underneath it, soft cozy Nintendo toybox diorama aesthetic. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_road_cobble": (
        "polish", "1536x1024", REF_HOUSE1,
        "Single horizontal straight cobblestone garden pathway strip seen from top-down 3/4 view (38-degree pitch), running straight left-to-right across the entire width of the frame and centered vertically (occupying the middle 32% of the height). "
        "Made of plump handcrafted matte-clay rounded cobblestones in warm sunlit sandstone, butter-cream, soft taupe, and muted terracotta hues set in warm cocoa-earth mortar, with naturally scalloped rounded stone edges along top and bottom borders matching the cobblestone base of the reference cottage. "
        "PURE FLAT SOLID #FFFFFF WHITE background above and below the horizontal road strip, NO grass, NO trees, NO shadows outside the stones, uniform lighting from left to right so it tiles cleanly. "
        + STYLE_BASE
    ),
    "raw_cat_hero": (
        "polish", "1024x1024", REF_HOUSE1,
        "Single adorable commercial-grade Nintendo Animal Crossing and Party Animals 3D matte plush-clay Orange Tabby Carpenter Cat Mayor standing cheerfully in 3/4 front view. "
        "Plump soft velvety cream-and-peach-orange tabby fur with subtle stripes on cheeks and curled tail, big sparkling expressive dark eyes, cute pink nose, wearing a matte butter-yellow carpenter hardhat with cute sculpted cat-ear cutouts, cornflower-blue denim overalls with a golden paw button, holding a smooth caramel-wood wooden mallet resting on its right shoulder. "
        "ZERO shiny plastic glare, warm soft studio rim light, cozy collectible figurine polish. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_icon_cat_hardhat": (
        "polish", "1024x1024", REF_HOUSE1,
        "Single cute miniature 3D matte butter-yellow carpenter safety hardhat in 3/4 view with two adorable sculpted cat-ear bumps on top and a small warm golden cat-paw emblem embossed on the front brow. "
        "Cozy Nintendo Animal Crossing collectible clay icon style, zero shiny plastic glare. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_npc_cat_1": (
        "cats", "1024x1024", None,
        "Single adorable chubby chibi 3D plush ragdoll kitten walking in cheerful side-3/4 view facing RIGHT, matching the exact Party Animals / Animal Crossing velvety fur & soft clay finish of the reference image. "
        "Creamy snow-white plush fur with soft chocolate-seal ears and tail tip, big expressive sky-blue eyes, cute tiny sky-blue satin bow-tie collar, short stubby paws mid-stride. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_npc_cat_2": (
        "cats", "1024x1024", None,
        "Single adorable chubby chibi 3D plush calico kitten walking in cheerful side-3/4 view facing RIGHT, matching the exact Party Animals / Animal Crossing velvety fur & soft clay finish of the reference image. "
        "Warm cream-white fur with soft apricot-orange and cocoa patches, cute pastel pink knitted neck scarf, bright warm amber eyes, happy little smile, short stubby paws mid-stride. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
    "raw_npc_cat_3": (
        "cats", "1024x1024", None,
        "Single adorable chubby chibi 3D plush British Shorthair grey-and-white kitten walking in cheerful side-3/4 view facing RIGHT, matching the exact Party Animals / Animal Crossing velvety fur & soft clay finish of the reference image. "
        "Soft blue-grey plush coat with creamy white belly and muzzle, cute yellow collar with a tiny shiny golden bell, big warm honey-gold eyes, short stubby paws mid-stride. "
        + STYLE_BASE + " " + ISOLATED_BG
    ),
}


def _decode_image_response(data: dict) -> bytes:
    item = data["data"][0]
    if "b64_json" in item and item["b64_json"]:
        return base64.b64decode(item["b64_json"])
    if "url" in item and item["url"]:
        req = urllib.request.Request(item["url"], headers={"User-Agent": UA})
        with urllib.request.urlopen(req, timeout=60) as r:
            return r.read()
    raise RuntimeError(f"Unexpected response payload keys: {list(item.keys())}")


def _call_generations(base_url: str, api_key: str, model: str, prompt: str, size: str) -> bytes:
    payload = json.dumps({
        "model": model,
        "prompt": prompt,
        "n": 1,
        "size": size,
    }).encode("utf-8")
    req = urllib.request.Request(
        f"{base_url}/images/generations",
        data=payload,
        headers={
            "Authorization": f"Bearer {api_key}",
            "Content-Type": "application/json",
            "User-Agent": UA,
        },
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=180) as r:
        return _decode_image_response(json.loads(r.read().decode("utf-8")))


def _call_edits_multipart(base_url: str, api_key: str, model: str, prompt: str, size: str, ref_path: str) -> bytes:
    boundary = f"----MeowBoundary{uuid.uuid4().hex}"
    parts = []

    def add_field(k: str, v: str):
        parts.append(
            f"--{boundary}\r\nContent-Disposition: form-data; name=\"{k}\"\r\n\r\n{v}\r\n".encode("utf-8")
        )

    add_field("model", model)
    add_field("prompt", prompt)
    add_field("n", "1")
    add_field("size", size)

    fname = os.path.basename(ref_path)
    ctype = "image/png" if fname.lower().endswith(".png") else "image/jpeg"
    with open(ref_path, "rb") as f:
        img_bytes = f.read()
    parts.append(
        f"--{boundary}\r\nContent-Disposition: form-data; name=\"image\"; filename=\"{fname}\"\r\n"
        f"Content-Type: {ctype}\r\n\r\n".encode("utf-8") + img_bytes + b"\r\n"
    )
    parts.append(f"--{boundary}--\r\n".encode("utf-8"))
    body = b"".join(parts)

    req = urllib.request.Request(
        f"{base_url}/images/edits",
        data=body,
        headers={
            "Authorization": f"Bearer {api_key}",
            "Content-Type": f"multipart/form-data; boundary={boundary}",
            "User-Agent": UA,
        },
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=180) as r:
        return _decode_image_response(json.loads(r.read().decode("utf-8")))


def generate_one(name: str, force: bool = False):
    api_key = os.environ.get("AI_IMAGE_API_KEY", "").strip()
    if not api_key:
        raise RuntimeError("AI_IMAGE_API_KEY environment variable is not set")
    base_url = os.environ.get("AI_IMAGE_API_BASE", "https://ainc.ccwu.cc/v1").rstrip("/")
    model = os.environ.get("AI_IMAGE_MODEL", "gpt-image-2.6")

    os.makedirs(RAW_DIR, exist_ok=True)
    out_p = os.path.join(RAW_DIR, f"{name}.png")
    if os.path.exists(out_p) and not force:
        print(f"SKIP (exists): {out_p}")
        return out_p

    _, size, ref_spec, prompt = ASSETS[name]
    ref_path = None
    if ref_spec:
        ref_path = ref_spec if os.path.isabs(ref_spec) else os.path.join(RAW_DIR, ref_spec)
        if not os.path.exists(ref_path):
            ref_path = None

    last_err = None
    for attempt in range(2):
        try:
            if ref_path:
                try:
                    img_bytes = _call_edits_multipart(base_url, api_key, model, prompt, size, ref_path)
                except urllib.error.HTTPError as he:
                    if he.code in (400, 403, 404, 405, 415, 422):
                        print(f"  edits({he.code}) unsupported, falling back to generations for {name}")
                        img_bytes = _call_generations(base_url, api_key, model, prompt, size)
                    else:
                        raise
            else:
                img_bytes = _call_generations(base_url, api_key, model, prompt, size)

            with open(out_p, "wb") as f:
                f.write(img_bytes)
            print(f"GENERATED: {out_p} ({len(img_bytes)} bytes)")
            return out_p
        except Exception as e:
            last_err = e
            print(f"  Attempt {attempt + 1} failed for {name}: {e}")
            time.sleep(2)
    raise RuntimeError(f"Failed to generate {name}: {last_err}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", nargs="+", choices=list(ASSETS.keys()))
    ap.add_argument("--group", choices=["bg", "foliage", "buildings", "polish", "all"])
    ap.add_argument("--force", action="store_true")
    args = ap.parse_args()

    targets = []
    if args.name:
        targets.extend(args.name)
    if args.group:
        for k, (grp, _, _, _) in ASSETS.items():
            if args.group == "all" or grp == args.group:
                if k not in targets:
                    targets.append(k)
    if not targets:
        ap.error("Specify --name or --group")

    for nm in targets:
        generate_one(nm, force=args.force)


if __name__ == "__main__":
    main()
