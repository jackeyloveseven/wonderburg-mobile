extends Control

const RENT_CYCLE_SECONDS := 12.0
const STRENGTHEN_DEFAULT_GOLD := 13000

var level_data: Dictionary = {}
var gold: int = 0
var materials: int = 0
var total_workers: int = 0
var busy_workers: int = 0
var unlocked_blueprints: Array[String] = []

var time_left: float = 750.0
var rent_timer: float = 0.0
var breakage_timer: float = 0.0
var for_sale_timer: float = 8.0

var speed_active: float = 0.0
var speed_cd: float = 0.0
var euphoria_active: float = 0.0
var euphoria_cd: float = 0.0
var force_sell_cd: float = 0.0

var upgrade_count: int = 0
var repair_count: int = 0
var strengthen_count: int = 0
var completed_goals: Dictionary = {}
var is_game_over: bool = false
var is_paused: bool = false
var active_tab: String = "goals"
var slot_submenu: String = "root" # root, residential, functional

var plots: Array[PlotNode] = []
var selected_plot: PlotNode = null
var workers: Array[WorkerAgent] = []
var villagers: Array[VillagerAgent] = []
var road_graph: RoadGraph = RoadGraph.new()
var _active_order: Dictionary = {}
var _tut_step: int = 0
var _tut_t: float = 0.0

@onready var _stage: Control = $Stage
@onready var _left_orn: TextureRect = $LeftOrn
@onready var _right_orn: TextureRect = $RightOrn
@onready var _map_bg: Sprite2D = $Stage/MapBG
@onready var _world_layer: Node2D = $Stage/WorldLayer
@onready var _ambient_layer: Node2D = $Stage/AmbientLayer

@onready var _top_arrow: TextureRect = $Stage/HudLayer/TopUI/TimerArrow
@onready var _time_label: Label = $Stage/HudLayer/TopUI/TimeLabel
@onready var _gold_label: Label = $Stage/HudLayer/TopUI/GoldLabel
@onready var _mat_label: Label = $Stage/HudLayer/TopUI/MatLabel
@onready var _worker_label: Label = $Stage/HudLayer/TopUI/WorkerLabel
@onready var _level_banner: Label = $Stage/HudLayer/LevelBannerBox/LevelBanner

@onready var _desk_bg: TextureRect = $Stage/HudLayer/DeskBG
@onready var _avatar_img: TextureRect = $Stage/HudLayer/AvatarImg
@onready var _avatar_name: Label = $Stage/HudLayer/AvatarNameLabel
@onready var _goals_view: Control = $Stage/HudLayer/GoalsView
@onready var _goals_list: VBoxContainer = $Stage/HudLayer/GoalsView/GoalsList
@onready var _rent_arrow: TextureRect = $Stage/HudLayer/GoalsView/RentClock/RentArrow
@onready var _rent_val_label: Label = $Stage/HudLayer/GoalsView/RentClock/RentValLabel
@onready var _action_view: Control = $Stage/HudLayer/ActionView
@onready var _desk_title: Label = $Stage/HudLayer/ActionView/DeskTitle
@onready var _desk_hint: Label = $Stage/HudLayer/ActionView/DeskHint
@onready var _order_bar: TextureProgressBar = $Stage/HudLayer/ActionView/OrderBar
@onready var _buttons_grid: HBoxContainer = $Stage/HudLayer/ActionView/ButtonsGrid

@onready var _tab_btns: Dictionary = {
	"goals": $Stage/HudLayer/TabBtnGoals,
	"spells": $Stage/HudLayer/TabBtnSpells,
	"materials": $Stage/HudLayer/TabBtnMaterials,
	"blueprints": $Stage/HudLayer/TabBtnBlueprints,
}
@onready var _gear_a: Sprite2D = $Stage/HudLayer/GearA
@onready var _gear_b: Sprite2D = $Stage/HudLayer/GearB
@onready var _tut_arrow: Node2D = $Stage/HudLayer/TutorialArrow
@onready var _goal_medals: Array = [
	$Stage/HudLayer/GoalMedals/M1,
	$Stage/HudLayer/GoalMedals/M2,
	$Stage/HudLayer/GoalMedals/M3,
]

@onready var _intro_dialog: Control = $Stage/HudLayer/IntroDialog
@onready var _intro_avatar: TextureRect = $Stage/HudLayer/IntroDialog/Avatar
@onready var _intro_speaker: Label = $Stage/HudLayer/IntroDialog/Speaker
@onready var _intro_text: Label = $Stage/HudLayer/IntroDialog/Text

@onready var _end_modal: Control = $Stage/HudLayer/EndModal
@onready var _end_stamp: TextureRect = $Stage/HudLayer/EndModal/Stamp
@onready var _end_title: Label = $Stage/HudLayer/EndModal/Title
@onready var _end_detail: Label = $Stage/HudLayer/EndModal/Detail
@onready var _end_next_btn: TextureButton = $Stage/HudLayer/EndModal/NextBtn
@onready var _pause_modal: Control = $Stage/HudLayer/PauseModal


func _ready() -> void:
	theme = GameState.get_ui_theme()
	_setup_level(GameState.current_level_id)
	resized.connect(_on_resized)
	_on_resized()


func _on_resized() -> void:
	GameState.apply_stage_frame(size, _stage, _left_orn, _right_orn)


func _setup_level(level_id: int) -> void:
	level_data = LevelCatalog.get_level(level_id)
	gold = int(level_data["start_gold"])
	materials = int(level_data["start_materials"])
	total_workers = int(level_data["start_workers"])
	busy_workers = 0
	unlocked_blueprints.clear()
	for bp in level_data["unlocked_blueprints"]:
		unlocked_blueprints.append(str(bp))

	time_left = float(level_data["time_limit"])
	rent_timer = 0.0
	breakage_timer = float(level_data.get("breakage_interval", 0.0))
	for_sale_timer = 9.0
	speed_active = 0.0
	speed_cd = 0.0
	euphoria_active = 0.0
	euphoria_cd = 0.0
	force_sell_cd = 0.0
	upgrade_count = 0
	repair_count = 0
	strengthen_count = 0
	completed_goals.clear()
	_active_order.clear()
	is_game_over = false
	is_paused = false
	selected_plot = null
	active_tab = "goals"
	slot_submenu = "root"
	_tut_step = 1 if level_id == 1 else 0

	if _map_bg != null:
		_map_bg.texture = load(str(level_data["bg"])) as Texture2D

	for child in _world_layer.get_children():
		child.queue_free()
	for child in _ambient_layer.get_children():
		child.queue_free()
	plots.clear()
	workers.clear()
	villagers.clear()

	road_graph = RoadGraph.new()
	road_graph.setup(level_data.get("road_nodes", []), level_data.get("road_edges", []))

	# Load map foreground overlays into WorldLayer so they Y-sort with characters and buildings
	for ovl in level_data.get("overlays", []):
		var tex := load(str(ovl["path"])) as Texture2D
		if tex != null:
			var spr := Sprite2D.new()
			spr.texture = tex
			spr.centered = false
			var op: Vector2 = ovl["pos"]
			spr.position = op
			_world_layer.add_child(spr)

	var plot_configs: Array = level_data["plots"]
	for i in range(plot_configs.size()):
		var p := PlotNode.new()
		_world_layer.add_child(p)
		p.setup(i, plot_configs[i], road_graph)
		p.plot_tapped.connect(_on_plot_tapped)
		p.work_finished.connect(_on_plot_work_finished)
		p.buyer_arrived.connect(_on_plot_buyer_arrived)
		plots.append(p)

	var hub: Vector2 = level_data.get("hub_pos", Vector2(512, 300))
	for i in range(total_workers):
		var w := WorkerAgent.new()
		_world_layer.add_child(w)
		w.setup(road_graph, hub, hub + Vector2(i * 14 - 7, 0))
		workers.append(w)

	var node_count: int = road_graph.nodes.size()
	if node_count > 0:
		for i in range(5):
			var v := VillagerAgent.new()
			_world_layer.add_child(v)
			v.setup(road_graph, i, i % node_count, plots)
			villagers.append(v)

	for i in range(4):
		var bf := AmbientButterfly.new()
		_ambient_layer.add_child(bf)
		bf.setup(Rect2(60, 70, 900, 460))

	if _level_banner != null:
		_level_banner.text = str(level_data["name"])
	if _end_modal != null:
		_end_modal.visible = false
	if _pause_modal != null:
		_pause_modal.visible = false

	_update_tutorial_ui()
	AudioManager.play_bgm(str(level_data["music"]))
	_refresh_hud()
	_rebuild_desk()


