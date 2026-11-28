class_name PlotNode
extends Node2D

signal plot_tapped(plot: PlotNode)
signal work_finished(plot: PlotNode, finished_action: String, workers_used: int)
signal buyer_arrived(plot: PlotNode)

enum State {
	EMPTY_PLAYER,
	EMPTY_NONPLAYER,
	NPC_BUILDING,
	FOR_SALE,
	BUILDING,
	READY,
	UPGRADING,
	REPAIRING,
	STRENGTHENING,
	DEMOLISHING,
	LISTED_FOR_SALE,
	BUYER_OFFER,
}

const ANCHOR_Y := 42.0
const TEX_EMPTY_PLAYER := "res://assets/images/buildings/emptyslot/es_player.png"
const TEX_EMPTY_NONPLAYER := "res://assets/images/buildings/emptyslot/es_nonplayer.png"
const TEX_EMPTY_SELECTION := "res://assets/images/buildings/emptyslot/es_selection.png"
const TEX_DESTROYING := "res://assets/images/buildings/Destroing.png"
const TEX_CRACKED := "res://assets/images/buildings/Cracked.png"
const TEX_BROKEN := "res://assets/images/effects/broken.png"
const TEX_ONSALE := "res://assets/images/effects/onsale.png"
const TEX_WORK_TOOL := "res://assets/images/effects/Upgrade_01.png"
const TEX_WORK_TOOL2 := "res://assets/images/effects/Upgrade_02.png"
const TEX_REPAIR_TOOL1 := "res://assets/images/effects/Repair_01.png"
const TEX_REPAIR_TOOL2 := "res://assets/images/effects/Repair_02.png"
const TEX_BUY_BADGE := "res://assets/images/effects/Buy.png"
const TEX_FIREWORK := "res://assets/images/effects/EffectFirework.png"
const TEX_STAR := "res://assets/images/effects/GUIWhiteStar.png"
const TEX_RENT_FX := "res://assets/images/effects/EffectRent.png"
const TEX_SHIELD := "res://assets/images/effects/Shield.png"
const TEX_BAR_BG := "res://assets/images/effects/IndicateBar_BG.png"
const TEX_BAR_FILL := "res://assets/images/effects/IndicateBar.png"
const TEX_SMOKE := "res://assets/images/effects/Smoke.png"

var plot_index: int = 0
var center_pos: Vector2 = Vector2.ZERO
var road_entry_pos: Vector2 = Vector2.ZERO
var state: int = State.EMPTY_PLAYER
var building_id: String = ""
var building_level: int = 1
var is_damaged: bool = false
var is_shielded: bool = false
var is_cursed: bool = false
var buy_cost: int = 0
var buyer_offer_price: int = 0
var is_selected: bool = false

var _work_timer: float = 0.0
var _work_duration: float = 1.0
var _work_workers: int = 0
var _work_action: String = ""
var _work_started: bool = false
var _pulse_time: float = 0.0
var _status_base_y: float = -76.0
var _smoke_timer: float = 1.5
var _offer_timer: float = 0.0

var _base_sprite: Sprite2D
var _door_sprite: Sprite2D
var _upgrade_sprite: Sprite2D
var _crack_sprite: Sprite2D
var _glow_sprite: Sprite2D
var _demolish_sprite: Sprite2D
var _status_sprite: Sprite2D
var _shield_sprite: Sprite2D
var _work_tool_sprite: Sprite2D
var _work_tool_sprite2: Sprite2D
var _level_label: Label
var _progress_bar: TextureProgressBar
var _tap_button: Button


