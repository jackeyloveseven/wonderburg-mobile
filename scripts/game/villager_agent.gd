class_name VillagerAgent
extends Node2D

enum Phase { ON_ROAD, TO_DOOR, INSIDE_HOUSE, BACK_TO_ROAD }

const WALK_SPEED := 52.0
const VARIANTS := [
	{"id": "C02", "frames": 8, "sfx": "hit_man"},
	{"id": "C03", "frames": 10, "sfx": "hit_woman"},
	{"id": "C04", "frames": 10, "sfx": "hit_kid"},
	{"id": "C05", "frames": 10, "sfx": "hit_man"},
]

var _road_graph: RoadGraph = null
var _plots: Array[PlotNode] = []
var _cur_node: int = 0
var _prev_node: int = -1
var _lane_offset: Vector2 = Vector2.ZERO
var _target_pos: Vector2 = Vector2.ZERO
var _visit_plot: PlotNode = null
var _phase: int = Phase.ON_ROAD
var _pause_timer: float = 0.0
var _anim_timer: float = 0.0
var _frames: int = 10
var _tap_sfx: String = "hit_man"
var _sprite: Sprite2D
var _tex_cache: Dictionary = {}


func setup(road_graph: RoadGraph, variant_idx: int, start_node: int, plots: Array[PlotNode] = []) -> void:
	_road_graph = road_graph
	_plots = plots
	var v: Dictionary = VARIANTS[variant_idx % VARIANTS.size()]
	var cid := str(v["id"])
	_frames = int(v["frames"])
	_tap_sfx = str(v["sfx"])

	_tex_cache = {
		"left": load("res://assets/images/characters/%s_left.png" % cid) as Texture2D,
		"right": load("res://assets/images/characters/%s_right.png" % cid) as Texture2D,
		"top": load("res://assets/images/characters/%s_top.png" % cid) as Texture2D,
		"bottom": load("res://assets/images/characters/%s_bottom.png" % cid) as Texture2D,
	}

	_sprite = Sprite2D.new()
	_sprite.vframes = _frames
	_sprite.offset = Vector2(0, -22)
	_sprite.texture = _tex_cache["bottom"]
	add_child(_sprite)

	var tap := Button.new()
	tap.flat = true
	tap.position = Vector2(-20, -44)
	tap.size = Vector2(40, 48)
	tap.focus_mode = Control.FOCUS_NONE
	var empty := StyleBoxEmpty.new()
	tap.add_theme_stylebox_override("normal", empty)
	tap.add_theme_stylebox_override("hover", empty)
	tap.add_theme_stylebox_override("pressed", empty)
	tap.add_theme_stylebox_override("focus", empty)
	tap.pressed.connect(_on_tapped)
	add_child(tap)

	_lane_offset = Vector2(randf_range(-4.0, 4.0), randf_range(-4.0, 4.0))
	if _road_graph != null and not _road_graph.nodes.is_empty():
		_cur_node = clampi(start_node, 0, _road_graph.nodes.size() - 1)
		position = _road_graph.nodes[_cur_node] + _lane_offset
		_pick_next_target()


func _pick_next_target() -> void:
	if _road_graph == null or _road_graph.nodes.is_empty():
		return
	var nxt: int = _road_graph.random_neighbor(_cur_node, _prev_node)
	_prev_node = _cur_node
	_cur_node = nxt
	_target_pos = _road_graph.nodes[_cur_node] + _lane_offset


func tick(delta: float) -> void:
	if _sprite == null or _road_graph == null:
		return

	match _phase:
		Phase.ON_ROAD:
			if _pause_timer > 0.0:
				_pause_timer -= delta
				_sprite.frame = 0
				return
			if _move_step(_target_pos, delta):
				# Occasionally stop by a nearby complete house along the road
				var candidate := _find_nearby_visitable_plot()
				if candidate != null and randf() < 0.25:
					_visit_plot = candidate
					_phase = Phase.TO_DOOR
					_target_pos = candidate.get_door_world_pos()
				else:
					var p: Vector2 = _road_graph.nodes[_cur_node]
					if p.x < -5.0 or p.x > 1029.0 or p.y < -5.0 or p.y > 635.0:
						# Re-enter from another road entrance cleanly
						var spawns := _road_graph.get_spawn_nodes()
						if spawns.size() > 1:
							var s_idx: int = spawns[randi() % spawns.size()]
							_cur_node = s_idx
							_prev_node = -1
							position = _road_graph.nodes[s_idx] + _lane_offset
					else:
						_pause_timer = randf_range(0.4, 1.4)
					_pick_next_target()
		Phase.TO_DOOR:
			if _visit_plot == null or not is_instance_valid(_visit_plot) or not _visit_plot.can_villager_visit():
				_phase = Phase.ON_ROAD
				_pick_next_target()
				return
			if _move_step(_target_pos, delta):
				_visit_plot.play_door_anim()
				_sprite.visible = false
				_pause_timer = randf_range(1.6, 2.8)
				_phase = Phase.INSIDE_HOUSE
		Phase.INSIDE_HOUSE:
			_pause_timer -= delta
			if _pause_timer <= 0.0:
				_sprite.visible = true
				if _visit_plot != null and is_instance_valid(_visit_plot):
					_visit_plot.play_door_anim()
					_target_pos = _visit_plot.road_entry_pos + _lane_offset
				else:
					_target_pos = _road_graph.nodes[_cur_node] + _lane_offset
				_phase = Phase.BACK_TO_ROAD
		Phase.BACK_TO_ROAD:
			if _move_step(_target_pos, delta):
				_visit_plot = null
				_phase = Phase.ON_ROAD
				_pick_next_target()


func _find_nearby_visitable_plot() -> PlotNode:
	for p in _plots:
		if p != null and is_instance_valid(p) and p.can_villager_visit():
			if p.road_entry_pos.distance_to(position) < 120.0:
				return p
	return null


func _move_step(dest: Vector2, delta: float) -> bool:
	var diff: Vector2 = dest - position
	var dist: float = diff.length()
	if dist <= 5.0:
		position = dest
		return true
	var dir: Vector2 = diff / dist
	position += dir * WALK_SPEED * delta
	if absf(dir.x) > absf(dir.y):
		_sprite.texture = _tex_cache["right"] if dir.x >= 0.0 else _tex_cache["left"]
	else:
		_sprite.texture = _tex_cache["bottom"] if dir.y >= 0.0 else _tex_cache["top"]
	_anim_timer += delta * 9.0
	_sprite.frame = int(_anim_timer) % _frames
	return false


func _on_tapped() -> void:
	var am := get_node_or_null("/root/AudioManager")
	if am != null:
		am.play_sfx(_tap_sfx)
	var tw := create_tween()
	tw.tween_property(_sprite, "position:y", -12.0, 0.12)
	tw.tween_property(_sprite, "position:y", 0.0, 0.14)