func _process(delta: float) -> void:
	if is_paused or is_game_over:
		return

	if not GameState.relaxed_mode:
		time_left = maxf(0.0, time_left - delta)
		if time_left <= 0.0:
			_trigger_end(false)
			return

	var speed_mult: float = 1.6 if speed_active > 0.0 else 1.0
	if speed_active > 0.0:
		speed_active = maxf(0.0, speed_active - delta)
	if speed_cd > 0.0:
		speed_cd = maxf(0.0, speed_cd - delta)
	if euphoria_active > 0.0:
		euphoria_active = maxf(0.0, euphoria_active - delta)
	if euphoria_cd > 0.0:
		euphoria_cd = maxf(0.0, euphoria_cd - delta)
	if force_sell_cd > 0.0:
		force_sell_cd = maxf(0.0, force_sell_cd - delta)

	rent_timer += delta
	if rent_timer >= RENT_CYCLE_SECONDS:
		rent_timer -= RENT_CYCLE_SECONDS
		collect_rent_cycle()

	var brk_interval: float = float(level_data.get("breakage_interval", 0.0))
	if brk_interval > 0.0:
		breakage_timer -= delta
		if breakage_timer <= 0.0:
			breakage_timer = brk_interval
			_trigger_random_breakage()

	for_sale_timer -= delta
	if for_sale_timer <= 0.0:
		for_sale_timer = randf_range(12.0, 20.0)
		_trigger_npc_for_sale()

	if not _active_order.is_empty():
		_active_order["elapsed"] = float(_active_order["elapsed"]) + delta
		if float(_active_order["elapsed"]) >= float(_active_order["duration"]):
			_complete_active_order()

	for p in plots:
		p.tick(delta, speed_mult)
	for w in workers:
		w.tick(delta, speed_mult)
	for v in villagers:
		v.tick(delta)

	_tut_t += delta
	if _tut_arrow != null and _tut_arrow.visible:
		_tut_arrow.position.y += sin(_tut_t * 6.0) * 0.45

	_refresh_hud()
	_check_goals()


func _refresh_hud() -> void:
	if _gold_label != null:
		_gold_label.text = _fmt_num(gold)
	if _mat_label != null:
		_mat_label.text = _fmt_num(materials)
	if _worker_label != null:
		var free_w: int = maxi(0, total_workers - busy_workers)
		_worker_label.text = "%d/%d" % [free_w, total_workers]

	if _time_label != null:
		if GameState.relaxed_mode:
			_time_label.text = "休闲"
			if _top_arrow != null:
				_top_arrow.rotation = 0.0
		else:
			var secs: int = int(ceil(time_left))
			_time_label.text = "%02d:%02d" % [secs / 60, secs % 60]
			if _top_arrow != null:
				var lim: float = maxf(1.0, float(level_data["time_limit"]))
				var ratio: float = clampf(1.0 - time_left / lim, 0.0, 1.0)
				_top_arrow.rotation = ratio * TAU

	if _rent_arrow != null:
		_rent_arrow.rotation = (rent_timer / RENT_CYCLE_SECONDS) * TAU
	if _rent_val_label != null:
		_rent_val_label.text = "$%s" % _fmt_num(get_projected_rent())

	if _order_bar != null:
		if not _active_order.is_empty() and active_tab != "goals":
			_order_bar.visible = true
			_order_bar.value = clampf(float(_active_order["elapsed"]) / maxf(0.1, float(_active_order["duration"])), 0.0, 1.0)
		else:
			_order_bar.visible = false

	_refresh_goals_list()


func _fmt_num(n: int) -> String:
	var s := str(n)
	var out := ""
	var cnt := 0
	for i in range(s.length() - 1, -1, -1):
		if cnt > 0 and cnt % 3 == 0:
			out = "," + out
		out = s[i] + out
		cnt += 1
	return out


func get_projected_rent() -> int:
	var total: int = 0
	var mult: int = 2 if euphoria_active > 0.0 else 1
	for p in plots:
		if p.state in [PlotNode.State.READY, PlotNode.State.LISTED_FOR_SALE, PlotNode.State.BUYER_OFFER] and not p.is_damaged and not p.building_id.is_empty():
			total += BuildingCatalog.get_rent(p.building_id, p.building_level) * mult
	return total


func collect_rent_cycle() -> Dictionary:
	var total_gold: int = 0
	var mult: int = 2 if euphoria_active > 0.0 else 1
	for p in plots:
		if p.state in [PlotNode.State.READY, PlotNode.State.LISTED_FOR_SALE, PlotNode.State.BUYER_OFFER] and not p.is_damaged and not p.building_id.is_empty():
			var r: int = BuildingCatalog.get_rent(p.building_id, p.building_level) * mult
			if r > 0:
				total_gold += r
				p.play_rent_fx(r)
	if total_gold > 0:
		gold += total_gold
		AudioManager.play_sfx("rent_premium" if euphoria_active > 0.0 else "rent")
	return {"gold": total_gold}


func _trigger_random_breakage() -> void:
	var candidates: Array[PlotNode] = []
	for p in plots:
		if p.state == PlotNode.State.READY and not p.is_damaged and not p.is_shielded:
			candidates.append(p)
	if candidates.is_empty():
		return
	var pick: PlotNode = candidates[randi() % candidates.size()]
	pick.set_damaged(true)
	AudioManager.play_sfx("breakage")


func _trigger_npc_for_sale() -> void:
	var candidates: Array[PlotNode] = []
	for p in plots:
		if p.state in [PlotNode.State.NPC_BUILDING, PlotNode.State.EMPTY_NONPLAYER]:
			candidates.append(p)
	if candidates.is_empty():
		return
	var pick: PlotNode = candidates[randi() % candidates.size()]
	pick.set_npc_for_sale(true)
	AudioManager.play_sfx("for_sale")


