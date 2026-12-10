---
name: camera-systems
description: >
  Builds and tunes game cameras, engine-neutral with Godot and Cinemachine 3 mappings: 2D follow
  with deadzone and look-ahead, third-person orbit, first-person look and split-screen. Use when
  the camera lags, jitters while following, shows past the level edge, clips through walls or
  changes with frame rate. Not for shake (`game-feel`) or physics timestep jitter
  (`physics-tuning`).
---

# Camera systems

A good camera follows smoothly at any frame rate, leads the action, never shows outside the
level and never clips through walls. This skill owns those techniques and maps them onto each
engine's camera node or rig; prefer the engine's built-in rig before hand-rolling one.

## When to use

- A 2D camera should follow smoothly, ignore small movements, lead motion and stay in bounds.
- A 3D third-person orbit or first-person look controller, or framing several targets.
- Fixing jitter, snapping, motion sickness or a camera that peeks past the level.

**Not this skill:** shake magnitude and triggers (`game-feel`; this skill only exposes the
offset), physics jitter of the body itself (`physics-tuning`), `Camera3D` and environment setup
(`godot-3d-essentials`), look-sensitivity input curves (`input-systems`).

## Core workflow

1. **Decide what the camera serves.** Platformer (lead the jump, see hazards), top-down (centre
   with deadzone), third-person (orbit plus collision), first-person (look only).
2. **Use the built-in rig first**: Godot `Camera2D` smoothing, limits and drag margins, or
   `SpringArm3D`; Unity Cinemachine 3. Hand-roll only what the rig cannot do.
3. **Smooth with `1 - exp(-rate * dt)`** or a critically damped spring (`SmoothDamp`), never a
   fixed `lerp(a, b, 0.1)` per frame.
4. **Add a deadzone, then look-ahead** eased toward its goal so direction flips don't whip.
5. **Clamp the view, not the centre**, to the level rectangle, accounting for zoom.
6. **For 3D, separate look from collision**: yaw and pitch on a pivot, a spring arm or ray pulls
   the camera in, pitch clamped.
7. **Update after the target moves** (late update, or after physics) and follow the target's
   interpolated transform when physics interpolation is on.
8. **Verify with a runnable check, then by eye.** Step the follow code headless with a target
   moving at 300 px/s for 2 s at `dt = 1/30` and at `dt = 1/144`, and compare how far the camera
   trails the target.

## Patterns

### 1. Frame-rate-independent smooth follow

```gdscript
# RIGHT: exponential smoothing — same feel at any FPS. `rate` ~ 5..12.
func _follow(dt: float) -> void:
    var t := 1.0 - exp(-rate * dt)
    global_position = global_position.lerp(target.global_position, t)
# WRONG: global_position = global_position.lerp(target.global_position, 0.1)
```

### 2. Deadzone + look-ahead

```gdscript
func _camera_target(dt: float) -> Vector2:
    var to := target.global_position - _focus
    var dz := deadzone_half_extents
    _focus.x += clampf(absf(to.x) - dz.x, 0, INF) * signf(to.x)
    _focus.y += clampf(absf(to.y) - dz.y, 0, INF) * signf(to.y)
    var lead := target.velocity.normalized() * look_ahead_dist
    return _focus + lead
```

### 3. Screen shake hook (owned trigger lives in `game-feel`)

```gdscript
var shake_offset := Vector2.ZERO
func _apply(final_focus: Vector2) -> void:
    global_position = final_focus + shake_offset
```

## Gotchas

- **`lerp(pos, target, const)` per frame** is frame-rate dependent: use `1 - exp(-rate * dt)` or `SmoothDamp`.
- **Jitter while following a physics body**: turn on physics interpolation or follow in the physics step.
- **One-frame lag** when following before the target has moved.
- **Camera parented to the moving player** inherits every bump and fights interpolation.
- **Unclamped pitch** flips the camera over the top.
- **Slingshot after teleport or respawn**: hard-cut and reset smoothing state.
- **Shake written into the follow target** makes follow fight shake. Smooth follow first, add the shake offset last.

## Related skills

- `game-feel`: shake trauma and triggers; writes this skill's offset.
- `physics-tuning`: timestep and interpolation for the bodies being followed.
- `input-systems`: look sensitivity, invert and stick response curves.
