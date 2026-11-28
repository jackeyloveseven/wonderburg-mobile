class_name WorkerAgent
extends Node2D

enum Phase { IDLE_PATROL, TO_PLOT, WORKING, TO_HUB }

const WALK_SPEED := 145.0
const PATROL_SPEED := 55.0
const TEX_LEFT := "res://assets/images/characters/C01_left.png"
const TEX_RIGHT := "res://assets/images/characters/C01_right.png"
const TEX_TOP := "res://assets/images/characters/C01_top.png"
const TEX_BOTTOM := "res://assets/images/characters/C01_bottom.png"

var _road_graph: RoadGraph = null
var _hub_pos: Vector2 = Vector2.ZERO
var _target_plot: PlotNode = null
var _phase: int = Phase.IDLE_PATROL
var _waypoints: Array[Vector2] = []
var _wp_idx: int = 0
var _patrol_wait: float = 1.0
var _patrol_node: int = -1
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


func setup(road_graph: RoadGraph, hub: Vector2, spawn_pos: Vector2) -> void:
	_road_graph = road_graph
	_hub_pos = hub
	position = spawn_pos
	if _road_graph != null:
		_patrol_node = _road_graph.nearest_node(hub)
	if spawn_pos.distance_to(hub) > 20.0 and _road_graph != null:
		_waypoints = _road_graph.find_path(spawn_pos, hub)
		_wp_idx = 0
		_phase = Phase.TO_HUB
	else:
		_phase = Phase.IDLE_PATROL
		_patrol_wait = randf_range(0.5, 2.0)


func is_available() -> bool:
	return _phase == Phase.IDLE_PATROL or _phase == Phase.TO_HUB


func assign_plot(plot: PlotNode) -> void:
	_target_plot = plot
	var dest := plot.position + Vector2(0, 26)
	if _road_graph != null:
		_waypoints = _road_graph.find_path(position, dest)
	else:
		_waypoints = [dest]
	_wp_idx = 0
	_phase = Phase.TO_PLOT


func tick(delta: float, speed_mult: float) -> void:
	if _sprite == null:
		return

	match _phase:
		Phase.IDLE_PATROL:
			if _waypoints.is_empty():
				_patrol_wait -= delta
				_sprite.frame = 0
				if _patrol_wait <= 0.0 and _road_graph != null and _patrol_node >= 0:
					var nxt := _road_graph.random_neighbor(_patrol_node)
					var hub_idx := _road_graph.nearest_node(_hub_pos)
					if _patrol_node != hub_idx and randf() < 0.65:
						nxt = hub_idx
					_patrol_node = nxt
					_waypoints = [_road_graph.nodes[nxt] + Vector2(randf_range(-10, 10), randf_range(-6, 6))]
					_wp_idx = 0
			else:
				if _follow_waypoints(PATROL_SPEED, delta):
					_waypoints.clear()
					_patrol_wait = randf_range(1.2, 2.8)
		Phase.TO_PLOT:
			if _target_plot == null or not is_instance_valid(_target_plot) or not _target_plot.is_busy():
				_return_to_hub()
				return
			if _follow_waypoints(WALK_SPEED * speed_mult, delta):
				_phase = Phase.WORKING
		Phase.WORKING:
			_anim_timer += delta * speed_mult * 10.0
			_sprite.frame = int(_anim_timer) % 12
			if _target_plot == null or not is_instance_valid(_target_plot) or not _target_plot.is_busy():
				_return_to_hub()
		Phase.TO_HUB:
			if _follow_waypoints(WALK_SPEED * speed_mult, delta):
				_waypoints.clear()
				_phase = Phase.IDLE_PATROL
				_patrol_wait = randf_range(0.8, 2.0)


func _return_to_hub() -> void:
	_target_plot = null
	if _road_graph != null:
		_waypoints = _road_graph.find_path(position, _hub_pos)
	else:
		_waypoints = [_hub_pos]
	_wp_idx = 0
	_phase = Phase.TO_HUB


func _follow_waypoints(move_speed: float, delta: float) -> bool:
	if _wp_idx >= _waypoints.size():
		return true
	var target: Vector2 = _waypoints[_wp_idx]
	if _move_toward(target, move_speed, delta):
		_wp_idx += 1
		if _wp_idx >= _waypoints.size():
			return true
	return false


func _move_toward(target: Vector2, move_speed: float, delta: float) -> bool:
	var diff := target - position
	var dist := diff.length()
	if dist <= 6.0:
		position = target
		return true

	var dir := diff / dist
	position += dir * move_speed * delta
	_update_direction_sprite(dir)
	_anim_timer += delta * (move_speed / 12.0)
	_sprite.frame = int(_anim_timer) % 12
	return false


func _update_direction_sprite(dir: Vector2) -> void:
	if absf(dir.x) > absf(dir.y):
		_sprite.texture = _tex_cache["right"] if dir.x >= 0.0 else _tex_cache["left"]
	else:
		_sprite.texture = _tex_cache["bottom"] if dir.y >= 0.0 else _tex_cache["top"]