func _check_goals() -> void:
	var goals: Array = level_data.get("goals", [])
	var all_done: bool = true
	for i in range(goals.size()):
		var g: Dictionary = goals[i]
		var cur: int = _goal_progress(g)
		var tgt: int = int(g.get("target", 1))
		var done: bool = cur >= tgt
		if done and not completed_goals.has(i):
			completed_goals[i] = true
			AudioManager.play_sfx("goal")
		if not done:
			all_done = false

	for i in range(_goal_medals.size()):
		var m := _goal_medals[i] as TextureRect
		if m != null:
			m.visible = i < goals.size()
			var glow := m.get_node_or_null("Glow") as TextureRect
			if glow != null:
				glow.visible = completed_goals.has(i)

	if all_done and goals.size() > 0:
		_trigger_end(true)


func _goal_progress(g: Dictionary) -> int:
	var gtype := str(g.get("type", ""))
	match gtype:
		"own_building":
			var bid := str(g.get("building", ""))
			var cnt: int = 0
			for p in plots:
				if p.is_player_owned_building() and p.building_id == bid and p.state != PlotNode.State.BUILDING:
					cnt += 1
			return cnt
		"own_building_min_level":
			var bid := str(g.get("building", ""))
			var min_lv: int = int(g.get("min_level", 2))
			var cnt: int = 0
			for p in plots:
				if p.is_player_owned_building() and p.building_id == bid and p.building_level >= min_lv:
					cnt += 1
			return cnt
		"rent_income":
			return get_projected_rent()
		"gold":
			return gold
		"upgrade_count":
			return upgrade_count
		"repair_count":
			return repair_count
		"strengthen_count":
			return strengthen_count
		"workers":
			return total_workers
	return 0


func _refresh_goals_list() -> void:
	if _goals_list == null or not _goals_view.visible:
		return
	var goals: Array = level_data.get("goals", [])
	while _goals_list.get_child_count() > goals.size():
		var c := _goals_list.get_child(_goals_list.get_child_count() - 1)
		_goals_list.remove_child(c)
		c.queue_free()

	for i in range(goals.size()):
		var g: Dictionary = goals[i]
		var cur: int = _goal_progress(g)
		var tgt: int = int(g.get("target", 1))
		var done: bool = cur >= tgt
		var row: HBoxContainer
		if i < _goals_list.get_child_count():
			row = _goals_list.get_child(i) as HBoxContainer
		else:
			row = HBoxContainer.new()
			row.add_theme_constant_override("separation", 8)
			var cb := TextureRect.new()
			cb.name = "CB"
			cb.custom_minimum_size = Vector2(22, 22)
			cb.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
			cb.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
			row.add_child(cb)
			var lbl := Label.new()
			lbl.name = "Lbl"
			lbl.add_theme_font_size_override("font_size", 15)
			lbl.add_theme_color_override("font_outline_color", Color(0.15, 0.08, 0.02))
			lbl.add_theme_constant_override("outline_size", 3)
			row.add_child(lbl)
			_goals_list.add_child(row)

		var cb_node := row.get_node("CB") as TextureRect
		cb_node.texture = GameState.make_atlas("res://assets/images/game_ui/GoalCheckbox.png", 1 if done else 0, 0, 3, 1)
		var lbl_node := row.get_node("Lbl") as Label
		var disp_cur: int = mini(cur, tgt)
		lbl_node.text = "%s (%s/%s)" % [str(g["label"]), _fmt_num(disp_cur), _fmt_num(tgt)]
		lbl_node.add_theme_color_override("font_color", Color(0.65, 1.0, 0.65) if done else Color(1.0, 0.96, 0.84))


func _trigger_end(won: bool) -> void:
	is_game_over = true
	if _end_modal == null:
		return
	_end_modal.visible = true
	if won:
		AudioManager.play_sfx("win")
		var lim: float = maxf(1.0, float(level_data["time_limit"]))
		var ratio: float = 1.0 if GameState.relaxed_mode else time_left / lim
		var stars: int = 3 if ratio >= 0.35 else (2 if ratio >= 0.15 else 1)
		GameState.record_level_win(int(level_data["id"]), stars)
		_end_title.text = "你的完美表现足以获得一枚金牌！" if stars >= 3 else "这枚银牌颁给你！随时可再挑战金牌！"
		_end_detail.text = "评价：%s   金币：$%s" % ["★".repeat(stars), _fmt_num(gold)]
		_end_stamp.texture = GameState.make_atlas("res://assets/images/interface/LF_Stamps.png", 0, 0 if stars >= 3 else 1, 1, 3)
		_end_next_btn.visible = int(level_data["id"]) < LevelCatalog.get_level_count()
	else:
		AudioManager.play_sfx("lose")
		_end_title.text = "我们的时间不够了！"
		_end_detail.text = "重新来一次，我相信你一定能成功！"
		_end_stamp.texture = GameState.make_atlas("res://assets/images/interface/LF_Stamps.png", 0, 2, 1, 3)
		_end_next_btn.visible = false


func select_plot(plot: PlotNode) -> void:
	if selected_plot != null and is_instance_valid(selected_plot):
		selected_plot.set_selected(false)
	selected_plot = plot
	slot_submenu = "root"
	if selected_plot != null:
		selected_plot.set_selected(true)
		active_tab = "slot"
	else:
		active_tab = "goals"
	_rebuild_desk()
	_advance_tutorial_on_event("select_plot")


func _on_plot_tapped(plot: PlotNode) -> void:
	if is_paused or is_game_over:
		return
	AudioManager.play_sfx("slot_click")
	if selected_plot == plot and active_tab == "slot":
		select_plot(null)
	else:
		select_plot(plot)


func _on_tab_goals_pressed() -> void:
	_switch_tab("goals")


func _on_tab_spells_pressed() -> void:
	_switch_tab("spells")
	_advance_tutorial_on_event("tab_spells")


func _on_tab_materials_pressed() -> void:
	_switch_tab("materials")
	_advance_tutorial_on_event("tab_materials")


func _on_tab_blueprints_pressed() -> void:
	_switch_tab("blueprints")


func _switch_tab(tab_name: String) -> void:
	if is_paused or is_game_over:
		return
	AudioManager.play_sfx("tab")
	if selected_plot != null and is_instance_valid(selected_plot):
		selected_plot.set_selected(false)
		selected_plot = null
	active_tab = tab_name
	_spin_gears()
	_rebuild_desk()


func _spin_gears() -> void:
	for g in [_gear_a, _gear_b]:
		if g != null:
			var tw := create_tween()
			tw.tween_property(g, "rotation", g.rotation + PI * 0.75, 0.25)


