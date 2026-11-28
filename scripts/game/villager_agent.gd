class_name VillagerAgent
extends Node2D

const WALK_SPEED := 52.0
const VARIANTS := [
	{"id": "C02", "frames": 8, "sfx": "hit_man"},
	{"id": "C03", "frames": 10, "sfx": "hit_woman"},
	{"id": "C04", "frames": 10, "sfx": "hit_kid"},
	{"id": "C05", "frames": 10, "sfx": "hit_man"},
]

var _road_graph: RoadGraph = null
var _cur_node: int = 0
var _prev_node: int = -1
var _target_pos: Vector2 = Vector2.ZERO
var _pause_timer: float = 0.0
var _anim_timer: float = 0.0
var _frames: int = 10
var _tap_sfx: String = "hit_man"
var _sprite: Sprite2D
var _tex_cache: Dictionary = {}


func setup(road_graph: RoadGraph, variant_idx: int, start_node: int) -> void:
	_road_graph = road_graph
	var v: Dictionary = VARIANTS[variant_idx % VARIANTS.size()]
	var cid := str(v["id"])
	_frames = int(v["frames"])
	_tap_sfx = str(v["sfx"])

	_tex_cache = {
		"left": load("res://assets/images/characters/%s_left.png" % cid),
		"right": load("res://assets/images/characters/%s_right.png" % cid),
		"top": load("res://assets/images/characters/%s_top.png" % cid),
		"bottom": load("res://assets/images/characters/%s_bottom.png" % cid),
	}

	_sprite = Sprite2D.new()
	_sprite.vframes = _frames
	_sprite.scale = Vector2(1.08, 1.08)
	_sprite.offset = Vector2(0, -16)
	_sprite.texture = _tex_cache["bottom"]
	add_child(_sprite)

	var tap := Button.new()
	tap.flat = true
	tap.position = Vector2(-20, -40)
	tap.size = Vector2(40, 48)
	tap.focus_mode = Control.FOCUS_NONE
	var empty := StyleBoxEmpty.new()
	tap.add_theme_stylebox_override("normal", empty)
	tap.add_theme_stylebox_override("hover", empty)
	tap.add_theme_stylebox_override("pressed", empty)
	tap.add_theme_stylebox_override("focus", empty)
	tap.pressed.connect(_on_tapped)
	add_child(tap)

	if _road_graph != null and not _road_graph.nodes.is_empty():
		_cur_node = clampi(start_node, 0, _road_graph.nodes.size() - 1)
		position = _road_graph.nodes[_cur_node]
		_pick_next_target()


func _pick_next_target() -> void:
	if _road_graph == null or _road_graph.nodes.is_empty():
		return
	var nxt := _road_graph.random_neighbor(_cur_node, _prev_node)
	_prev_node = _cur_node
	_cur_node = nxt
	_target_pos = _road_graph.nodes[_cur_node] + Vector2(randf_range(-8, 8), randf_range(-6, 6))


func tick(delta: float) -> void:
	if _sprite == null or _road_graph == null:
		return
	if _pause_timer > 0.0:
		_pause_timer -= delta
		_sprite.frame = 0
		return

	var diff := _target_pos - position
	var dist := diff.length()
	if dist <= 5.0:
		position = _target_pos
		_pause_timer = randf_range(0.8, 2.6)
		_pick_next_target()
		return

	var dir := diff / dist
	position += dir * WALK_SPEED * delta
	if absf(dir.x) > absf(dir.y):
		_sprite.texture = _tex_cache["right"] if dir.x >= 0.0 else _tex_cache["left"]
	else:
		_sprite.texture = _tex_cache["bottom"] if dir.y >= 0.0 else _tex_cache["top"]
	_anim_timer += delta * 9.0
	_sprite.frame = int(_anim_timer) % _frames


func _on_tapped() -> void:
	AudioManager.play_sfx(_tap_sfx)
	var tw := create_tween()
	tw.tween_property(_sprite, "position:y", -12.0, 0.12)
	tw.tween_property(_sprite, "position:y", 0.0, 0.14)
