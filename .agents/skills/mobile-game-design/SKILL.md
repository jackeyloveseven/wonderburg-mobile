---
name: mobile-game-design
description: >
  Mobile-first game UI/UX, touch ergonomics, and commercial visual QA skill for 2D/2.5D mobile
  games (synthesizing Fitts's Law & thumb-zone ergonomics, cross-aspect layout rules, asset
  family consistency, and screenshot-gated polish). Use whenever designing, auditing, or polishing
  mobile game screens (title, world map, HUD, action trays, modals) across 20:9, 16:9, and 4:3.
---

# Mobile Game Design & Polish Skill

Design and audit mobile game interfaces so every screen feels tactile, readable, and effortless
to operate with thumbs on real smartphones (`20:9`), standard widescreens (`16:9`), and
tablets (`4:3`). Never treat a single desktop `16:9` screenshot as proof of mobile readiness.

## 1. Touch Ergonomics & Fitts's Law (Landscape Mobile)

- **Minimum Touch Target**: Every tappable control (buttons, tabs, close icons, plot badges)
  must be at least **48dp** (≥ **52px** in 768p virtual coordinates; **60–72px** for primary
  actions).
- **Minimum Spacing**: Keep ≥ **8–12px** clear gap between adjacent interactive targets to
  prevent fat-finger mis-taps.
- **Landscape Thumb-Zone Architecture**:
  - **Bottom-left / Bottom-right arcs**: Primary gameplay actions (build cards, speed/butler,
    map navigation, confirm CTAs).
  - **Bottom-center**: Contextual action trays & card selectors when a plot/unit is selected.
  - **Top bar (hard-to-reach)**: Read-only telemetry (timer, currency, resources, weather,
    pause/settings). Keep top-bar icons compact and non-frantic.
- **One-Tap Discoverability**: Selected plots/units must immediately reveal a clear contextual
  action tray with cost/affordability feedback (`不足` / color cue) without burying actions
  in nested menus.

## 2. Mobile Safe Areas & Multi-Aspect Sweep

- **Safe-Area Margins**: Keep all interactive controls and critical text ≥ **12–16px** inside
  screen edges (extra horizontal breathing room on `20:9` for camera cutouts / rounded corners).
- **Zero Legacy Fallback**: Every aspect ratio (`20:9` phone, `16:9` standard, `4:3` tablet)
  must share the same cohesive theme—never fall back to legacy/classic HUD chrome on narrow
  or ultrawide screens.
- **Mandatory Size Sweep**: Always capture and visually inspect at minimum:
  1. `20:9` Smartphone (title, world map, board idle, board selected-plot tray, win/pause modal)
  2. `16:9` Standard
  3. `4:3` Tablet

## 3. Commercial Visual Hierarchy & Polish

- **CTA Contrast**: Primary positive CTAs (e.g., Play / Build / Next Level) use high-contrast
  candy capsules with crisp warm-white text; secondary actions use warm cream/ivory with dark
  cocoa ink.
- **Zero Programmer Slop**:
  - Zero sharp 1px `DrawRect` boxes, dashed outlines, or raw `FillRect` badges—use smooth
    supersampled capsules, 9-slice frosted cards (without specular banding seams), or rounded
    squircle badges.
  - Zero clipped text, overflowing labels, or button-on-button overlap.
- **Modal Focus & Hierarchy**: Overlays (Win, Pause, Options, Credits, Map Info) must dim the
  background (`alpha 140–175`), center a cohesive frosted card, and keep primary/secondary CTAs
  clearly separated in the bottom thumb-reachable region.
- **Asset Grounding**: Characters, buildings, roads, and props share unified top-left warm
  lighting, soft contact shadows under feet/bases, and atmospheric depth (aerial haze on
  distant hills, AO fringes along paths).

## 4. 100-Point Mobile Game Design Audit Rubric

| Dimension | Max | Criteria |
|---|---:|---|
| **Touch Ergonomics & Thumb Zones** | 25 | Targets ≥ 52px, ≥ 8px spacing, primary actions in thumb arcs |
| **Multi-Aspect & Safe Areas** | 20 | Clean on `20:9`, `16:9`, `4:3`; zero clipping/legacy fallback |
| **UI Craft & Modal Hierarchy** | 20 | Smooth 9-slice/capsules, clear CTA contrast, clean modal dimming |
| **World & Asset Grounding** | 20 | Unified palette/lighting, contact shadows, road/terrain AO |
| **Readability & Feedback Clarity** | 15 | Crisp badges, clear affordability/goal states, zero overlap |

**Ship Gate**: Score ≥ **90 / 100** with **zero P0/P1 defects** verified via real rendered
screenshots (`read_file`) across all target states.

## 5. Minimum Verification Workflow (Wonderburg / Meowburg)

1. Build: `cmake --build build/win -j 8`
2. Self-test: `.\build\win\wonderburg.exe --self-test --meowburg` (`required_missing=0`)
3. Headless `20:9` mobile sweep (`--headless --meowburg --aspect 20:9`):
   - `--screen main`
   - `--screen map`
   - `--screen board --level 0 --skip-tutorial` (idle + selected plot + win modal)
4. Inspect every screenshot with `read_file` before declaring pass.