func _rebuild_desk() -> void:
	for k in _tab_btns.keys():
		var btn: TextureButton = _tab_btns[k]
		if btn != null:
			var target_y: float = 541.0 if k == active_tab else 557.0
			var tw := create_tween()
			tw.tween_property(btn, "position:y", target_y, 0.14)

	var desk_map := {
		"goals": "res://assets/images/game_ui/TabMoneyGoals.png",
		"spells": "res://assets/images/game_ui/TabSpells.png",
		"materials": "res://assets/images/game_ui/TabMaterials.png",
		"blueprints": "res://assets/images/game_ui/TabBlueprints.png",
		"slot": "res://assets/images/game_ui/TabSlot.png",
	}
	if _desk_bg != null:
		_desk_bg.texture = load(str(desk_map.get(active_tab, desk_map["goals"]))) as Texture2D

	_goals_view.visible = active_tab == "goals"
	_action_view.visible = active_tab != "goals"

	var pbg_map := {"spells": 1, "materials": 2, "blueprints": 3, "slot": 4}
	var p_row: int = int(pbg_map.get(active_tab, 0))
	if _order_bar != null:
		_order_bar.texture_under = GameState.make_atlas("res://assets/images/game_ui/ProgressBar_BG.png", 0, p_row, 1, 5)
		_order_bar.texture_progress = GameState.make_atlas("res://assets/images/game_ui/ProgressBar.png", 0, p_row, 1, 5)

	_update_avatar()

	if _buttons_grid != null:
		for c in _buttons_grid.get_children():
			c.queue_free()

	match active_tab:
		"goals":
			_refresh_goals_list()
		"spells":
			_build_spells_tab()
		"materials":
			_build_materials_tab()
		"blueprints":
			_build_blueprints_tab()
		"slot":
			_build_slot_tab()


func _update_avatar() -> void:
	if _avatar_img == null or _avatar_name == null:
		return
	match active_tab:
		"goals":
			_avatar_img.texture = load("res://assets/images/avatars/AvatarMoney.png") as Texture2D
			_avatar_name.text = "关卡目标"
		"spells":
			_avatar_img.texture = load("res://assets/images/avatars/AvatarSpells.png") as Texture2D
			_avatar_name.text = "法术与招募"
		"materials":
			_avatar_img.texture = load("res://assets/images/avatars/AvatarMaterials.png") as Texture2D
			_avatar_name.text = "建筑材料"
		"blueprints":
			_avatar_img.texture = load("res://assets/images/avatars/AvatarBluprints.png") as Texture2D
			_avatar_name.text = "建设蓝图"
		"slot":
			if selected_plot != null and not selected_plot.building_id.is_empty():
				var def := BuildingCatalog.get_def(selected_plot.building_id)
				_avatar_img.texture = GameState.make_house_icon(int(def["icon_index"]), false)
				_avatar_name.text = str(def["name"])
			else:
				_avatar_img.texture = load("res://assets/images/avatars/EmptyAvatar.png") as Texture2D
				_avatar_name.text = "空地皮"


func _make_desk_btn(norm: String, over: String, down: String, dis: String, title: String, sub: String, enabled: bool, icon_tex: Texture2D, cb: Callable, w: int = 86, h: int = 128, locked: bool = false) -> TextureButton:
	var btn := TextureButton.new()
	btn.custom_minimum_size = Vector2(w, h)
	btn.texture_normal = load(norm) as Texture2D
	btn.texture_hover = load(over) as Texture2D
	btn.texture_pressed = load(down) as Texture2D
	btn.texture_disabled = load(dis) as Texture2D
	btn.ignore_texture_size = true
	btn.stretch_mode = TextureButton.STRETCH_SCALE
	btn.disabled = not enabled
	btn.pressed.connect(cb)

	if icon_tex != null:
		var ic := TextureRect.new()
		ic.texture = icon_tex
		ic.position = Vector2(10, 10)
		ic.size = Vector2(w - 20, h - 54)
		ic.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		ic.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		ic.mouse_filter = Control.MOUSE_FILTER_IGNORE
		btn.add_child(ic)

	if locked:
		var lk := TextureRect.new()
		lk.texture = load("res://assets/images/btns/Locked.png") as Texture2D
		lk.position = Vector2(w * 0.5 - 16, 16)
		lk.size = Vector2(32, 32)
		lk.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		lk.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		lk.mouse_filter = Control.MOUSE_FILTER_IGNORE
		btn.add_child(lk)

	var lbl := Label.new()
	lbl.position = Vector2(2, h - 46)
	lbl.size = Vector2(w - 4, 22)
	lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	lbl.text = title
	lbl.add_theme_font_size_override("font_size", 13)
	lbl.add_theme_color_override("font_color", Color(1.0, 0.96, 0.82) if enabled else Color(0.68, 0.65, 0.60))
	lbl.add_theme_color_override("font_outline_color", Color(0.15, 0.08, 0.02))
	lbl.add_theme_constant_override("outline_size", 3)
	lbl.mouse_filter = Control.MOUSE_FILTER_IGNORE
	btn.add_child(lbl)

	if not sub.is_empty():
		var slbl := Label.new()
		slbl.position = Vector2(2, h - 25)
		slbl.size = Vector2(w - 4, 20)
		slbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		slbl.text = sub
		slbl.add_theme_font_size_override("font_size", 11)
		slbl.add_theme_color_override("font_color", Color(1.0, 0.92, 0.45) if enabled else Color(0.62, 0.58, 0.54))
		slbl.add_theme_color_override("font_outline_color", Color(0.15, 0.08, 0.02))
		slbl.add_theme_constant_override("outline_size", 3)
		slbl.mouse_filter = Control.MOUSE_FILTER_IGNORE
		btn.add_child(slbl)

	return btn


func _build_spells_tab() -> void:
	_desk_title.text = "法术与招募"
	if not _active_order.is_empty():
		_desk_hint.text = str(_active_order.get("label", "正在处理订单..."))
	else:
		_desk_hint.text = "雇佣矮人为你施工，或使用强力魔法。"

	var hire_offers: Array[Dictionary] = MetaDB.get_hire_worker_offers()
	var spells: Array[Dictionary] = MetaDB.get_spell_configs()
	var spells_unlocked: bool = bool(level_data.get("enable_spells", false))

	var grid := GridContainer.new()
	grid.columns = 3
	grid.add_theme_constant_override("h_separation", 8)
	grid.add_theme_constant_override("v_separation", 6)
	_buttons_grid.add_child(grid)

	for i in range(mini(3, hire_offers.size())):
		var off: Dictionary = hire_offers[i]
		var cnt: int = int(off["count"])
		var cost: int = int(off["cost"])
		var can_buy: bool = gold >= cost and _active_order.is_empty()
		var icon := GameState.make_atlas("res://assets/images/btns/spells/Spells_colored.png" if can_buy else "res://assets/images/btns/spells/Spells_grey.png", 0, 0, 1, 4)
		var btn := _make_desk_btn(
			"res://assets/images/btns/spells/Spells1_3_normal.png",
			"res://assets/images/btns/spells/Spells1_3_over.png",
			"res://assets/images/btns/spells/Spells1_3_down.png",
			"res://assets/images/btns/spells/Spells1_3_disabled.png",
			str(off["label"]), "$%s" % _fmt_num(cost), can_buy, icon,
			func() -> void:
				if try_hire_worker(cnt, cost):
					_rebuild_desk()
		, 130, 64)
		grid.add_child(btn)

	for i in range(spells.size()):
		var sp: Dictionary = spells[i]
		var sid := str(sp["id"])
		var scost: int = int(sp["cost"])
		var cd_left: float = speed_cd if sid == "speed" else (force_sell_cd if sid == "force_sell" else euphoria_cd)
		var can_cast: bool = spells_unlocked and gold >= scost and cd_left <= 0.0
		var icon := GameState.make_atlas("res://assets/images/btns/spells/Spells_colored.png" if can_cast else "res://assets/images/btns/spells/Spells_grey.png", 0, i + 1, 1, 4)
		var sub_txt := "$%s" % _fmt_num(scost) if spells_unlocked else "未解锁"
		if cd_left > 0.0:
			sub_txt = "%ds" % int(ceil(cd_left))
		var btn := _make_desk_btn(
			"res://assets/images/btns/spells/Spells4_6_normal.png",
			"res://assets/images/btns/spells/Spells4_6_over.png",
			"res://assets/images/btns/spells/Spells4_6_down.png",
			"res://assets/images/btns/spells/Spells4_6_disabled.png",
			str(sp["name"]), sub_txt, can_cast, icon,
			func() -> void:
				var ok := false
				if sid == "speed": ok = try_cast_speed()
				elif sid == "force_sell": ok = try_cast_force_sell()
				else: ok = try_cast_euphoria()
				if ok:
					_rebuild_desk()
		, 130, 64, not spells_unlocked)
		grid.add_child(btn)


