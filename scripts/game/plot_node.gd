class_name PlotNode
extends Node2D

signal plot_tapped(plot: PlotNode)
signal work_finished(plot: PlotNode, finished_action: String, workers_used: int)
signal buyer_arrived(plot: PlotNode)

enum State {
	EMPTY_PLAYER,
	EMPTY_NONPLAYER,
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

const TEX_EMPTY_PLAYER := "res://assets/images/buildings/emptyslot/es_player.png"
const TEX_EMPTY_NONPLAYER := "res://assets/images/buildings/emptyslot/es_nonplayer.png"
const TEX_EMPTY_SELECTION := "res://assets/images/buildings/emptyslot/es_selection.png"
const TEX_DESTROYING := "res://assets/images/buildings/Destroing.png"
const TEX_BROKEN := "res://assets/images/effects/broken.png"
const TEX_ONSALE := "res://assets/images/effects/onsale.png"
const TEX_WORK_TOOL := "res://assets/images/effects/Upgrade_01.png"
const TEX_WORK_TOOL2 := "res://assets/images/effects/Upgrade_02.png"
const TEX_REPAIR_TOOL1 := "res://assets/images/effects/Repair_01.png"
const TEX_REPAIR_TOOL2 := "res://assets/images/effects/Repair_02.png"
const TEX_DOOR1 := "res://assets/images/buildings/Door1.png"
const TEX_BUY_BADGE := "res://assets/images/effects/Buy.png"
const TEX_FIREWORK := "res://assets/images/effects/EffectFirework.png"
const TEX_STAR := "res://assets/images/effects/GUIWhiteStar.png"
const TEX_RENT_FX := "res://assets/images/effects/EffectRent.png"
const TEX_SHIELD := "res://assets/images/effects/Shield.png"
const TEX_BAR_BG := "res://assets/images/effects/IndicateBar_BG.png"
const TEX_BAR_FILL := "res://assets/images/effects/IndicateBar.png"
const TEX_SMOKE := "res://assets/images/effects/Smoke.png"
const SPRITE_SCALE := Vector2(0.76, 0.76)

var plot_index: int = 0
var state: int = State.EMPTY_PLAYER
var building_id: String = ""
var building_level: int = 1
var is_damaged: bool = false
var is_shielded: bool = false
var buy_cost: int = 0
var buyer_offer_price: int = 0
var is_selected: bool = false

var _work_timer: float = 0.0
var _work_duration: float = 1.0
var _work_workers: int = 0
var _work_action: String = ""
var _pulse_time: float = 0.0
var _status_base_y: float = -34.0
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
	_glow_sprite = Sprite2D.new()
	_glow_sprite.scale = SPRITE_SCALE
	_glow_sprite.visible = false
	add_child(_glow_sprite)

	_base_sprite = Sprite2D.new()
	_base_sprite.scale = SPRITE_SCALE
	add_child(_base_sprite)

	_door_sprite = Sprite2D.new()
	_door_sprite.texture = load(TEX_DOOR1)
	_door_sprite.vframes = 3
	_door_sprite.scale = SPRITE_SCALE
	_door_sprite.visible = false
	add_child(_door_sprite)

	_upgrade_sprite = Sprite2D.new()
	_upgrade_sprite.scale = SPRITE_SCALE
	_upgrade_sprite.visible = false
	add_child(_upgrade_sprite)

	_crack_sprite = Sprite2D.new()
	_crack_sprite.scale = SPRITE_SCALE
	_crack_sprite.visible = false
	add_child(_crack_sprite)

	_demolish_sprite = Sprite2D.new()
	_demolish_sprite.scale = SPRITE_SCALE
	_demolish_sprite.texture = load(TEX_DESTROYING)
	_demolish_sprite.vframes = 7
	_demolish_sprite.visible = false
	add_child(_demolish_sprite)

	_status_sprite = Sprite2D.new()
	_status_sprite.position = Vector2(0, -62)
	_status_sprite.scale = Vector2(0.85, 0.85)
	_status_sprite.visible = false
	add_child(_status_sprite)

	_shield_sprite = Sprite2D.new()
	_shield_sprite.texture = load(TEX_SHIELD)
	_shield_sprite.vframes = 3
	_shield_sprite.position = Vector2(28, -36)
	_shield_sprite.scale = Vector2(0.85, 0.85)
	_shield_sprite.visible = false
	add_child(_shield_sprite)