func _ready() -> void:
	var spr_offset := Vector2(0, -ANCHOR_Y)

	_glow_sprite = Sprite2D.new()
	_glow_sprite.offset = spr_offset
	_glow_sprite.visible = false
	add_child(_glow_sprite)

	_base_sprite = Sprite2D.new()
	_base_sprite.offset = spr_offset
	add_child(_base_sprite)

	_door_sprite = Sprite2D.new()
	_door_sprite.offset = spr_offset
	_door_sprite.visible = false
	add_child(_door_sprite)

	_upgrade_sprite = Sprite2D.new()
	_upgrade_sprite.offset = spr_offset
	_upgrade_sprite.visible = false
	add_child(_upgrade_sprite)

	_crack_sprite = Sprite2D.new()
	_crack_sprite.texture = load(TEX_CRACKED) as Texture2D
	_crack_sprite.vframes = 5
	_crack_sprite.offset = spr_offset
	_crack_sprite.visible = false
	add_child(_crack_sprite)

	_demolish_sprite = Sprite2D.new()
	_demolish_sprite.texture = load(TEX_DESTROYING) as Texture2D
	_demolish_sprite.vframes = 7
	_demolish_sprite.offset = spr_offset
	_demolish_sprite.visible = false
	add_child(_demolish_sprite)

	_status_sprite = Sprite2D.new()
	_status_sprite.position = Vector2(0, -96)
	_status_sprite.visible = false
	add_child(_status_sprite)

	_shield_sprite = Sprite2D.new()
	_shield_sprite.texture = load(TEX_SHIELD) as Texture2D
	_shield_sprite.vframes = 3
	_shield_sprite.position = Vector2(36, -80)
	_shield_sprite.visible = false
	add_child(_shield_sprite)

	_work_tool_sprite = Sprite2D.new()
	_work_tool_sprite.texture = load(TEX_WORK_TOOL) as Texture2D
	_work_tool_sprite.position = Vector2(28, -94)
	_work_tool_sprite.visible = false
	add_child(_work_tool_sprite)

	_work_tool_sprite2 = Sprite2D.new()
	_work_tool_sprite2.texture = load(TEX_WORK_TOOL2) as Texture2D
	_work_tool_sprite2.position = Vector2(-28, -88)
	_work_tool_sprite2.visible = false
	add_child(_work_tool_sprite2)

	_level_label = Label.new()
	_level_label.position = Vector2(-50, 22)
	_level_label.size = Vector2(100, 22)
	_level_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_level_label.add_theme_font_size_override("font_size", 14)
	_level_label.add_theme_color_override("font_color", Color(1.0, 0.94, 0.55))
	_level_label.add_theme_color_override("font_outline_color", Color(0.12, 0.06, 0.02))
	_level_label.add_theme_constant_override("outline_size", 4)
	_level_label.visible = false
	add_child(_level_label)

	# 1:1 original IndicateBar (100x19 exact pixels, no stretch)
	_progress_bar = TextureProgressBar.new()
	_progress_bar.position = Vector2(-50, 24)
	_progress_bar.size = Vector2(100, 19)
	_progress_bar.min_value = 0.0
	_progress_bar.max_value = 1.0
	_progress_bar.step = 0.01
	_progress_bar.nine_patch_stretch = false
	_progress_bar.texture_under = load(TEX_BAR_BG) as Texture2D
	_progress_bar.texture_progress = load(TEX_BAR_FILL) as Texture2D
	_progress_bar.visible = false
	_progress_bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_progress_bar)

	_tap_button = Button.new()
	_tap_button.flat = true
	_tap_button.position = Vector2(-66, -104)
	_tap_button.size = Vector2(132, 128)
	_tap_button.focus_mode = Control.FOCUS_NONE
	var empty_style := StyleBoxEmpty.new()
	_tap_button.add_theme_stylebox_override("normal", empty_style)
	_tap_button.add_theme_stylebox_override("hover", empty_style)
	_tap_button.add_theme_stylebox_override("pressed", empty_style)
	_tap_button.add_theme_stylebox_override("focus", empty_style)
	_tap_button.pressed.connect(func() -> void:
		plot_tapped.emit(self)
	)
	add_child(_tap_button)

	_refresh_visuals()


func setup(index: int, cfg: Dictionary, road_graph: RoadGraph = null) -> void:
	plot_index = index
	center_pos = cfg.get("pos", Vector2.ZERO)
	position = center_pos + Vector2(0, ANCHOR_Y)
	building_id = str(cfg.get("building", ""))
	building_level = int(cfg.get("level", 1))
	is_damaged = bool(cfg.get("damaged", false))
	is_shielded = bool(cfg.get("shielded", false))
	is_cursed = bool(cfg.get("cursed", false))
	buy_cost = int(cfg.get("buy_cost", 0))

	var kind := str(cfg.get("kind", "empty_player"))
	match kind:
		"player_building":
			state = State.READY
		"npc_building":
			state = State.NPC_BUILDING
		"for_sale":
			state = State.FOR_SALE
		"empty_nonplayer":
			state = State.EMPTY_NONPLAYER
		_:
			state = State.EMPTY_PLAYER

	if road_graph != null:
		var proj: Dictionary = road_graph.project_point_to_road(get_door_world_pos())
		road_entry_pos = proj["pos"]
	else:
		road_entry_pos = get_door_world_pos() + Vector2(0, 26)

	if is_inside_tree():
		_refresh_visuals()