func _build_materials_tab() -> void:
	_desk_title.text = "建筑材料"
	if not _active_order.is_empty():
		_desk_hint.text = str(_active_order.get("label", "正在运送建筑材料..."))
	else:
		_desk_hint.text = "订购建造和修理房屋所需的材料。"

	var mat_offers: Array[Dictionary] = MetaDB.get_material_offers()
	var grid := GridContainer.new()
	grid.columns = 3
	grid.add_theme_constant_override("h_separation", 8)
	grid.add_theme_constant_override("v_separation", 6)
	_buttons_grid.add_child(grid)

	for i in range(mini(6, mat_offers.size())):
		var off: Dictionary = mat_offers[i]
		var amt: int = int(off["amount"])
		var cost: int = int(off["cost"])
		var can_buy: bool = gold >= cost and _active_order.is_empty()
		var icon := load("res://assets/images/btns/materials/Materials_colored.png" if can_buy else "res://assets/images/btns/materials/Materials_grey.png") as Texture2D
		var btn := _make_desk_btn(
			"res://assets/images/btns/materials/Materials_normal.png",
			"res://assets/images/btns/materials/Materials_over.png",
			"res://assets/images/btns/materials/Materials_down.png",
			"res://assets/images/btns/materials/Materials_disabled.png",
			"%d 材料" % amt, "$%s" % _fmt_num(cost), can_buy, icon,
			func() -> void:
				if try_buy_materials(amt, cost):
					_rebuild_desk()
		, 130, 64)
		grid.add_child(btn)


func _build_blueprints_tab() -> void:
	_desk_title.text = "建设蓝图"
	_desk_hint.text = "解锁新建筑蓝图以建造更高级房屋。"
	var avail: Array = level_data.get("available_blueprints", ["cottage"])
	for bp_raw in avail:
		var bid := str(bp_raw)
		var def := BuildingCatalog.get_def(bid)
		var owned: bool = bid in unlocked_blueprints
		var cost: int = int(def.get("blueprint_cost", 13000))
		var can_buy: bool = not owned and gold >= cost
		var icon := GameState.make_house_icon(int(def["icon_index"]), not owned and not can_buy)
		var btn := _make_desk_btn(
			"res://assets/images/btns/blueprints/Bluprints.png",
			"res://assets/images/btns/blueprints/Bluprints_over.png",
			"res://assets/images/btns/blueprints/Bluprints_down.png",
			"res://assets/images/btns/blueprints/Bluprints_disabled.png",
			str(def["name"]), "已拥有" if owned else "$%s" % _fmt_num(cost), can_buy, icon,
			func() -> void:
				if try_buy_blueprint(bid):
					_rebuild_desk()
		, 86, 128, false)
		_buttons_grid.add_child(btn)


