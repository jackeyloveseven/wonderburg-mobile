class_name WorkerAgent
extends Node2D

enum Phase { TO_PLOT, WORKING, TO_HUB }

const WALK_SPEED := 145.0
const TEX_LEFT := "res://assets/images/characters/C01_left.png"
const TEX_RIGHT := "res://assets/images/characters/C01_right.png"
const TEX_TOP := "res://assets/images/characters/C01_top.png"
const TEX_BOTTOM := "res://assets/images/characters/C01_bottom.png"

var _hub_pos: Vector2 = Vector2.ZERO
var _target_plot: PlotNode = null
var _phase: int = Phase.TO_PLOT
var _anim_timer: float = 0.0
var _sprite: Sprite2D
var _tex_cache: Dictionary = {}


func _ready() -> void:
	_sprite = Sprite2D.new()
	_sprite.vframes = 12
	_sprite.scale = Vector2(1.15, 1.15)
	_sprite.offset = Vector2(0, -16)
	_tex_cache = {
		"left": load(TEX_LEFT),
		"right": load(TEX_RIGHT),
		"top": load(TEX_TOP),
		"bottom": load(TEX_BOTTOM),
	}
	_sprite.texture = _tex_cache["bottom"]
	add_child(_sprite)


func setup(hub: Vector2, plot: PlotNode) -> void:
	_hub_pos = hub
	_target_plot = plot
	position = hub
	_phase = Phase.TO_PLOT


func tick(delta: float, speed_mult: float) -> void:
	if _sprite == null:
		return

	match _phase:
		Phase.TO_PLOT:
			if _target_plot == null or not is_instance_valid(_target_plot):
				_phase = Phase.TO_HUB
				return
			var target := _target_plot.position + Vector2(0, 26)
			if _move_toward(target, delta * speed_mult):
				_phase = Phase.WORKING
		Phase.WORKING:
			_anim_timer += delta * speed_mult * 10.0
			_sprite.frame = int(_anim_timer) % 12
			if _target_plot == null or not is_instance_valid(_target_plot) or not _target_plot.is_busy():
				_phase = Phase.TO_HUB
		Phase.TO_HUB:
			if _move_toward(_hub_pos, delta * speed_mult):
				queue_free()


func _move_toward(target: Vector2, step_delta: float) -> bool:
	var diff := target - position
	var dist := diff.length()
	if dist <= 6.0:
		position = target
		return true

	var dir := diff / dist
	position += dir * WALK_SPEED * step_delta
	_update_direction_sprite(dir)
	_anim_timer += step_delta * 12.0
	_sprite.frame = int(_anim_timer) % 12
	return false


func _update_direction_sprite(dir: Vector2) -> void:
	if absf(dir.x) > absf(dir.y):
		_sprite.texture = _tex_cache["right"] if dir.x >= 0.0 else _tex_cache["left"]
	else:
		_sprite.texture = _tex_cache["bottom"] if dir.y >= 0.0 else _tex_cache["top"]