func get_door_world_pos() -> Vector2:
	if building_id.is_empty():
		return center_pos + Vector2(0, 38)
	var def := BuildingCatalog.get_def(building_id)
	var d_off: Vector2 = def.get("door_offset", Vector2(128, 190))
	return center_pos + (d_off - Vector2(128, 128))


func is_busy() -> bool:
	return state in [State.BUILDING, State.UPGRADING, State.REPAIRING, State.STRENGTHENING, State.DEMOLISHING]


func is_player_owned_building() -> bool:
	return state in [State.READY, State.UPGRADING, State.REPAIRING, State.STRENGTHENING, State.DEMOLISHING, State.LISTED_FOR_SALE, State.BUYER_OFFER] and not building_id.is_empty()


func can_villager_visit() -> bool:
	return state in [State.READY, State.NPC_BUILDING, State.FOR_SALE] and not building_id.is_empty() and not is_damaged


func set_selected(selected: bool) -> void:
	is_selected = selected
	if is_inside_tree():
		_refresh_visuals()


func set_damaged(damaged: bool) -> void:
	is_damaged = damaged
	if is_inside_tree():
		_refresh_visuals()


func set_npc_for_sale(for_sale: bool) -> void:
	if for_sale and state == State.NPC_BUILDING:
		state = State.FOR_SALE
	elif for_sale and state == State.EMPTY_NONPLAYER:
		state = State.FOR_SALE
	elif not for_sale and state == State.FOR_SALE:
		state = State.NPC_BUILDING if not building_id.is_empty() else State.EMPTY_NONPLAYER
	if is_inside_tree():
		_refresh_visuals()


func start_build(b_id: String, duration: float, workers: int) -> void:
	building_id = b_id
	building_level = 1
	is_damaged = false
	state = State.BUILDING
	_begin_work("build", duration, workers)


func start_upgrade(duration: float, workers: int) -> void:
	state = State.UPGRADING
	_begin_work("upgrade", duration, workers)


func start_repair(duration: float, workers: int) -> void:
	state = State.REPAIRING
	_begin_work("repair", duration, workers)


func start_strengthen(duration: float, workers: int) -> void:
	state = State.STRENGTHENING
	_begin_work("strengthen", duration, workers)


func start_demolish(duration: float, workers: int) -> void:
	state = State.DEMOLISHING
	_begin_work("demolish", duration, workers)


func start_list_for_sale(base_price: int) -> void:
	buyer_offer_price = int(round(float(base_price) * randf_range(0.95, 1.25)))
	_offer_timer = 3.0
	state = State.LISTED_FOR_SALE
	if is_inside_tree():
		_refresh_visuals()


func cancel_sale() -> void:
	buyer_offer_price = 0
	_offer_timer = 0.0
	state = State.READY
	if is_inside_tree():
		_refresh_visuals()


func complete_purchase() -> void:
	if state == State.EMPTY_NONPLAYER or (state == State.FOR_SALE and building_id.is_empty()):
		state = State.EMPTY_PLAYER
		buy_cost = 0
	elif state == State.FOR_SALE or state == State.NPC_BUILDING:
		state = State.READY
		buy_cost = 0
	if is_inside_tree():
		_refresh_visuals()


func complete_sell() -> void:
	building_id = ""
	building_level = 1
	is_damaged = false
	is_shielded = false
	buyer_offer_price = 0
	_offer_timer = 0.0
	state = State.EMPTY_PLAYER
	if is_inside_tree():
		_refresh_visuals()


func _play_sfx(sfx_name: String) -> void:
	var am := get_node_or_null("/root/AudioManager")
	if am != null:
		am.play_sfx(sfx_name)


func on_worker_arrived() -> void:
	if not is_busy():
		return
	if not _work_started:
		_work_started = true
		if state != State.BUILDING and not building_id.is_empty():
			play_door_anim()
		match state:
			State.BUILDING:
				_play_sfx("build")
			State.UPGRADING:
				_play_sfx("upgrade")
			State.REPAIRING:
				_play_sfx("repair")
			State.STRENGTHENING:
				_play_sfx("inspect")
			State.DEMOLISHING:
				_play_sfx("destroy")
		if is_inside_tree():
			_refresh_visuals()