func _build_slot_tab() -> void:
	if selected_plot == null or not is_instance_valid(selected_plot):
		_switch_tab("goals")
		return

	var p: PlotNode = selected_plot
	var free_w: int = maxi(0, total_workers - busy_workers)

	if p.is_busy():
		_desk_title.text = "施工进行中"
		_desk_hint.text = "矮人正在赶往或施工中，请稍候..."
		return

	if p.state == PlotNode.State.EMPTY_PLAYER:
		_desk_title.text = "空地皮"
		if slot_submenu == "root":
			_desk_hint.text = "选择要在此建造的建筑类型。"
			var res_icon := GameState.make_atlas("res://assets/images/btns/emptyslot/ESIcons.png", 0, 1, 1, 5)
			var fn_icon := GameState.make_atlas("res://assets/images/btns/emptyslot/ESIcons.png", 0, 2, 1, 5)
			var sell_icon := GameState.make_atlas("res://assets/images/btns/emptyslot/ESIcons.png", 0, 0, 1, 5)
			_buttons_grid.add_child(_make_desk_btn(
				"res://assets/images/btns/emptyslot/EmptySlot.png",
				"res://assets/images/btns/emptyslot/EmptySlot_over.png",
				"res://assets/images/btns/emptyslot/EmptySlot_down.png",
				"res://assets/images/btns/emptyslot/EmptySlot_disabled.png",
				"住宅", "建造房屋", true, res_icon,
				func() -> void:
					AudioManager.play_sfx("click")
					slot_submenu = "residential"
					_rebuild_desk()
					_advance_tutorial_on_event("open_residential")
			, 118, 124))
			_buttons_grid.add_child(_make_desk_btn(
				"res://assets/images/btns/emptyslot/EmptySlot.png",
				"res://assets/images/btns/emptyslot/EmptySlot_over.png",
				"res://assets/images/btns/emptyslot/EmptySlot_down.png",
				"res://assets/images/btns/emptyslot/EmptySlot_disabled.png",
				"功能建筑", "辅助设施", true, fn_icon,
				func() -> void:
					AudioManager.play_sfx("click")
					slot_submenu = "functional"
					_rebuild_desk()
			, 118, 124))
			_buttons_grid.add_child(_make_desk_btn(
				"res://assets/images/btns/emptyslot/EmptySlot.png",
				"res://assets/images/btns/emptyslot/EmptySlot_over.png",
				"res://assets/images/btns/emptyslot/EmptySlot_down.png",
				"res://assets/images/btns/emptyslot/EmptySlot_disabled.png",
				"出售地皮", "+$%s" % _fmt_num(int(BuildingCatalog.get_def("cottage")["empty_buy_price"])), true, sell_icon,
				func() -> void:
					gold += int(BuildingCatalog.get_def("cottage")["empty_buy_price"])
					p.state = PlotNode.State.EMPTY_NONPLAYER
					p.buy_cost = int(BuildingCatalog.get_def("cottage")["empty_buy_price"])
					p._refresh_visuals()
					AudioManager.play_sfx("sold")
					select_plot(null)
			, 118, 124))
		else:
			_desk_hint.text = "点击要建造的建筑（需要材料与空闲矮人）。"
			_buttons_grid.add_child(_make_desk_btn(
				"res://assets/images/btns/emptyslot/BuildingsSm.png",
				"res://assets/images/btns/emptyslot/BuildingsSm_over.png",
				"res://assets/images/btns/emptyslot/BuildingsSm_down.png",
				"res://assets/images/btns/emptyslot/BuildingsSm.png",
				"返回", "", true, null,
				func() -> void:
					slot_submenu = "root"
					_rebuild_desk()
			, 62, 124))
			for bid in BuildingCatalog.ORDER:
				var def := BuildingCatalog.get_def(bid)
				var bt: int = int(def["btype"])
				var is_res: bool = BuildingCatalog.is_residential(bt)
				if (slot_submenu == "residential" and not is_res) or (slot_submenu == "functional" and is_res):
					continue
				if not (bid in unlocked_blueprints):
					continue
				var mcost: int = int(def["materials_cost"])
				var wreq: int = int(def["workers"])
				var can_build: bool = materials >= mcost and free_w >= wreq
				var icon := GameState.make_house_icon(int(def["icon_index"]), not can_build)
				_buttons_grid.add_child(_make_desk_btn(
					"res://assets/images/btns/emptyslot/BuildingsLg.png",
					"res://assets/images/btns/emptyslot/BuildingsLg_over.png",
					"res://assets/images/btns/emptyslot/BuildingsLg_down.png",
					"res://assets/images/btns/emptyslot/BuildingsLg_disabled.png",
					str(def["name"]), "%d材 %d人" % [mcost, wreq], can_build, icon,
					func() -> void:
						if try_build_on_selected(bid):
							_rebuild_desk()
				, 96, 124))
		return

	if p.state in [PlotNode.State.EMPTY_NONPLAYER, PlotNode.State.FOR_SALE, PlotNode.State.NPC_BUILDING]:
		var bname := "待售空地" if p.building_id.is_empty() else str(BuildingCatalog.get_def(p.building_id)["name"])
		_desk_title.text = bname
		var can_buy: bool = (p.state in [PlotNode.State.EMPTY_NONPLAYER, PlotNode.State.FOR_SALE]) and gold >= p.buy_cost
		_desk_hint.text = "点击购买此产业 ($%s)" % _fmt_num(p.buy_cost) if p.state != PlotNode.State.NPC_BUILDING else "此产业暂未挂牌出售。"
		if p.state != PlotNode.State.NPC_BUILDING:
			_buttons_grid.add_child(_make_desk_btn(
				"res://assets/images/btns/Buy.png",
				"res://assets/images/btns/Buy_over.png",
				"res://assets/images/btns/Buy_down.png",
				"res://assets/images/btns/Buy_disabled.png",
				"购买", "$%s" % _fmt_num(p.buy_cost), can_buy, null,
				func() -> void:
					if try_buy_selected():
						_rebuild_desk()
			, 148, 118))
		return

	if p.state == PlotNode.State.LISTED_FOR_SALE:
		_desk_title.text = "挂牌出售中..."
		_desk_hint.text = "正在等待买家前来报价..."
		_buttons_grid.add_child(_make_desk_btn(
			"res://assets/images/btns/Reject.png",
			"res://assets/images/btns/Reject_over.png",
			"res://assets/images/btns/Reject_down.png",
			"res://assets/images/btns/Reject_disabled.png",
			"取消出售", "", true, null,
			func() -> void:
				p.cancel_sale()
				_rebuild_desk()
		, 130, 110))
		return

	if p.state == PlotNode.State.BUYER_OFFER:
		_desk_title.text = "收到买家报价!"
		_desk_hint.text = "买家愿出价 $%s 收购这栋房子。" % _fmt_num(p.buyer_offer_price)
		_buttons_grid.add_child(_make_desk_btn(
			"res://assets/images/btns/Accept.png",
			"res://assets/images/btns/Accept_over.png",
			"res://assets/images/btns/Accept_down.png",
			"res://assets/images/btns/Accept_disabled.png",
			"同意出售", "+$%s" % _fmt_num(p.buyer_offer_price), true, null,
			func() -> void:
				if try_accept_offer_selected():
					_rebuild_desk()
		, 136, 110))
		_buttons_grid.add_child(_make_desk_btn(
			"res://assets/images/btns/Reject.png",
			"res://assets/images/btns/Reject_over.png",
			"res://assets/images/btns/Reject_down.png",
			"res://assets/images/btns/Reject_disabled.png",
			"拒绝", "", true, null,
			func() -> void:
				p.cancel_sale()
				_rebuild_desk()
		, 120, 110))
		return

	# READY player building
	var bdef := BuildingCatalog.get_def(p.building_id)
	var cur_rent: int = BuildingCatalog.get_rent(p.building_id, p.building_level)
	_desk_title.text = "%s (Lv.%d)" % [str(bdef["name"]), p.building_level]
	if p.is_damaged:
		_desk_hint.text = "破旧的住宅不会带来租金，也无法出售！请尽快修理。"
	else:
		_desk_hint.text = "当前每轮租金：$%s" % _fmt_num(cur_rent)

	if p.is_damaged:
		var rmat: int = BuildingCatalog.get_repair_cost(p.building_id)
		var rw: int = int(bdef.get("repair_workers", 1))
		var can_rep: bool = materials >= rmat and free_w >= rw
		_buttons_grid.add_child(_make_desk_btn(
			"res://assets/images/btns/building/Building3.png",
			"res://assets/images/btns/building/Building3_over.png",
			"res://assets/images/btns/building/Building3_down.png",
			"res://assets/images/btns/building/Building3_disabled.png",
			"修理", "%d材 %d人" % [rmat, rw], can_rep, null,
			func() -> void:
				if try_repair_selected():
					_rebuild_desk()
		, 116, 118))
	else:
		var umat: int = BuildingCatalog.get_upgrade_cost(p.building_id, p.building_level)
		var uw: int = BuildingCatalog.get_upgrade_workers(p.building_id, p.building_level)
		var can_upg: bool = BuildingCatalog.is_residential(int(bdef["btype"])) and p.building_level < 4 and materials >= umat and free_w >= uw
		_buttons_grid.add_child(_make_desk_btn(
			"res://assets/images/btns/building/Building2.png",
			"res://assets/images/btns/building/Building2_over.png",
			"res://assets/images/btns/building/Building2_down.png",
			"res://assets/images/btns/building/Building2_disabled.png",
			"升级" if p.building_level < 4 else "已满级", "%d材 %d人" % [umat, uw] if p.building_level < 4 else "", can_upg, null,
			func() -> void:
				if try_upgrade_selected():
					_rebuild_desk()
		, 96, 118))
		var scost: int = int(bdef.get("strengthen_cost", STRENGTHEN_DEFAULT_GOLD))
		var can_str: bool = not p.is_shielded and gold >= scost and free_w >= 1
		_buttons_grid.add_child(_make_desk_btn(
			"res://assets/images/btns/building/Building6.png",
			"res://assets/images/btns/building/Building6_over.png",
			"res://assets/images/btns/building/Building6_down.png",
			"res://assets/images/btns/building/Building6_disabled.png",
			"加固" if not p.is_shielded else "已加固", "$%s" % _fmt_num(scost) if not p.is_shielded else "", can_str, null,
			func() -> void:
				if try_strengthen_selected():
					_rebuild_desk()
		, 96, 118))
		_buttons_grid.add_child(_make_desk_btn(
			"res://assets/images/btns/building/Building1.png",
			"res://assets/images/btns/building/Building1_over.png",
			"res://assets/images/btns/building/Building1_down.png",
			"res://assets/images/btns/building/Building1_disabled.png",
			"出售", "$%s" % _fmt_num(BuildingCatalog.get_sell_price(p.building_id, p.building_level)), true, null,
			func() -> void:
				if try_sell_selected():
					_rebuild_desk()
		, 96, 118))

	var dw: int = int(bdef.get("demolish_workers", 1))
	_buttons_grid.add_child(_make_desk_btn(
		"res://assets/images/btns/building/Building5.png",
		"res://assets/images/btns/building/Building5_over.png",
		"res://assets/images/btns/building/Building5_down.png",
		"res://assets/images/btns/building/Building5_disabled.png",
		"拆除", "%d人" % dw, free_w >= dw, null,
		func() -> void:
			if try_demolish_selected():
				_rebuild_desk()
	, 96, 118))