	_work_tool_sprite = Sprite2D.new()
	_work_tool_sprite.texture = load(TEX_WORK_TOOL)
	_work_tool_sprite.position = Vector2(22, -48)
	_work_tool_sprite.scale = Vector2(0.75, 0.75)
	_work_tool_sprite.visible = false
	add_child(_work_tool_sprite)

	_work_tool_sprite2 = Sprite2D.new()
	_work_tool_sprite2.texture = load(TEX_WORK_TOOL2)
	_work_tool_sprite2.position = Vector2(-22, -44)
	_work_tool_sprite2.scale = Vector2(0.72, 0.72)
	_work_tool_sprite2.visible = false
	add_child(_work_tool_sprite2)

	_level_label = Label.new()
	_level_label.position = Vector2(-50, 34)
	_level_label.size = Vector2(100, 24)
	_level_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_level_label.add_theme_font_size_override("font_size", 15)
	_level_label.add_theme_color_override("font_color", Color(1.0, 0.92, 0.45))
	_level_label.add_theme_color_override("font_outline_color", Color(0.1, 0.06, 0.02))
	_level_label.add_theme_constant_override("outline_size", 4)
	_level_label.visible = false
	add_child(_level_label)

	_progress_bar = TextureProgressBar.new()
	_progress_bar.position = Vector2(-50, 38)
	_progress_bar.size = Vector2(100, 19)
	_progress_bar.min_value = 0.0
	_progress_bar.max_value = 1.0
	_progress_bar.step = 0.01
	_progress_bar.texture_under = load(TEX_BAR_BG)
	_progress_bar.texture_progress = load(TEX_BAR_FILL)
	_progress_bar.visible = false
	_progress_bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_progress_bar)

	_tap_button = Button.new()
	_tap_button.flat = true
	_tap_button.position = Vector2(-62, -62)
	_tap_button.size = Vector2(124, 124)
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


func setup(index: int, cfg: Dictionary) -> void:
	plot_index = index
	position = cfg.get("pos", Vector2.ZERO)
	building_id = str(cfg.get("building", ""))
	building_level = int(cfg.get("level", 1))
	is_damaged = bool(cfg.get("damaged", false))
	is_shielded = bool(cfg.get("shielded", false))
	buy_cost = int(cfg.get("buy_cost", 0))

	var kind := str(cfg.get("kind", "empty_player"))
	match kind:
		"player_building":
			state = State.READY
		"for_sale":
			state = State.FOR_SALE
		"empty_nonplayer":
			state = State.EMPTY_NONPLAYER
		_:
			state = State.EMPTY_PLAYER

	if is_inside_tree():
		_refresh_visuals()


func is_busy() -> bool:
	return state in [State.BUILDING, State.UPGRADING, State.REPAIRING, State.STRENGTHENING, State.DEMOLISHING]


func is_player_owned_building() -> bool:
	return state in [State.READY, State.UPGRADING, State.REPAIRING, State.STRENGTHENING, State.DEMOLISHING] and not building_id.is_empty()


func set_selected(selected: bool) -> void:
	is_selected = selected
	if is_inside_tree():
		_refresh_visuals()


func set_damaged(damaged: bool) -> void:
	is_damaged = damaged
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
	buyer_offer_price = int(round(float(base_price) * randf_range(1.0, 1.25)))
	_offer_timer = 2.6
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
	if state == State.EMPTY_NONPLAYER:
		state = State.EMPTY_PLAYER
		buy_cost = 0
	elif state == State.FOR_SALE:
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


func _begin_work(action: String, duration: float, workers: int) -> void:
	_work_action = action
	_work_timer = 0.0
	_work_duration = max(0.1, duration)
	_work_workers = workers
	if is_inside_tree():
		_refresh_visuals()


func tick(delta: float, speed_mult: float) -> void:
	if _shield_sprite != null and _shield_sprite.visible:
		_shield_sprite.frame = int(_work_timer * 6.0 + _pulse_time) % 3

	if _status_sprite != null and _status_sprite.visible:
		_pulse_time += delta * 4.0
		_status_sprite.position.y = _status_base_y + sin(_pulse_time) * 3.0

	if state == State.READY and not is_damaged and not building_id.is_empty():
		_smoke_timer -= delta
		if _smoke_timer <= 0.0:
			_smoke_timer = randf_range(2.2, 3.6)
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

	if _work_tool_sprite != null:
		_work_tool_sprite.visible = true
		_work_tool_sprite.rotation = sin(_work_timer * 10.0) * 0.42
	if _work_tool_sprite2 != null:
		_work_tool_sprite2.visible = true
		_work_tool_sprite2.rotation = -sin(_work_timer * 10.0) * 0.42

	_work_timer += delta * speed_mult
	var ratio := clampf(_work_timer / _work_duration, 0.0, 1.0)
	if _progress_bar != null:
		_progress_bar.value = ratio

	if state == State.BUILDING and _base_sprite != null:
		_base_sprite.frame = clampi(int(floor(ratio * 5.0)), 0, 4)
	elif state == State.DEMOLISHING and _demolish_sprite != null:
		_demolish_sprite.frame = clampi(int(floor(ratio * 7.0)), 0, 6)

	if _work_timer >= _work_duration:
		_finish_work()


