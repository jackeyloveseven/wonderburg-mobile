class_name WorkerAgent
extends Node2D

enum Phase { ENTERING_TOWN, IDLE_PATROL, TO_PLOT_ROAD, TO_PLOT_DOOR, WORKING, EXIT_TO_ROAD }

const WALK_SPEED := 132.0
const PATROL_SPEED := 56.0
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
var _patrol_wait: float = 0.8
var _patrol_node: int = 0
var _prev_node: int = -1
var _anim_timer: float = 0.0
var _sprite: Sprite2D
var _tex_cache: Dictionary = {}


func _ready() -> void:
	_sprite = Sprite2D.new()
	_sprite.vframes = 12
	_sprite.offset = Vector2(0, -22)
	_tex_cache = {
		"left": load(TEX_LEFT) as Texture2D,
		"right": load(TEX_RIGHT) as Texture2D,
		"top": load(TEX_TOP) as Texture2D,
		"bottom": load(TEX_BOTTOM) as Texture2D,
	}
	_sprite.texture = _tex_cache["bottom"]
	add_child(_sprite)


func setup(road_graph: RoadGraph, hub: Vector2, spawn_pos: Vector2) -> void:
	_road_graph = road_graph
	_hub_pos = hub
	if _road_graph != null and not _road_graph.nodes.is_empty():
		var spawns: Array[int] = _road_graph.get_spawn_nodes()
		var s_node: int = spawns[randi() % spawns.size()] if not spawns.is_empty() else 0
		if spawn_pos != Vector2.ZERO and spawn_pos.distance_to(_road_graph.nodes[s_node]) > 15.0:
			position = spawn_pos
		else:
			position = _road_graph.nodes[s_node]
		_patrol_node = _road_graph.nearest_node(hub)
		_waypoints = _road_graph.find_road_path(position, hub)
		_wp_idx = 0
		_phase = Phase.ENTERING_TOWN
	else:
		position = hub
		_phase = Phase.IDLE_PATROL


func is_available() -> bool:
	return _phase in [Phase.IDLE_PATROL, Phase.ENTERING_TOWN, Phase.EXIT_TO_ROAD]


func assign_plot(plot: PlotNode) -> void:
	_target_plot = plot
	if _sprite != null:
		_sprite.visible = true
	if _road_graph != null:
		_waypoints = _road_graph.find_road_path(position, plot.road_entry_pos)
	else:
		_waypoints = [plot.road_entry_pos]
	_wp_idx = 0
	_phase = Phase.TO_PLOT_ROAD


func tick(delta: float, speed_mult: float) -> void:
	if _sprite == null:
		return

	match _phase:
		Phase.ENTERING_TOWN:
			if _follow_waypoints(WALK_SPEED * speed_mult, delta):
				_waypoints.clear()
				_phase = Phase.IDLE_PATROL
				_patrol_wait = 0.5
				if _road_graph != null:
					_patrol_node = _road_graph.nearest_node(position)
		Phase.IDLE_PATROL:
			if _waypoints.is_empty():
				_patrol_wait -= delta
				_sprite.frame = 0
				if _patrol_wait <= 0.0 and _road_graph != null and not _road_graph.nodes.is_empty():
					var nxt: int = _road_graph.random_neighbor(_patrol_node, _prev_node)
					_prev_node = _patrol_node
					_patrol_node = nxt
					_waypoints = [_road_graph.nodes[nxt]]
					_wp_idx = 0
			else:
				if _follow_waypoints(PATROL_SPEED, delta):
					_waypoints.clear()
					_patrol_wait = randf_range(0.6, 1.8)
		Phase.TO_PLOT_ROAD:
			if _target_plot == null or not is_instance_valid(_target_plot) or not _target_plot.is_busy():
				_exit_to_road()
				return
			if _follow_waypoints(WALK_SPEED * speed_mult, delta):
				_waypoints = [_target_plot.get_door_world_pos()]
				_wp_idx = 0
				_phase = Phase.TO_PLOT_DOOR
		Phase.TO_PLOT_DOOR:
			if _target_plot == null or not is_instance_valid(_target_plot) or not _target_plot.is_busy():
				_exit_to_road()
				return
			if _follow_waypoints(WALK_SPEED * speed_mult, delta):
				_phase = Phase.WORKING
				_target_plot.on_worker_arrived()
				if _target_plot.state != PlotNode.State.BUILDING and _target_plot.state != PlotNode.State.DEMOLISHING:
					# Repair/upgrade/strengthen: worker enters house through door
					_sprite.visible = false
		Phase.WORKING:
			_anim_timer += delta * speed_mult * 10.0
			_sprite.frame = int(_anim_timer) % 12
			if _target_plot == null or not is_instance_valid(_target_plot) or not _target_plot.is_busy():
				_sprite.visible = true
				if _target_plot != null and is_instance_valid(_target_plot):
					_waypoints = [_target_plot.road_entry_pos]
					_wp_idx = 0
					_phase = Phase.EXIT_TO_ROAD
				else:
					_exit_to_road()
		Phase.EXIT_TO_ROAD:
			if _follow_waypoints(WALK_SPEED * speed_mult, delta):
				_waypoints.clear()
				_target_plot = null
				_phase = Phase.IDLE_PATROL
				_patrol_wait = 0.4
				if _road_graph != null:
					_patrol_node = _road_graph.nearest_node(position)


func _exit_to_road() -> void:
	_sprite.visible = true
	if _target_plot != null and is_instance_valid(_target_plot):
		_waypoints = [_target_plot.road_entry_pos]
	elif _road_graph != null:
		var proj: Dictionary = _road_graph.project_point_to_road(position)
		_waypoints = [proj["pos"]]
	else:
		_waypoints = [_hub_pos]
	_target_plot = null
	_wp_idx = 0
	_phase = Phase.EXIT_TO_ROAD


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
	var diff: Vector2 = target - position
	var dist: float = diff.length()
	if dist <= 5.0:
		position = target
		return true

	var dir: Vector2 = diff / dist
	position += dir * move_speed * delta
	_update_direction_sprite(dir)
	_anim_timer += delta * (move_speed / 10.0)
	_sprite.frame = int(_anim_timer) % 12
	return false


func _update_direction_sprite(dir: Vector2) -> void:
	if absf(dir.x) > absf(dir.y):
		_sprite.texture = _tex_cache["right"] if dir.x >= 0.0 else _tex_cache["left"]
	else:
		_sprite.texture = _tex_cache["bottom"] if dir.y >= 0.0 else _tex_cache["top"]