func try_build_on_selected(building_id: String) -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.EMPTY_PLAYER:
		return false
	var def := BuildingCatalog.get_def(building_id)
	var mcost: int = int(def["materials_cost"])
	var wreq: int = int(def["workers"])
	if materials < mcost or (total_workers - busy_workers) < wreq:
		AudioManager.play_sfx("blocked")
		return false
	materials -= mcost
	busy_workers += wreq
	selected_plot.start_build(building_id, float(def["build_time"]), wreq)
	_dispatch_workers(selected_plot, wreq)
	_advance_tutorial_on_event("start_build")
	return true


func try_upgrade_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY or selected_plot.is_damaged or selected_plot.building_level >= 4:
		return false
	var mcost: int = BuildingCatalog.get_upgrade_cost(selected_plot.building_id, selected_plot.building_level)
	var wreq: int = BuildingCatalog.get_upgrade_workers(selected_plot.building_id, selected_plot.building_level)
	if materials < mcost or (total_workers - busy_workers) < wreq:
		AudioManager.play_sfx("blocked")
		return false
	materials -= mcost
	busy_workers += wreq
	selected_plot.start_upgrade(5.0, wreq)
	_dispatch_workers(selected_plot, wreq)
	_advance_tutorial_on_event("start_upgrade")
	return true


func try_repair_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY or not selected_plot.is_damaged:
		return false
	var def := BuildingCatalog.get_def(selected_plot.building_id)
	var mcost: int = BuildingCatalog.get_repair_cost(selected_plot.building_id)
	var wreq: int = int(def.get("repair_workers", 1))
	if materials < mcost or (total_workers - busy_workers) < wreq:
		AudioManager.play_sfx("blocked")
		return false
	materials -= mcost
	busy_workers += wreq
	selected_plot.start_repair(4.0, wreq)
	_dispatch_workers(selected_plot, wreq)
	_advance_tutorial_on_event("start_repair")
	return true


func try_strengthen_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY or selected_plot.is_shielded:
		return false
	var def := BuildingCatalog.get_def(selected_plot.building_id)
	var scost: int = int(def.get("strengthen_cost", STRENGTHEN_DEFAULT_GOLD))
	if gold < scost or (total_workers - busy_workers) < 1:
		AudioManager.play_sfx("blocked")
		return false
	gold -= scost
	busy_workers += 1
	selected_plot.start_strengthen(3.5, 1)
	_dispatch_workers(selected_plot, 1)
	return true


func try_demolish_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY:
		return false
	var def := BuildingCatalog.get_def(selected_plot.building_id)
	var wreq: int = int(def.get("demolish_workers", 1))
	if (total_workers - busy_workers) < wreq:
		AudioManager.play_sfx("blocked")
		return false
	busy_workers += wreq
	selected_plot.start_demolish(4.0, wreq)
	_dispatch_workers(selected_plot, wreq)
	return true


func try_buy_selected() -> bool:
	if selected_plot == null or not (selected_plot.state in [PlotNode.State.EMPTY_NONPLAYER, PlotNode.State.FOR_SALE]):
		return false
	if gold < selected_plot.buy_cost:
		AudioManager.play_sfx("blocked")
		return false
	gold -= selected_plot.buy_cost
	selected_plot.complete_purchase()
	AudioManager.play_sfx("bought")
	return true


func try_sell_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY or selected_plot.is_damaged:
		return false
	var base_p: int = BuildingCatalog.get_sell_price(selected_plot.building_id, selected_plot.building_level)
	selected_plot.start_list_for_sale(base_p)
	AudioManager.play_sfx("for_sale_player")
	return true


func try_accept_offer_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.BUYER_OFFER:
		return false
	gold += selected_plot.buyer_offer_price
	selected_plot.complete_sell()
	AudioManager.play_sfx("sold")
	return true


func try_hire_worker(count: int, cost: int) -> bool:
	if gold < cost or not _active_order.is_empty():
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	var offers := MetaDB.get_hire_worker_offers()
	var dur: float = float(offers[0]["duration"]) if not offers.is_empty() else 7.0
	_active_order = {
		"kind": "workers",
		"amount": count,
		"elapsed": 0.0,
		"duration": dur,
		"label": "正在招募 %d 个矮人..." % count,
	}
	AudioManager.play_sfx("order_workers")
	_advance_tutorial_on_event("hire_worker")
	return true


func try_buy_materials(amount: int, cost: int) -> bool:
	if gold < cost or not _active_order.is_empty():
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	var offers := MetaDB.get_material_offers()
	var dur: float = float(offers[0]["duration"]) if not offers.is_empty() else 7.0
	_active_order = {
		"kind": "materials",
		"amount": amount,
		"elapsed": 0.0,
		"duration": dur,
		"label": "正在运送 %d 建筑材料..." % amount,
	}
	AudioManager.play_sfx("order_materials")
	_advance_tutorial_on_event("buy_materials")
	return true


func try_buy_blueprint(bid: String) -> bool:
	if bid in unlocked_blueprints:
		return false
	var def := BuildingCatalog.get_def(bid)
	var cost: int = int(def.get("blueprint_cost", 13000))
	if gold < cost:
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	unlocked_blueprints.append(bid)
	AudioManager.play_sfx("order_ready")
	return true


func try_cast_speed() -> bool:
	var cfgs := MetaDB.get_spell_configs()
	var cost: int = int(cfgs[0]["cost"]) if cfgs.size() > 0 else 40000
	var dur: float = float(cfgs[0]["duration"]) if cfgs.size() > 0 else 45.0
	var cd: float = float(cfgs[0]["cooldown"]) if cfgs.size() > 0 else 60.0
	if gold < cost or speed_cd > 0.0:
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	speed_active = dur
	speed_cd = cd
	AudioManager.play_sfx("spell_speed")
	return true