func _begin_work(action: String, duration: float, workers: int) -> void:
	_work_action = action
	_work_timer = 0.0
	_work_duration = maxf(0.1, duration)
	_work_workers = workers
	_work_started = false
	if is_inside_tree():
		_refresh_visuals()


func tick(delta: float, speed_mult: float) -> void:
	if _shield_sprite != null and _shield_sprite.visible:
		_shield_sprite.frame = int(_work_timer * 6.0 + _pulse_time) % 3

	if _status_sprite != null and _status_sprite.visible:
		_pulse_time += delta * 4.0
		_status_sprite.position.y = _status_base_y + sin(_pulse_time) * 3.0

	if state in [State.READY, State.NPC_BUILDING] and not is_damaged and not building_id.is_empty():
		_smoke_timer -= delta
		if _smoke_timer <= 0.0:
			_smoke_timer = randf_range(2.2, 3.8)
			_spawn_chimney_smoke()

	if state == State.LISTED_FOR_SALE:
		_offer_timer -= delta
		if _offer_timer <= 0.0:
			state = State.BUYER_OFFER
			if is_inside_tree():
				_refresh_visuals()
			buyer_arrived.emit(self)

	if not is_busy():
		return

	if not _work_started:
		# Waiting for dwarf to walk along road and arrive at door!
		if _progress_bar != null:
			_progress_bar.value = 0.0
		return

	if _work_tool_sprite != null:
		_work_tool_sprite.visible = true
		_work_tool_sprite.rotation = sin(_work_timer * 10.0) * 0.42
	if _work_tool_sprite2 != null:
		_work_tool_sprite2.visible = true
		_work_tool_sprite2.rotation = -sin(_work_timer * 10.0) * 0.42

	_work_timer += delta * speed_mult
	var ratio: float = clampf(_work_timer / _work_duration, 0.0, 1.0)
	if _progress_bar != null:
		_progress_bar.value = ratio

	if state == State.BUILDING and _base_sprite != null:
		_base_sprite.frame = clampi(int(floor(ratio * 5.0)), 0, 4)
	elif state == State.DEMOLISHING and _demolish_sprite != null:
		_demolish_sprite.frame = clampi(int(floor(ratio * 7.0)), 0, 6)

	if _work_timer >= _work_duration:
		_finish_work()


func _finish_work() -> void:
	var finished_action: String = _work_action
	var workers_used: int = _work_workers
	_work_action = ""
	_work_workers = 0
	_work_started = false

	match finished_action:
		"build":
			state = State.READY
		"upgrade":
			building_level = mini(4, building_level + 1)
			state = State.READY
		"repair":
			is_damaged = false
			state = State.READY
		"strengthen":
			is_shielded = true
			state = State.READY
		"demolish":
			building_id = ""
			building_level = 1
			is_damaged = false
			is_shielded = false
			state = State.EMPTY_PLAYER

	if is_inside_tree():
		_refresh_visuals()
		if finished_action in ["build", "upgrade", "repair", "strengthen"]:
			play_celebration_fx()
			play_door_anim()
	work_finished.emit(self, finished_action, workers_used)


