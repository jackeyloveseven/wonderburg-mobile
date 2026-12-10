---
name: threejs-materials-lighting
description: >
  Lights and shades three.js scenes: standard, physical and unlit materials, lights, shadows,
  HDR environment lighting and tone mapping. Use when a mesh renders black or washed out, shadows
  are missing or full of acne, or EffectComposer darkens the image. Not for renderer setup
  (`threejs-scene-setup`), model loading (`threejs-gltf-loading`) or custom shaders
  (`shader-programming`).
---

# three.js materials and lighting

Makes three.js surfaces read correctly: the right material, a light rig, working shadows and
image-based lighting (IBL).

## When to use

- A mesh renders black or flat, a material choice is needed, lights or shadows are being
  added, or environment reflections (IBL) are being set up.
- Code constructs `MeshStandardMaterial`, `DirectionalLight` and similar, or sets
  `renderer.shadowMap.enabled`, `scene.environment` or `renderer.toneMapping`.

## Workflow

1. **Rule out geometry first.** Swap the material for `MeshNormalMaterial`. If the mesh is
   still missing, the problem is the camera, scale or loading, not lighting.
2. **Default to `MeshStandardMaterial`.** Use `MeshPhysicalMaterial` only for clearcoat,
   transmission or sheen, and `MeshBasicMaterial` for unlit UI, sprites and flat colour.
3. **Light the scene**: an environment map or a hemisphere fill, plus one directional key
   light.
4. **Turn on shadows in three places**: the renderer, the light, and each mesh's
   `castShadow` / `receiveShadow`. Then fit the light's shadow camera to the play area.
5. **Tag colour textures sRGB** and leave data maps (normal, roughness, metalness) linear.
6. **Choose a tone mapping curve** once (e.g. ACESFilmicToneMapping), and verify encoding
   when using offscreen `WebGLRenderTarget` post-processing.

## Gotchas

- **Mesh is pure black** -> a lit material with no light and no `scene.environment`.
- **Colours washed out or too bright** -> colour textures need sRGB tagging; data maps stay linear.
- **Dark and untoned once post-processing is added** -> tone mapping and sRGB conversion run
  only when rendering straight to the canvas; handle them explicitly in the composite pass.
- **Point-light shadows tank the frame rate** -> each renders the scene six times. Keep one
  directional key light and fake the rest.

## Related skills

- `threejs-scene-setup`: renderer, camera and loop.
- `threejs-gltf-loading`: models arrive with PBR materials this skill tunes.
- `shader-programming`: custom shader effects as a technique.