func try_cast_euphoria() -> bool:
	var cfgs := MetaDB.get_spell_configs()
	var cost: int = int(cfgs[2]["cost"]) if cfgs.size() > 2 else 52500
	var dur: float = float(cfgs[2]["duration"]) if cfgs.size() > 2 else 60.0
	var cd: float = float(cfgs[2]["cooldown"]) if cfgs.size() > 2 else 100.0
	if gold < cost or euphoria_cd > 0.0:
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	euphoria_active = dur
	euphoria_cd = cd
	AudioManager.play_sfx("spell_euphoria")
	return true


func try_cast_force_sell() -> bool:
	var cfgs := MetaDB.get_spell_configs()
	var cost: int = int(cfgs[1]["cost"]) if cfgs.size() > 1 else 65000
	var cd: float = float(cfgs[1]["cooldown"]) if cfgs.size() > 1 else 40.0
	if gold < cost or force_sell_cd > 0.0:
		AudioManager.play_sfx("blocked")
		return false
	for p in plots:
		if p.state in [PlotNode.State.NPC_BUILDING, PlotNode.State.EMPTY_NONPLAYER]:
			gold -= cost
			force_sell_cd = cd
			p.set_npc_for_sale(true)
			AudioManager.play_sfx("for_sale")
			return true
	AudioManager.play_sfx("blocked")
	return false


func _complete_active_order() -> void:
	var kind := str(_active_order.get("kind", ""))
	var amt: int = int(_active_order.get("amount", 0))
	_active_order.clear()
	if kind == "workers":
		var hub: Vector2 = level_data.get("hub_pos", Vector2(512, 300))
		for _i in range(amt):
			total_workers += 1
			var w := WorkerAgent.new()
			_world_layer.add_child(w)
			w.setup(road_graph, hub, Vector2.ZERO)
			workers.append(w)
		_advance_tutorial_on_event("workers_arrived")
	elif kind == "materials":
		materials += amt
		_advance_tutorial_on_event("materials_arrived")
	AudioManager.play_sfx("order_ready")
	_rebuild_desk()


func _dispatch_workers(plot: PlotNode, count: int) -> void:
	var assigned: int = 0
	for w in workers:
		if w.is_available():
			w.assign_plot(plot)
			assigned += 1
			if assigned >= count:
				break


func _on_plot_work_finished(plot: PlotNode, action: String, workers_used: int) -> void:
	busy_workers = maxi(0, busy_workers - workers_used)
	match action:
		"build":
			AudioManager.play_sfx("build_ready")
			_advance_tutorial_on_event("build_done")
		"upgrade":
			upgrade_count += 1
			AudioManager.play_sfx("upgrade_ready")
			_advance_tutorial_on_event("upgrade_done")
		"repair":
			repair_count += 1
			AudioManager.play_sfx("repair_ready")
			_advance_tutorial_on_event("repair_done")
		"strengthen":
			strengthen_count += 1
			AudioManager.play_sfx("charm")
		"demolish":
			AudioManager.play_sfx("destroy_ready")
	if selected_plot == plot:
		_rebuild_desk()


func _on_plot_buyer_arrived(_plot: PlotNode) -> void:
	AudioManager.play_sfx("customer")
	if selected_plot == _plot:
		_rebuild_desk()


func _update_tutorial_ui() -> void:
	if _intro_dialog == null or _tut_arrow == null:
		return
	if _tut_step <= 0:
		_intro_dialog.visible = false
		_tut_arrow.visible = false
		return
	_intro_dialog.visible = true
	_intro_speaker.text = "鲁迪"
	_intro_avatar.texture = load("res://assets/images/dialogs/0_Worker.png") as Texture2D
	_tut_arrow.visible = false
	match _tut_step:
		1:
			_intro_text.text = "你好！艾丽莎去找线索了，我来教你基本操作。先看看左下角的关卡目标吧。"
		2:
			_intro_text.text = "我们需要矮人和建筑材料。先点开「法术」一栏吧！"
			_tut_arrow.visible = true
			_tut_arrow.position = Vector2(144, 510)
		3:
			_intro_text.text = "太好了！点击招募「1个矮人」，等待他沿着道路走进小镇。"
			_tut_arrow.visible = true
			_tut_arrow.position = Vector2(420, 610)
		4:
			_intro_text.text = "接下来点开「建筑材料」一栏，订购 250 单位建筑材料！"
			_tut_arrow.visible = true
			_tut_arrow.position = Vector2(228, 510)
		5:
			_intro_text.text = "现在选中中间任意一块空地皮（插着红旗的砂土块）。"
			if plots.size() > 3:
				_tut_arrow.visible = true
				_tut_arrow.position = plots[3].center_pos + Vector2(0, -68)
		6:
			_intro_text.text = "点击「住宅」→「木屋」，矮人就会沿路赶去建造新房屋！"
			_tut_arrow.visible = true
			_tut_arrow.position = Vector2(420, 610)
		7:
			_intro_text.text = "左上角第2栋木屋破旧了！选中它并点击「修理」，再「升级」一栋木屋，达成全部目标即可过关！"
			if plots.size() > 1:
				_tut_arrow.visible = true
				_tut_arrow.position = plots[1].center_pos + Vector2(0, -90)
		_:
			_intro_dialog.visible = false
			_tut_arrow.visible = false


func _advance_tutorial_on_event(ev: String) -> void:
	if _tut_step <= 0:
		return
	match _tut_step:
		2:
			if ev == "tab_spells": _tut_step = 3
		3:
			if ev == "workers_arrived": _tut_step = 4
		4:
			if ev == "tab_materials": _tut_step = 4
			elif ev == "materials_arrived": _tut_step = 5
		5:
			if ev == "select_plot" and selected_plot != null and selected_plot.state == PlotNode.State.EMPTY_PLAYER:
				_tut_step = 6
		6:
			if ev == "start_build" or ev == "build_done": _tut_step = 7
		7:
			if ev == "upgrade_done": _tut_step = 0
	_update_tutorial_ui()


func _on_intro_next_pressed() -> void:
	AudioManager.play_sfx("click")
	if _tut_step == 1:
		_tut_step = 2
	else:
		_tut_step = 0
	_update_tutorial_ui()


func _on_intro_close_pressed() -> void:
	AudioManager.play_sfx("click")
	_tut_step = 0
	_update_tutorial_ui()


func _on_pause_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	is_paused = true
	if _pause_modal != null:
		_pause_modal.visible = true


func _on_resume_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	is_paused = false
	if _pause_modal != null:
		_pause_modal.visible = false


func _on_replay_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	_setup_level(int(level_data["id"]))


func _on_next_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	GameState.current_level_id = mini(LevelCatalog.get_level_count(), int(level_data["id"]) + 1)
	_setup_level(GameState.current_level_id)


func _on_map_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	get_tree().change_scene_to_file("res://scenes/level_select.tscn")