func _refresh_visuals() -> void:
	if _base_sprite == null:
		return

	_upgrade_sprite.visible = false
	if _door_sprite != null:
		_door_sprite.visible = false
	_crack_sprite.visible = false
	_glow_sprite.visible = false
	_demolish_sprite.visible = false
	_status_sprite.visible = false
	if _shield_sprite != null:
		_shield_sprite.visible = is_shielded and state in [State.READY, State.LISTED_FOR_SALE, State.BUYER_OFFER]
	if _work_tool_sprite != null:
		_work_tool_sprite.visible = is_busy() and _work_started
		var use_repair: bool = state in [State.BUILDING, State.REPAIRING]
		_work_tool_sprite.texture = load(TEX_REPAIR_TOOL1 if use_repair else TEX_WORK_TOOL) as Texture2D
	if _work_tool_sprite2 != null:
		_work_tool_sprite2.visible = is_busy() and _work_started
		var use_repair2: bool = state in [State.BUILDING, State.REPAIRING]
		_work_tool_sprite2.texture = load(TEX_REPAIR_TOOL2 if use_repair2 else TEX_WORK_TOOL2) as Texture2D
	_level_label.visible = false
	_progress_bar.visible = is_busy()

	if state == State.EMPTY_PLAYER or state == State.EMPTY_NONPLAYER:
		_base_sprite.texture = load(TEX_EMPTY_PLAYER if state == State.EMPTY_PLAYER else TEX_EMPTY_NONPLAYER) as Texture2D
		_base_sprite.vframes = 1
		_base_sprite.frame = 0
		_base_sprite.visible = true
		if is_selected:
			_glow_sprite.texture = load(TEX_EMPTY_SELECTION) as Texture2D
			_glow_sprite.vframes = 1
			_glow_sprite.frame = 0
			_glow_sprite.visible = true
		if state == State.EMPTY_NONPLAYER:
			_status_sprite.texture = load(TEX_ONSALE) as Texture2D
			_status_sprite.vframes = 2
			_status_sprite.frame = 0
			_status_base_y = -62.0
			_status_sprite.position = Vector2(0, _status_base_y)
			_status_sprite.scale = Vector2(0.88, 0.88)
			_status_sprite.visible = true
		return

	var def := BuildingCatalog.get_def(building_id)
	if def.is_empty():
		return

	var tex := load(str(def["texture"])) as Texture2D
	var vf: int = int(def["vframes"])
	_base_sprite.texture = tex
	_base_sprite.vframes = vf
	_base_sprite.visible = true

	var door_tex := load(str(def.get("door_texture", "res://assets/images/buildings/Door1.png"))) as Texture2D
	if _door_sprite != null and door_tex != null:
		_door_sprite.texture = door_tex
		_door_sprite.vframes = int(def.get("door_vframes", 3))
		_door_sprite.frame = 0
		_door_sprite.visible = state != State.BUILDING and state != State.DEMOLISHING

	if state == State.BUILDING:
		var ratio: float = clampf(_work_timer / _work_duration, 0.0, 1.0)
		_base_sprite.frame = clampi(int(floor(ratio * 5.0)), 0, 4) if _work_started else 0
	elif state == State.DEMOLISHING:
		_base_sprite.visible = false
		_demolish_sprite.visible = true
		var ratio_d: float = clampf(_work_timer / _work_duration, 0.0, 1.0)
		_demolish_sprite.frame = clampi(int(floor(ratio_d * 7.0)), 0, 6) if _work_started else 0
	else:
		var complete_f: int = int(def["complete_frame"])
		if state == State.NPC_BUILDING or state == State.FOR_SALE:
			_base_sprite.frame = int(def.get("alt_frame", complete_f))
		else:
			_base_sprite.frame = complete_f
		if building_level >= 2 and vf > int(def["upgrade_frame"]):
			_upgrade_sprite.texture = tex
			_upgrade_sprite.vframes = vf
			_upgrade_sprite.frame = int(def["upgrade_frame"])
			_upgrade_sprite.visible = true
		if is_damaged:
			_crack_sprite.visible = true
			_crack_sprite.frame = 0

	if is_selected:
		_glow_sprite.texture = tex
		_glow_sprite.vframes = vf
		_glow_sprite.frame = int(def["glow_frame"])
		_glow_sprite.visible = true

	if state == State.FOR_SALE or state == State.LISTED_FOR_SALE:
		_status_sprite.texture = load(TEX_ONSALE) as Texture2D
		_status_sprite.vframes = 2
		_status_sprite.frame = 0 if state == State.FOR_SALE else 1
		_status_base_y = -104.0
		_status_sprite.position = Vector2(0, _status_base_y)
		_status_sprite.scale = Vector2(0.95, 0.95)
		_status_sprite.visible = true
	elif state == State.BUYER_OFFER:
		_status_sprite.texture = load(TEX_BUY_BADGE) as Texture2D
		_status_sprite.vframes = 1
		_status_sprite.frame = 0
		_status_base_y = -108.0
		_status_sprite.position = Vector2(0, _status_base_y)
		_status_sprite.scale = Vector2(0.95, 0.95)
		_status_sprite.visible = true
	elif is_damaged and not is_busy():
		_status_sprite.texture = load(TEX_BROKEN) as Texture2D
		_status_sprite.vframes = 1
		_status_sprite.frame = 0
		_status_base_y = -108.0
		_status_sprite.position = Vector2(0, _status_base_y)
		_status_sprite.scale = Vector2(0.95, 0.95)
		_status_sprite.visible = true

	if state in [State.READY, State.NPC_BUILDING, State.FOR_SALE, State.LISTED_FOR_SALE, State.BUYER_OFFER]:
		_level_label.visible = true
		if state == State.NPC_BUILDING:
			_level_label.text = str(def["name"])
		else:
			_level_label.text = "%s Lv.%d" % [str(def["name"]), building_level]