func _finish_work() -> void:
	var finished_action := _work_action
	var workers_used := _work_workers
	_work_action = ""
	_work_workers = 0

	match finished_action:
		"build":
			state = State.READY
		"upgrade":
			building_level = min(3, building_level + 1)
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
		_work_tool_sprite.visible = is_busy()
		var use_repair := state in [State.BUILDING, State.REPAIRING]
		_work_tool_sprite.texture = load(TEX_REPAIR_TOOL1 if use_repair else TEX_WORK_TOOL)
	if _work_tool_sprite2 != null:
		_work_tool_sprite2.visible = is_busy()
		var use_repair2 := state in [State.BUILDING, State.REPAIRING]
		_work_tool_sprite2.texture = load(TEX_REPAIR_TOOL2 if use_repair2 else TEX_WORK_TOOL2)
	_level_label.visible = false
	_progress_bar.visible = is_busy()

	if state == State.EMPTY_PLAYER or state == State.EMPTY_NONPLAYER:
		_base_sprite.texture = load(TEX_EMPTY_PLAYER if state == State.EMPTY_PLAYER else TEX_EMPTY_NONPLAYER)
		_base_sprite.vframes = 1
		_base_sprite.frame = 0
		_base_sprite.visible = true
		if is_selected:
			_glow_sprite.texture = load(TEX_EMPTY_SELECTION)
			_glow_sprite.vframes = 1
			_glow_sprite.frame = 0
			_glow_sprite.visible = true
		if state == State.EMPTY_NONPLAYER:
			_status_sprite.texture = load(TEX_ONSALE)
			_status_sprite.vframes = 2
			_status_sprite.frame = 0
			_status_base_y = -14.0
			_status_sprite.position = Vector2(0, _status_base_y)
			_status_sprite.scale = Vector2(0.72, 0.72)
			_status_sprite.visible = true
		return

	var def := BuildingCatalog.get_def(building_id)
	if def.is_empty():
		return

	var tex: Texture2D = load(str(def["texture"]))
	var vf: int = int(def["vframes"])
	_base_sprite.texture = tex
	_base_sprite.vframes = vf
	_base_sprite.visible = true

	if state == State.BUILDING:
		var ratio := clampf(_work_timer / max(0.1, _work_duration), 0.0, 1.0)
		_base_sprite.frame = clampi(int(floor(ratio * 5.0)), 0, 4)
		return

	if state == State.DEMOLISHING:
		_base_sprite.frame = int(def["complete_frame"])
		_demolish_sprite.visible = true
		return

	_base_sprite.frame = int(def["complete_frame"])
	if _door_sprite != null and building_id == "cottage":
		_door_sprite.visible = true

	if building_level >= 2:
		_upgrade_sprite.texture = tex
		_upgrade_sprite.vframes = vf
		_upgrade_sprite.frame = int(def["upgrade_frame"])
		_upgrade_sprite.visible = true

	if is_damaged:
		_crack_sprite.texture = tex
		_crack_sprite.vframes = vf
		_crack_sprite.frame = int(def["crack_frame"])
		_crack_sprite.visible = true

	if is_selected:
		_glow_sprite.texture = tex
		_glow_sprite.vframes = vf
		_glow_sprite.frame = int(def["glow_frame"])
		_glow_sprite.visible = true

	if state == State.FOR_SALE or state == State.LISTED_FOR_SALE:
		_status_sprite.texture = load(TEX_ONSALE)
		_status_sprite.vframes = 2
		_status_sprite.frame = 1 if state == State.LISTED_FOR_SALE else 0
		_status_base_y = -34.0
		_status_sprite.position = Vector2(0, _status_base_y)
		_status_sprite.scale = Vector2(0.75, 0.75)
		_status_sprite.visible = true
	elif state == State.BUYER_OFFER:
		_status_sprite.texture = load(TEX_BUY_BADGE)
		_status_sprite.vframes = 1
		_status_sprite.frame = 0
		_status_base_y = -38.0
		_status_sprite.position = Vector2(0, _status_base_y)
		_status_sprite.scale = Vector2(0.95, 0.95)
		_status_sprite.visible = true
	elif is_damaged:
		_status_sprite.texture = load(TEX_BROKEN)
		_status_sprite.vframes = 1
		_status_sprite.frame = 0
		_status_base_y = -34.0
		_status_sprite.position = Vector2(0, _status_base_y)
		_status_sprite.scale = Vector2(0.75, 0.75)
		_status_sprite.visible = true

	if state in [State.READY, State.UPGRADING, State.REPAIRING, State.STRENGTHENING, State.FOR_SALE, State.LISTED_FOR_SALE, State.BUYER_OFFER]:
		_level_label.text = "★".repeat(building_level)
		_level_label.visible = true