func play_door_anim() -> void:
	if _door_sprite == null or not _door_sprite.visible or _door_sprite.vframes < 3:
		return
	var tw := create_tween()
	tw.tween_callback(func() -> void: _door_sprite.frame = 1)
	tw.tween_interval(0.08)
	tw.tween_callback(func() -> void: _door_sprite.frame = 2)
	tw.tween_interval(0.16)
	tw.tween_callback(func() -> void: _door_sprite.frame = 1)
	tw.tween_interval(0.08)
	tw.tween_callback(func() -> void: _door_sprite.frame = 0)


func play_rent_fx(amount: int) -> void:
	var fx := Sprite2D.new()
	fx.texture = load(TEX_RENT_FX) as Texture2D
	fx.vframes = 11
	fx.position = Vector2(0, -108)
	add_child(fx)

	var lbl := Label.new()
	lbl.text = "+$%d" % amount
	lbl.position = Vector2(-55, -124)
	lbl.size = Vector2(110, 26)
	lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	lbl.add_theme_font_size_override("font_size", 18)
	lbl.add_theme_color_override("font_color", Color(1.0, 0.92, 0.25))
	lbl.add_theme_color_override("font_outline_color", Color(0.18, 0.08, 0.02))
	lbl.add_theme_constant_override("outline_size", 5)
	add_child(lbl)

	var tw := create_tween()
	tw.set_parallel(true)
	tw.tween_method(func(v: float) -> void:
		if is_instance_valid(fx):
			fx.frame = clampi(int(v), 0, 10)
	, 0.0, 10.9, 0.72)
	tw.tween_property(fx, "position:y", -142.0, 0.72)
	tw.tween_property(lbl, "position:y", -168.0, 0.9)
	tw.tween_property(lbl, "modulate:a", 0.0, 0.9)
	tw.set_parallel(false)
	tw.tween_callback(func() -> void:
		if is_instance_valid(fx):
			fx.queue_free()
		if is_instance_valid(lbl):
			lbl.queue_free()
	)


func play_celebration_fx() -> void:
	var fw := Sprite2D.new()
	fw.texture = load(TEX_FIREWORK) as Texture2D
	fw.position = Vector2(0, -88)
	fw.scale = Vector2(0.4, 0.4)
	add_child(fw)

	var tw := create_tween()
	tw.set_parallel(true)
	tw.tween_property(fw, "scale", Vector2(1.2, 1.2), 0.45)
	tw.tween_property(fw, "modulate:a", 0.0, 0.55)
	tw.set_parallel(false)
	tw.tween_callback(func() -> void:
		if is_instance_valid(fw):
			fw.queue_free()
	)

	for i in range(4):
		var star := Sprite2D.new()
		star.texture = load(TEX_STAR) as Texture2D
		star.position = Vector2(0, -68)
		star.scale = Vector2(0.75, 0.75)
		add_child(star)
		var ang: float = TAU * float(i) / 4.0 + 0.4
		var target := Vector2(cos(ang), sin(ang)) * 56.0 + Vector2(0, -84)
		var stw := create_tween()
		stw.set_parallel(true)
		stw.tween_property(star, "position", target, 0.48)
		stw.tween_property(star, "modulate:a", 0.0, 0.48)
		stw.set_parallel(false)
		stw.tween_callback(func() -> void:
			if is_instance_valid(star):
				star.queue_free()
		)


func _spawn_chimney_smoke() -> void:
	var sm := Sprite2D.new()
	sm.texture = load(TEX_SMOKE) as Texture2D
	sm.position = Vector2(18, -112)
	sm.scale = Vector2(0.45, 0.45)
	sm.modulate = Color(1, 1, 1, 0.72)
	add_child(sm)
	var tw := create_tween()
	tw.set_parallel(true)
	tw.tween_property(sm, "position", Vector2(28, -158), 1.4)
	tw.tween_property(sm, "scale", Vector2(0.95, 0.95), 1.4)
	tw.tween_property(sm, "modulate:a", 0.0, 1.4)
	tw.set_parallel(false)
	tw.tween_callback(func() -> void:
		if is_instance_valid(sm):
			sm.queue_free()
	)