func spawn_floating_text(text: String, color: Color) -> void:
	if not is_inside_tree():
		return
	var lbl := Label.new()
	lbl.text = text
	lbl.position = Vector2(-55, -56)
	lbl.size = Vector2(110, 28)
	lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	lbl.add_theme_font_size_override("font_size", 18)
	lbl.add_theme_color_override("font_color", color)
	lbl.add_theme_color_override("font_outline_color", Color(0.08, 0.05, 0.02))
	lbl.add_theme_constant_override("outline_size", 4)
	lbl.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(lbl)

	var tw := create_tween()
	tw.set_parallel(true)
	tw.tween_property(lbl, "position:y", lbl.position.y - 38.0, 1.05)
	tw.tween_property(lbl, "modulate:a", 0.0, 1.05)
	tw.finished.connect(lbl.queue_free)


func play_rent_fx() -> void:
	if not is_inside_tree():
		return
	var fx := Sprite2D.new()
	fx.texture = load(TEX_RENT_FX)
	fx.vframes = 11
	fx.position = Vector2(0, -18)
	fx.scale = Vector2(0.85, 0.85)
	add_child(fx)
	var tw := create_tween()
	tw.tween_method(func(v: float) -> void:
		if is_instance_valid(fx):
			fx.frame = clampi(int(v), 0, 10)
	, 0.0, 10.9, 0.65)
	tw.finished.connect(fx.queue_free)


func _spawn_chimney_smoke() -> void:
	if not is_inside_tree():
		return
	var sm := Sprite2D.new()
	sm.texture = load(TEX_SMOKE)
	sm.position = Vector2(14, -44)
	sm.scale = Vector2(0.18, 0.18)
	sm.modulate = Color(1.0, 1.0, 1.0, 0.55)
	add_child(sm)
	var tw := create_tween()
	tw.set_parallel(true)
	tw.tween_property(sm, "position", Vector2(24, -76), 1.8)
	tw.tween_property(sm, "scale", Vector2(0.36, 0.36), 1.8)
	tw.tween_property(sm, "modulate:a", 0.0, 1.8)
	tw.finished.connect(sm.queue_free)


func play_door_anim() -> void:
	if _door_sprite == null or not _door_sprite.visible:
		return
	var tw := create_tween()
	tw.tween_callback(func() -> void: _door_sprite.frame = 1)
	tw.tween_interval(0.12)
	tw.tween_callback(func() -> void: _door_sprite.frame = 2)
	tw.tween_interval(0.30)
	tw.tween_callback(func() -> void: _door_sprite.frame = 1)
	tw.tween_interval(0.12)
	tw.tween_callback(func() -> void: _door_sprite.frame = 0)


func play_celebration_fx() -> void:
	if not is_inside_tree():
		return
	for i in range(8):
		var p := Sprite2D.new()
		p.texture = load(TEX_FIREWORK if i % 2 == 0 else TEX_STAR)
		p.position = Vector2(0, -16)
		p.scale = Vector2(0.85, 0.85)
		add_child(p)
		var ang := float(i) * (TAU / 8.0)
		var dest := Vector2(cos(ang), sin(ang)) * randf_range(38.0, 62.0) + Vector2(0, -24)
		var tw := create_tween()
		tw.set_parallel(true)
		tw.tween_property(p, "position", dest, 0.65)
		tw.tween_property(p, "modulate:a", 0.0, 0.65)
		tw.finished.connect(p.queue_free)
