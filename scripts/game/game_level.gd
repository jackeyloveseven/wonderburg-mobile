extends Control

const RENT_CYCLE_SECONDS := 12.0
const HIRE_WORKER_COST := 400
const HIRE_TWO_WORKERS_COST := 750
const BUY_MAT_SMALL_AMOUNT := 50
const BUY_MAT_SMALL_COST := 140
const BUY_MATERIALS_COST := 250
const BUY_MATERIALS_AMOUNT := 100
const BUY_MATERIALS_BIG_COST := 580
const BUY_MATERIALS_BIG_AMOUNT := 250

const SPEED_SPELL_COST := 300
const SPEED_SPELL_DURATION := 15.0
const SPEED_SPELL_COOLDOWN := 25.0

const EUPHORIA_SPELL_COST := 400
const EUPHORIA_SPELL_DURATION := 15.0
const EUPHORIA_SPELL_COOLDOWN := 30.0

const FORCE_SELL_SPELL_COST := 550
const FORCE_SELL_SPELL_COOLDOWN := 35.0
const STRENGTHEN_COST_GOLD := 200

var level_data: Dictionary = {}
var gold: int = 0
var materials: int = 0
var total_workers: int = 2
var busy_workers: int = 0
var unlocked_blueprints: Array[String] = []

var time_left: float = 180.0
var rent_timer: float = 0.0
var breakage_timer: float = 0.0

var speed_active: float = 0.0
var speed_cd: float = 0.0
var euphoria_active: float = 0.0
var euphoria_cd: float = 0.0
var force_sell_cd: float = 0.0

var upgrade_count: int = 0
var repair_count: int = 0
var completed_goals: Dictionary = {}
var is_game_over: bool = false
var is_paused: bool = false
var active_tab: String = "goals"

var plots: Array[PlotNode] = []
var selected_plot: PlotNode = null
var workers: Array[WorkerAgent] = []
var villagers: Array[VillagerAgent] = []
var road_graph: RoadGraph = RoadGraph.new()
var _active_order: Dictionary = {}
var _tut_t: float = 0.0

@onready var _stage: Control = $Stage
@onready var _left_orn: TextureRect = $LeftOrn
@onready var _right_orn: TextureRect = $RightOrn
@onready var _map_bg: Sprite2D = $Stage/MapStage/MapBG
@onready var _plots_layer: Node2D = $Stage/MapStage/PlotsLayer
@onready var _workers_layer: Node2D = $Stage/MapStage/WorkersLayer

@onready var _top_arrow: TextureRect = $Stage/TopUI/TimerArrow
@onready var _time_label: Label = $Stage/TopUI/TimeLabel
@onready var _gold_label: Label = $Stage/TopUI/GoldLabel
@onready var _mat_label: Label = $Stage/TopUI/MatLabel
@onready var _worker_label: Label = $Stage/TopUI/WorkerLabel
@onready var _level_banner: Label = $Stage/LevelBannerBox/LevelBanner

@onready var _desk_bg: TextureRect = $Stage/DeskBG
@onready var _avatar_img: TextureRect = $Stage/AvatarImg
@onready var _avatar_name: Label = $Stage/AvatarNameLabel
@onready var _rent_arrow: TextureRect = $Stage/RentClock/RentArrow
@onready var _rent_val_label: Label = $Stage/RentClock/RentValBox/RentValLabel
@onready var _tab_btns: Dictionary = {
	"goals": $Stage/TabBtnGoals,
	"materials": $Stage/TabBtnMaterials,
	"blueprints": $Stage/TabBtnBlueprints,
	"spells": $Stage/TabBtnSpells,
}
@onready var _desk_title: Label = $Stage/DeskInfoPanel/Margin/VBox/DeskTitle
@onready var _desk_hint: Label = $Stage/DeskInfoPanel/Margin/VBox/DeskHint
@onready var _order_bar: TextureProgressBar = $Stage/DeskInfoPanel/Margin/VBox/OrderBar
@onready var _desk_row: HBoxContainer = $Stage/DeskScroll/DeskRow
@onready var _gear_a: Sprite2D = $Stage/GearA
@onready var _gear_b: Sprite2D = $Stage/GearB
@onready var _tut_arrow: Node2D = $Stage/TutorialArrow
@onready var _goal_medals: Array = [
	$Stage/GoalMedals/M1,
	$Stage/GoalMedals/M2,
	$Stage/GoalMedals/M3,
]

@onready var _intro_dialog: PanelContainer = $Stage/IntroDialog
@onready var _intro_avatar: TextureRect = $Stage/IntroDialog/HBox/Avatar
@onready var _intro_speaker: Label = $Stage/IntroDialog/HBox/VBox/Speaker
@onready var _intro_text: Label = $Stage/IntroDialog/HBox/VBox/Text

@onready var _end_modal: Control = $Stage/EndModal
@onready var _end_stamp: TextureRect = $Stage/EndModal/Stamp
@onready var _end_title: Label = $Stage/EndModal/Title
@onready var _end_detail: Label = $Stage/EndModal/Detail
@onready var _end_next_btn: TextureButton = $Stage/EndModal/NextBtn
@onready var _pause_modal: Control = $Stage/PauseModal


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
	speed_active = 0.0
	speed_cd = 0.0
	euphoria_active = 0.0
	euphoria_cd = 0.0
	force_sell_cd = 0.0
	upgrade_count = 0
	repair_count = 0
	completed_goals.clear()
	is_game_over = false
	is_paused = false
	selected_plot = null
	active_tab = "goals"

	if _map_bg != null:
		_map_bg.texture = load(str(level_data["bg"]))

	for child in _plots_layer.get_children():
		child.queue_free()
	plots.clear()

	for child in _workers_layer.get_children():
		child.queue_free()
	workers.clear()
	villagers.clear()

	road_graph = RoadGraph.new()
	road_graph.setup(level_data.get("road_nodes", []), level_data.get("road_edges", []))

	var hub: Vector2 = level_data.get("hub_pos", Vector2(512, 320))
	for i in range(total_workers):
		var w := WorkerAgent.new()
		_workers_layer.add_child(w)
		w.setup(road_graph, hub, hub + Vector2(i * 18 - 9, 0))
		workers.append(w)

	var node_count: int = road_graph.nodes.size()
	if node_count > 0:
		for i in range(5):
			var v := VillagerAgent.new()
			_workers_layer.add_child(v)
			v.setup(road_graph, i, i % node_count)
			villagers.append(v)

	for i in range(4):
		var bf := AmbientButterfly.new()
		_workers_layer.add_child(bf)
		bf.setup(Rect2(60, 70, 900, 460))

	var plot_configs: Array = level_data["plots"]
	for i in range(plot_configs.size()):
		var p := PlotNode.new()
		_plots_layer.add_child(p)
		p.setup(i, plot_configs[i])
		p.plot_tapped.connect(_on_plot_tapped)
		p.work_finished.connect(_on_plot_work_finished)
		p.buyer_arrived.connect(_on_plot_buyer_arrived)
		plots.append(p)

	if _level_banner != null:
		_level_banner.text = str(level_data["name"])
	if _end_modal != null:
		_end_modal.visible = false
	if _pause_modal != null:
		_pause_modal.visible = false

	if _intro_dialog != null:
		var itext := str(level_data.get("intro_text", ""))
		_intro_dialog.visible = not itext.is_empty()
		if _intro_dialog.visible:
			_intro_avatar.texture = load(str(level_data.get("intro_avatar", "res://assets/images/dialogs/1_Witch.png")))
			_intro_speaker.text = str(level_data.get("intro_speaker", "艾丽莎"))
			_intro_text.text = itext

	AudioManager.play_bgm(str(level_data["music"]))
	_refresh_hud()
	_refresh_desk()


func dismiss_intro_dialog() -> void:
	if _intro_dialog != null:
		_intro_dialog.visible = false


func _process(delta: float) -> void:
	if is_game_over or is_paused:
		return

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

	var speed_mult := 2.0 if speed_active > 0.0 else 1.0

	for p in plots:
		p.tick(delta, speed_mult)

	for i in range(workers.size() - 1, -1, -1):
		var w := workers[i]
		if not is_instance_valid(w):
			workers.remove_at(i)
		else:
			w.tick(delta, speed_mult)

	for v in villagers:
		if is_instance_valid(v):
			v.tick(delta)

	if _order_bar != null:
		if not _active_order.is_empty():
			_active_order["elapsed"] = float(_active_order["elapsed"]) + delta
			var dur := maxf(0.1, float(_active_order["duration"]))
			var elapsed := float(_active_order["elapsed"])
			_order_bar.visible = true
			_order_bar.value = clampf(elapsed / dur, 0.0, 1.0)
			if elapsed >= dur:
				_complete_active_order()
		else:
			_order_bar.visible = false

	if _gear_a != null and _gear_b != null:
		if busy_workers > 0 or not _active_order.is_empty():
			_gear_a.rotation += delta * 2.4
			_gear_b.rotation -= delta * 3.0

	_update_tutorial_arrow(delta)

	rent_timer += delta
	if rent_timer >= RENT_CYCLE_SECONDS:
		rent_timer -= RENT_CYCLE_SECONDS
		collect_rent_cycle()

	var brk_interval := float(level_data.get("breakage_interval", 0.0))
	if brk_interval > 0.0:
		breakage_timer -= delta
		if breakage_timer <= 0.0:
			breakage_timer = brk_interval
			_trigger_random_breakage()

	if not GameState.relaxed_mode:
		time_left -= delta
		if time_left <= 0.0:
			time_left = 0.0
			_finish_level(false)
			return

	_refresh_hud()


func _has_workshop() -> bool:
	for p in plots:
		if p.state == PlotNode.State.READY and p.building_id == "workshop" and not p.is_damaged:
			return true
	return false


func _calc_expected_rent() -> int:
	var total := 0
	var mult := 2 if euphoria_active > 0.0 else 1
	for p in plots:
		if p.state == PlotNode.State.READY and not p.building_id.is_empty():
			var rent := BuildingCatalog.get_rent(p.building_id, p.building_level) * mult
			if p.is_shielded:
				rent = int(round(float(rent) * 1.15))
			if p.is_damaged:
				rent = int(round(float(rent) * 0.4))
			total += rent
	return total


func collect_rent_cycle() -> Dictionary:
	var total_gold_gain := 0
	var total_mat_gain := 0
	var mult := 2 if euphoria_active > 0.0 else 1

	for p in plots:
		if p.state == PlotNode.State.READY and not p.building_id.is_empty():
			var rent := BuildingCatalog.get_rent(p.building_id, p.building_level) * mult
			if p.is_shielded:
				rent = int(round(float(rent) * 1.15))
			if p.is_damaged:
				rent = int(round(float(rent) * 0.4))
			total_gold_gain += rent
			var def := BuildingCatalog.get_def(p.building_id)
			var bonus_mat := int(def.get("bonus_materials", 0))
			if bonus_mat > 0 and not p.is_damaged:
				total_mat_gain += bonus_mat
			if rent > 0:
				p.spawn_floating_text("+$%d" % rent, Color(1.0, 0.90, 0.25))
				p.play_rent_fx()
				p.play_door_anim()

	if total_gold_gain > 0:
		gold += total_gold_gain
		AudioManager.play_sfx("rent_premium" if mult > 1 else "rent")
	if total_mat_gain > 0:
		materials += total_mat_gain

	_refresh_hud()
	_check_goals()
	return {"gold": total_gold_gain, "materials": total_mat_gain}


func _trigger_random_breakage() -> void:
	var candidates: Array[PlotNode] = []
	for p in plots:
		if p.state == PlotNode.State.READY and not p.is_damaged and not p.is_shielded and not p.building_id.is_empty():
			candidates.append(p)
	if candidates.is_empty():
		return
	var target := candidates[randi() % candidates.size()]
	target.set_damaged(true)
	target.spawn_floating_text("需要修理!", Color(1.0, 0.4, 0.35))
	AudioManager.play_sfx("breakage")
	if selected_plot == target:
		_refresh_desk()


func _on_plot_tapped(plot: PlotNode) -> void:
	if is_game_over or is_paused:
		return
	dismiss_intro_dialog()
	AudioManager.play_sfx("slot")
	if selected_plot == plot:
		select_plot(null)
	else:
		select_plot(plot)


func select_plot(plot: PlotNode) -> void:
	for p in plots:
		p.set_selected(p == plot)
	selected_plot = plot
	if plot != null:
		active_tab = "slot"
	elif active_tab == "slot":
		active_tab = "goals"
	_refresh_desk()


func _switch_tab(tab_name: String) -> void:
	dismiss_intro_dialog()
	AudioManager.play_sfx("click")
	if tab_name != "slot" and selected_plot != null:
		for p in plots:
			p.set_selected(false)
		selected_plot = null
	active_tab = tab_name
	_refresh_desk()


func _free_workers() -> int:
	return max(0, total_workers - busy_workers)


func _spawn_worker_for_plot(plot: PlotNode, count: int) -> void:
	var assigned := 0
	for w in workers:
		if is_instance_valid(w) and w.is_available():
			w.assign_plot(plot)
			assigned += 1
			if assigned >= count:
				return
	var hub: Vector2 = level_data.get("hub_pos", Vector2(512, 320))
	while assigned < count:
		var w := WorkerAgent.new()
		_workers_layer.add_child(w)
		w.setup(road_graph, hub, hub)
		w.assign_plot(plot)
		workers.append(w)
		assigned += 1


func try_build_on_selected(b_id: String) -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.EMPTY_PLAYER:
		return false
	if not (b_id in unlocked_blueprints):
		return false
	var def := BuildingCatalog.get_def(b_id)
	if def.is_empty():
		return false
	var mat_cost := int(def["materials_cost"])
	var req_workers := int(def["workers"])
	if materials < mat_cost or _free_workers() < req_workers:
		AudioManager.play_sfx("blocked")
		return false

	materials -= mat_cost
	busy_workers += req_workers
	selected_plot.start_build(b_id, float(def["build_time"]), req_workers)
	_spawn_worker_for_plot(selected_plot, req_workers)
	AudioManager.play_sfx("build_start")
	_refresh_hud()
	_refresh_desk()
	return true


func try_upgrade_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY:
		return false
	if selected_plot.building_level >= 3 or selected_plot.is_damaged:
		AudioManager.play_sfx("blocked")
		return false
	var cost := BuildingCatalog.get_upgrade_cost(selected_plot.building_id, selected_plot.building_level)
	if materials < cost or _free_workers() < 1:
		AudioManager.play_sfx("blocked")
		return false

	materials -= cost
	busy_workers += 1
	selected_plot.start_upgrade(4.0, 1)
	_spawn_worker_for_plot(selected_plot, 1)
	AudioManager.play_sfx("upgrade_start")
	_refresh_hud()
	_refresh_desk()
	return true


func try_repair_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY or not selected_plot.is_damaged:
		return false
	var cost := BuildingCatalog.get_repair_cost(selected_plot.building_id)
	if materials < cost or _free_workers() < 1:
		AudioManager.play_sfx("blocked")
		return false

	materials -= cost
	busy_workers += 1
	selected_plot.start_repair(3.0, 1)
	_spawn_worker_for_plot(selected_plot, 1)
	AudioManager.play_sfx("repair_start")
	_refresh_hud()
	_refresh_desk()
	return true


func try_strengthen_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY:
		return false
	if selected_plot.is_damaged or selected_plot.is_shielded:
		AudioManager.play_sfx("blocked")
		return false
	if gold < STRENGTHEN_COST_GOLD or _free_workers() < 1:
		AudioManager.play_sfx("blocked")
		return false
	gold -= STRENGTHEN_COST_GOLD
	busy_workers += 1
	selected_plot.start_strengthen(3.5, 1)
	_spawn_worker_for_plot(selected_plot, 1)
	AudioManager.play_sfx("upgrade_start")
	_refresh_hud()
	_refresh_desk()
	return true


func try_buy_selected() -> bool:
	if selected_plot == null:
		return false
	if not (selected_plot.state in [PlotNode.State.EMPTY_NONPLAYER, PlotNode.State.FOR_SALE]):
		return false
	var cost := selected_plot.buy_cost
	if gold < cost:
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	selected_plot.complete_purchase()
	selected_plot.spawn_floating_text("已购入!", Color(0.5, 1.0, 0.55))
	AudioManager.play_sfx("bought")
	_refresh_hud()
	_refresh_desk()
	_check_goals()
	return true


func _on_plot_buyer_arrived(plot: PlotNode) -> void:
	plot.spawn_floating_text("买主出价 $%d!" % plot.buyer_offer_price, Color(0.55, 1.0, 0.55))
	AudioManager.play_sfx("customer_call")
	if selected_plot == plot:
		_refresh_desk()


func try_sell_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY or selected_plot.is_damaged:
		AudioManager.play_sfx("blocked")
		return false
	var price := BuildingCatalog.get_sell_price(selected_plot.building_id, selected_plot.building_level)
	selected_plot.start_list_for_sale(price)
	selected_plot.spawn_floating_text("挂牌待售", Color(1.0, 0.92, 0.4))
	AudioManager.play_sfx("for_sale_player")
	_refresh_desk()
	return true


func try_accept_offer_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.BUYER_OFFER:
		return false
	var price := selected_plot.buyer_offer_price
	gold += price
	selected_plot.complete_sell()
	selected_plot.spawn_floating_text("成交 +$%d" % price, Color(1.0, 0.9, 0.35))
	AudioManager.play_sfx("sold")
	_refresh_hud()
	_refresh_desk()
	_check_goals()
	return true


func try_reject_offer_selected() -> bool:
	if selected_plot == null:
		return false
	if not (selected_plot.state in [PlotNode.State.LISTED_FOR_SALE, PlotNode.State.BUYER_OFFER]):
		return false
	selected_plot.cancel_sale()
	selected_plot.spawn_floating_text("取消出售", Color(0.95, 0.85, 0.65))
	AudioManager.play_sfx("click")
	_refresh_desk()
	return true


func try_demolish_selected() -> bool:
	if selected_plot == null or selected_plot.state != PlotNode.State.READY:
		return false
	if _free_workers() < 1:
		AudioManager.play_sfx("blocked")
		return false
	busy_workers += 1
	selected_plot.start_demolish(2.5, 1)
	_spawn_worker_for_plot(selected_plot, 1)
	AudioManager.play_sfx("demolish_start")
	_refresh_hud()
	_refresh_desk()
	return true


func try_hire_worker(count: int = 1, cost: int = HIRE_WORKER_COST) -> bool:
	if not _active_order.is_empty():
		AudioManager.play_sfx("blocked")
		return false
	if gold < cost or total_workers + count > 6:
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	_active_order = {"kind": "worker", "count": count, "elapsed": 0.0, "duration": 2.0}
	AudioManager.play_sfx("order_workers")
	_refresh_hud()
	_refresh_desk()
	return true


func _effective_mat_cost(base_cost: int) -> int:
	return int(round(float(base_cost) * 0.8)) if _has_workshop() else base_cost


func try_buy_materials(amount: int = BUY_MATERIALS_AMOUNT, base_cost: int = BUY_MATERIALS_COST) -> bool:
	if not _active_order.is_empty():
		AudioManager.play_sfx("blocked")
		return false
	var cost := _effective_mat_cost(base_cost)
	if gold < cost:
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	_active_order = {"kind": "materials", "amount": amount, "elapsed": 0.0, "duration": 1.5}
	AudioManager.play_sfx("order_materials")
	_refresh_hud()
	_refresh_desk()
	return true


func _complete_active_order() -> void:
	var kind := str(_active_order.get("kind", ""))
	if kind == "worker":
		var count := int(_active_order.get("count", 1))
		total_workers += count
		var hub: Vector2 = level_data.get("hub_pos", Vector2(512, 320))
		var entry: Vector2 = road_graph.nodes[0] if not road_graph.nodes.is_empty() else hub
		for i in range(count):
			var w := WorkerAgent.new()
			_workers_layer.add_child(w)
			w.setup(road_graph, hub, entry + Vector2(i * 14, 0))
			workers.append(w)
	elif kind == "materials":
		var amount := int(_active_order.get("amount", 100))
		materials += amount
	_active_order.clear()
	AudioManager.play_sfx("order_ready")
	_refresh_hud()
	_refresh_desk()


func try_unlock_blueprint(b_id: String) -> bool:
	if b_id in unlocked_blueprints:
		return false
	var def := BuildingCatalog.get_def(b_id)
	if def.is_empty():
		return false
	var cost := int(def["blueprint_cost"])
	if gold < cost:
		AudioManager.play_sfx("blocked")
		return false
	gold -= cost
	unlocked_blueprints.append(b_id)
	AudioManager.play_sfx("order_blueprint")
	_refresh_hud()
	_refresh_desk()
	return true


func try_cast_speed() -> bool:
	if not bool(level_data.get("enable_spells", false)):
		return false
	if speed_cd > 0.0 or gold < SPEED_SPELL_COST:
		AudioManager.play_sfx("blocked")
		return false
	gold -= SPEED_SPELL_COST
	speed_active = SPEED_SPELL_DURATION
	speed_cd = SPEED_SPELL_COOLDOWN
	AudioManager.play_sfx("spell_speed")
	_refresh_hud()
	_refresh_desk()
	return true


func try_cast_euphoria() -> bool:
	if not bool(level_data.get("enable_spells", false)):
		return false
	if euphoria_cd > 0.0 or gold < EUPHORIA_SPELL_COST:
		AudioManager.play_sfx("blocked")
		return false
	gold -= EUPHORIA_SPELL_COST
	euphoria_active = EUPHORIA_SPELL_DURATION
	euphoria_cd = EUPHORIA_SPELL_COOLDOWN
	AudioManager.play_sfx("spell_euphoria")
	_refresh_hud()
	_refresh_desk()
	return true


func try_cast_force_sell() -> bool:
	if not bool(level_data.get("enable_spells", false)):
		return false
	if force_sell_cd > 0.0 or gold < FORCE_SELL_SPELL_COST:
		AudioManager.play_sfx("blocked")
		return false
	var candidates: Array[PlotNode] = []
	for p in plots:
		if p.state in [PlotNode.State.FOR_SALE, PlotNode.State.EMPTY_NONPLAYER] and p.buy_cost > 100:
			candidates.append(p)
	if candidates.is_empty():
		AudioManager.play_sfx("blocked")
		return false
	gold -= FORCE_SELL_SPELL_COST
	force_sell_cd = FORCE_SELL_SPELL_COOLDOWN
	var target := candidates[0]
	target.buy_cost = int(round(float(target.buy_cost) * 0.55))
	target.spawn_floating_text("半价甩卖!", Color(0.8, 0.55, 1.0))
	AudioManager.play_sfx("spell_euphoria")
	_refresh_hud()
	_refresh_desk()
	return true


func _on_plot_work_finished(plot: PlotNode, finished_action: String, workers_used: int) -> void:
	busy_workers = max(0, busy_workers - workers_used)
	match finished_action:
		"build":
			plot.spawn_floating_text("建造完成!", Color(0.55, 1.0, 0.55))
			AudioManager.play_sfx("build_ready")
		"upgrade":
			upgrade_count += 1
			plot.spawn_floating_text("升级至 %d 级!" % plot.building_level, Color(1.0, 0.88, 0.35))
			AudioManager.play_sfx("upgrade_ready")
		"repair":
			repair_count += 1
			plot.spawn_floating_text("修理完成!", Color(0.55, 0.95, 1.0))
			AudioManager.play_sfx("repair_ready")
		"strengthen":
			plot.spawn_floating_text("已加固! +15%", Color(1.0, 0.85, 0.35))
			AudioManager.play_sfx("upgrade_ready")
		"demolish":
			plot.spawn_floating_text("已拆除", Color(0.95, 0.75, 0.55))
			AudioManager.play_sfx("demolish_ready")

	_refresh_hud()
	_refresh_desk()
	_check_goals()


func get_goal_progress(goal: Dictionary) -> int:
	var gtype := str(goal["type"])
	match gtype:
		"gold":
			return gold
		"upgrade_count":
			return upgrade_count
		"repair_count":
			return repair_count
		"own_building":
			var target_b := str(goal["building"])
			var count := 0
			for p in plots:
				if p.state == PlotNode.State.READY and p.building_id == target_b:
					count += 1
			return count
		"own_building_min_level":
			var target_b2 := str(goal["building"])
			var min_lv := int(goal["min_level"])
			var count2 := 0
			for p in plots:
				if p.state == PlotNode.State.READY and p.building_id == target_b2 and p.building_level >= min_lv:
					count2 += 1
			return count2
		"own_any_min_level":
			var min_lv2 := int(goal["min_level"])
			var count3 := 0
			for p in plots:
				if p.state == PlotNode.State.READY and not p.building_id.is_empty() and p.building_level >= min_lv2:
					count3 += 1
			return count3
	return 0


func _check_goals() -> void:
	if is_game_over:
		return
	var goals: Array = level_data["goals"]
	var all_done := true
	for i in range(goals.size()):
		var g: Dictionary = goals[i]
		var cur := get_goal_progress(g)
		var target := int(g["target"])
		if cur >= target:
			if not completed_goals.has(i):
				completed_goals[i] = true
				AudioManager.play_sfx("goal")
		else:
			all_done = false

	if active_tab == "goals":
		_refresh_desk()
	for i in range(mini(_goal_medals.size(), goals.size())):
		var medal: TextureRect = _goal_medals[i]
		var done := completed_goals.has(i)
		medal.modulate = Color(1.0, 1.0, 1.0) if done else Color(0.55, 0.52, 0.48, 0.75)
		var glow := medal.get_node_or_null("Glow")
		if glow != null:
			glow.visible = done
	if all_done:
		_finish_level(true)


func _finish_level(won: bool) -> void:
	is_game_over = true
	if _end_modal == null:
		return
	_end_modal.visible = true
	if won:
		AudioManager.play_sfx("win")
		var stars := 3
		if not GameState.relaxed_mode:
			var limit := float(level_data["time_limit"])
			if time_left < limit * 0.25:
				stars = 2
		GameState.record_level_win(int(level_data["id"]), stars)
		_end_stamp.texture = GameState.make_atlas("res://assets/images/interface/LF_Stamps.png", 0, 0, 1, 3)
		_end_title.text = "你的完美表现足以获得一枚金牌！" if stars == 3 else "恭喜通关！"
		_end_detail.text = "评价：%s\n剩余金币：$%d  |  建筑材料：%d" % ["★".repeat(stars), gold, materials]
		_end_next_btn.visible = int(level_data["id"]) < LevelCatalog.get_level_count()
	else:
		AudioManager.play_sfx("lose")
		_end_stamp.texture = GameState.make_atlas("res://assets/images/interface/LF_Stamps.png", 0, 2, 1, 3)
		_end_title.text = "时间耗尽"
		_end_detail.text = "失败是成功之母，再来一次吧！"
		_end_next_btn.visible = false


func _refresh_hud() -> void:
	if _gold_label == null:
		return
	_gold_label.text = "%d" % gold
	_mat_label.text = "%d" % materials
	_worker_label.text = "%d/%d" % [_free_workers(), total_workers]
	if _rent_arrow != null:
		_rent_arrow.rotation = (rent_timer / RENT_CYCLE_SECONDS) * TAU
	if _rent_val_label != null:
		_rent_val_label.text = "$%d" % _calc_expected_rent()
	if GameState.relaxed_mode:
		_time_label.text = "休闲"
		if _top_arrow != null:
			_top_arrow.rotation = 0.0
	else:
		var secs := int(ceil(time_left))
		_time_label.text = "%02d:%02d" % [secs / 60, secs % 60]
		_time_label.add_theme_color_override("font_color", Color(1.0, 0.36, 0.30) if secs <= 30 else Color(1.0, 0.96, 0.85))
		var limit := maxf(1.0, float(level_data.get("time_limit", 180.0)))
		if _top_arrow != null:
			_top_arrow.rotation = (1.0 - time_left / limit) * TAU


func _refresh_desk() -> void:
	if _desk_row == null:
		return
	for child in _desk_row.get_children():
		child.queue_free()

	for k in _tab_btns.keys():
		var tb: TextureButton = _tab_btns[k]
		if tb != null:
			tb.position.y = 609.0 if k == active_tab else 603.0

	match active_tab:
		"goals":
			_desk_bg.texture = load("res://assets/images/game_ui/TabMoneyGoals.png")
			_avatar_img.texture = load("res://assets/images/avatars/AvatarMoney.png")
			_avatar_name.text = "关卡目标"
			_desk_title.text = "目标:"
			_desk_hint.text = "现行租金：$%d / 轮%s" % [_calc_expected_rent(), "（工厂8折已生效）" if _has_workshop() else ""]
			_populate_goals_on_ledger()
		"materials":
			_desk_bg.texture = load("res://assets/images/game_ui/TabMaterials.png")
			_avatar_img.texture = load("res://assets/images/avatars/AvatarMaterials.png")
			_avatar_name.text = "建筑材料"
			_desk_title.text = "建筑材料:"
			_desk_hint.text = "单次购入量越大越合算！（已有工厂：8折优惠）" if _has_workshop() else "建筑材料是建造、修理或升级所必须的，单次购入越大越合算！"
			var c_small := _effective_mat_cost(BUY_MAT_SMALL_COST)
			var c_mid := _effective_mat_cost(BUY_MATERIALS_COST)
			var c_big := _effective_mat_cost(BUY_MATERIALS_BIG_COST)
			_add_glossy_btn(
				"res://assets/images/btns/materials/Materials_normal.png",
				"res://assets/images/btns/materials/Materials_over.png",
				"res://assets/images/btns/materials/Materials_down.png",
				"res://assets/images/btns/materials/Materials_disabled.png",
				load("res://assets/images/btns/materials/Materials_colored.png"),
				"+%d材料\n$%d" % [BUY_MAT_SMALL_AMOUNT, c_small],
				gold >= c_small,
				func() -> void: try_buy_materials(BUY_MAT_SMALL_AMOUNT, BUY_MAT_SMALL_COST)
			)
			_add_glossy_btn(
				"res://assets/images/btns/materials/Materials_normal.png",
				"res://assets/images/btns/materials/Materials_over.png",
				"res://assets/images/btns/materials/Materials_down.png",
				"res://assets/images/btns/materials/Materials_disabled.png",
				load("res://assets/images/btns/materials/Materials_colored.png"),
				"+%d材料\n$%d" % [BUY_MATERIALS_AMOUNT, c_mid],
				gold >= c_mid,
				func() -> void: try_buy_materials(BUY_MATERIALS_AMOUNT, BUY_MATERIALS_COST)
			)
			_add_glossy_btn(
				"res://assets/images/btns/materials/Materials_normal.png",
				"res://assets/images/btns/materials/Materials_over.png",
				"res://assets/images/btns/materials/Materials_down.png",
				"res://assets/images/btns/materials/Materials_disabled.png",
				load("res://assets/images/btns/materials/Materials_colored.png"),
				"+%d材料\n$%d" % [BUY_MATERIALS_BIG_AMOUNT, c_big],
				gold >= c_big,
				func() -> void: try_buy_materials(BUY_MATERIALS_BIG_AMOUNT, BUY_MATERIALS_BIG_COST)
			)
		"blueprints":
			_desk_bg.texture = load("res://assets/images/game_ui/TabBlueprints.png")
			_avatar_img.texture = load("res://assets/images/avatars/AvatarBluprints.png")
			_avatar_name.text = "建设蓝图"
			_desk_title.text = "建设蓝图:"
			_desk_hint.text = "解锁住宅建筑或功能建筑蓝图"
			for b_id_raw in level_data.get("available_blueprints", []):
				var b_id := str(b_id_raw)
				var def := BuildingCatalog.get_def(b_id)
				var is_unlocked := b_id in unlocked_blueprints
				var cost := int(def["blueprint_cost"])
				var icon_tex := GameState.make_house_icon(int(def["icon_index"]), not is_unlocked)
				var sub := "已解锁" if is_unlocked else "$%d" % cost
				_add_glossy_btn(
					"res://assets/images/btns/blueprints/Bluprints.png",
					"res://assets/images/btns/blueprints/Bluprints_over.png",
					"res://assets/images/btns/blueprints/Bluprints_down.png",
					"res://assets/images/btns/blueprints/Bluprints_disabled.png",
					icon_tex,
					"%s\n%s" % [str(def["name"]), sub],
					not is_unlocked and gold >= cost,
					func() -> void: try_unlock_blueprint(b_id)
				)
		"spells":
			_desk_bg.texture = load("res://assets/images/game_ui/TabSpells.png")
			_avatar_img.texture = load("res://assets/images/avatars/AvatarSpells.png")
			_avatar_name.text = "法术与矮人"
			_desk_title.text = "法术与矮人:"
			var spells_open := bool(level_data.get("enable_spells", false))
			_desk_hint.text = "招募矮人或施放魔法（巧取豪夺/圣洁之光/加速）" if spells_open else "可在此招募矮人（法术第 3 关开放）"
			_add_glossy_btn(
				"res://assets/images/btns/spells/Spells1_3_normal.png",
				"res://assets/images/btns/spells/Spells1_3_over.png",
				"res://assets/images/btns/spells/Spells1_3_down.png",
				"res://assets/images/btns/spells/Spells1_3_disabled.png",
				load("res://assets/images/game_ui/IconWorker.png"),
				"1个矮人\n$%d" % HIRE_WORKER_COST,
				total_workers + 1 <= 6 and gold >= HIRE_WORKER_COST,
				func() -> void: try_hire_worker(1, HIRE_WORKER_COST)
			)
			_add_glossy_btn(
				"res://assets/images/btns/spells/Spells1_3_normal.png",
				"res://assets/images/btns/spells/Spells1_3_over.png",
				"res://assets/images/btns/spells/Spells1_3_down.png",
				"res://assets/images/btns/spells/Spells1_3_disabled.png",
				load("res://assets/images/game_ui/IconWorker.png"),
				"2个矮人\n$%d" % HIRE_TWO_WORKERS_COST,
				total_workers + 2 <= 6 and gold >= HIRE_TWO_WORKERS_COST,
				func() -> void: try_hire_worker(2, HIRE_TWO_WORKERS_COST)
			)
			if spells_open:
				var s_txt := "加速魔法\n$300" if speed_cd <= 0.0 else "冷却 %ds" % int(ceil(speed_cd))
				_add_glossy_btn(
					"res://assets/images/btns/spells/Spells1_3_normal.png",
					"res://assets/images/btns/spells/Spells1_3_over.png",
					"res://assets/images/btns/spells/Spells1_3_down.png",
					"res://assets/images/btns/spells/Spells1_3_disabled.png",
					load("res://assets/images/game_ui/SpellSpeed.png"),
					s_txt,
					speed_cd <= 0.0 and gold >= SPEED_SPELL_COST,
					try_cast_speed
				)
				var e_txt := "圣洁之光\n$400" if euphoria_cd <= 0.0 else "冷却 %ds" % int(ceil(euphoria_cd))
				_add_glossy_btn(
					"res://assets/images/btns/spells/Spells1_3_normal.png",
					"res://assets/images/btns/spells/Spells1_3_over.png",
					"res://assets/images/btns/spells/Spells1_3_down.png",
					"res://assets/images/btns/spells/Spells1_3_disabled.png",
					load("res://assets/images/game_ui/SpellEuphoria.png"),
					e_txt,
					euphoria_cd <= 0.0 and gold >= EUPHORIA_SPELL_COST,
					try_cast_euphoria
				)
				var f_txt := "巧取豪夺\n$550" if force_sell_cd <= 0.0 else "冷却 %ds" % int(ceil(force_sell_cd))
				_add_glossy_btn(
					"res://assets/images/btns/spells/Spells1_3_normal.png",
					"res://assets/images/btns/spells/Spells1_3_over.png",
					"res://assets/images/btns/spells/Spells1_3_down.png",
					"res://assets/images/btns/spells/Spells1_3_disabled.png",
					GameState.make_atlas("res://assets/images/btns/spells/Spells_colored.png", 0, 1, 1, 2),
					f_txt,
					force_sell_cd <= 0.0 and gold >= FORCE_SELL_SPELL_COST,
					try_cast_force_sell
				)
		"slot":
			_desk_bg.texture = load("res://assets/images/game_ui/TabSlot.png")
			_populate_slot_actions()


func _populate_goals_on_ledger() -> void:
	var card := PanelContainer.new()
	card.custom_minimum_size = Vector2(384, 124)
	var style := StyleBoxFlat.new()
	style.bg_color = Color(0.96, 0.90, 0.72, 0.94)
	style.border_color = Color(0.55, 0.36, 0.14, 0.95)
	style.set_border_width_all(2)
	style.set_corner_radius_all(10)
	style.content_margin_left = 12
	style.content_margin_right = 12
	style.content_margin_top = 8
	style.content_margin_bottom = 8
	card.add_theme_stylebox_override("panel", style)

	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation", 6)
	card.add_child(col)
	for g in level_data["goals"]:
		var cur := get_goal_progress(g)
		var target := int(g["target"])
		var done := cur >= target
		var row := HBoxContainer.new()
		row.add_theme_constant_override("separation", 8)
		var chk := TextureRect.new()
		chk.custom_minimum_size = Vector2(22, 22)
		chk.texture = GameState.make_atlas("res://assets/images/game_ui/GoalCheckbox.png", 1 if done else 0, 0, 3, 1)
		chk.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		chk.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		row.add_child(chk)
		var lbl := Label.new()
		lbl.text = "%s  (%d / %d)" % [str(g["label"]), min(cur, target), target]
		lbl.add_theme_font_size_override("font_size", 15)
		lbl.add_theme_color_override("font_color", Color(0.12, 0.45, 0.10) if done else Color(0.24, 0.12, 0.03))
		row.add_child(lbl)
		col.add_child(row)
	_desk_row.add_child(card)


func _populate_slot_actions() -> void:
	if selected_plot == null:
		return
	match selected_plot.state:
		PlotNode.State.EMPTY_PLAYER:
			_avatar_img.texture = load("res://assets/images/avatars/EmptyAvatar.png")
			_avatar_name.text = "空地皮"
			_desk_title.text = "造一间住宅 / 建筑"
			_desk_hint.text = "点击选择建造"
			for b_id in unlocked_blueprints:
				var def := BuildingCatalog.get_def(b_id)
				var mat_cost := int(def["materials_cost"])
				var req_w := int(def["workers"])
				var can_build := materials >= mat_cost and _free_workers() >= req_w
				var icon_tex := GameState.make_house_icon(int(def["icon_index"]), not can_build)
				_add_glossy_btn(
					"res://assets/images/btns/emptyslot/EmptySlot.png",
					"res://assets/images/btns/emptyslot/EmptySlot_over.png",
					"res://assets/images/btns/emptyslot/EmptySlot_down.png",
					"res://assets/images/btns/emptyslot/EmptySlot_disabled.png",
					icon_tex,
					"%s\n%d材 %d矮人" % [str(def["name"]), mat_cost, req_w],
					can_build,
					func() -> void: try_build_on_selected(b_id)
				)
		PlotNode.State.EMPTY_NONPLAYER:
			_avatar_img.texture = load("res://assets/images/avatars/EmptyAvatar.png")
			_avatar_name.text = "待售地皮"
			_desk_title.text = "待售空地皮"
			_desk_hint.text = "价格：$%d（点击购买）" % selected_plot.buy_cost
			_add_glossy_btn(
				"res://assets/images/btns/Buy.png",
				"res://assets/images/btns/Buy_over.png",
				"res://assets/images/btns/Buy_down.png",
				"res://assets/images/btns/Buy_disabled.png",
				null,
				"购买地皮\n$%d" % selected_plot.buy_cost,
				gold >= selected_plot.buy_cost,
				try_buy_selected
			)
		PlotNode.State.FOR_SALE:
			var def := BuildingCatalog.get_def(selected_plot.building_id)
			_avatar_img.texture = GameState.make_house_icon(int(def.get("icon_index", 0)), false)
			_avatar_name.text = "%s (待售)" % str(def.get("name", "住宅"))
			_desk_title.text = "%s待售" % str(def.get("name", "住宅"))
			_desk_hint.text = "市值：$%d（购入即可收租）" % selected_plot.buy_cost
			_add_glossy_btn(
				"res://assets/images/btns/Buy.png",
				"res://assets/images/btns/Buy_over.png",
				"res://assets/images/btns/Buy_down.png",
				"res://assets/images/btns/Buy_disabled.png",
				null,
				"购买\n$%d" % selected_plot.buy_cost,
				gold >= selected_plot.buy_cost,
				try_buy_selected
			)
		PlotNode.State.READY:
			var def := BuildingCatalog.get_def(selected_plot.building_id)
			var rent := BuildingCatalog.get_rent(selected_plot.building_id, selected_plot.building_level)
			if selected_plot.is_shielded:
				rent = int(round(float(rent) * 1.15))
			_avatar_img.texture = GameState.make_house_icon(int(def.get("icon_index", 0)), false)
			_avatar_name.text = "%s %d级" % [str(def["name"]), selected_plot.building_level]
			_desk_title.text = "选择建筑行为"
			_desk_hint.text = "现行租金：$%d%s" % [rent, "（需修理!）" if selected_plot.is_damaged else ("（已加固）" if selected_plot.is_shielded else "")]
			if selected_plot.building_level < 3:
				var up_cost := BuildingCatalog.get_upgrade_cost(selected_plot.building_id, selected_plot.building_level)
				_add_glossy_btn(
					"res://assets/images/btns/building/Building2.png",
					"res://assets/images/btns/building/Building2_over.png",
					"res://assets/images/btns/building/Building2_down.png",
					"res://assets/images/btns/building/Building2_disabled.png",
					null,
					"升级\n%d材料" % up_cost,
					not selected_plot.is_damaged and materials >= up_cost and _free_workers() >= 1,
					try_upgrade_selected
				)
			if selected_plot.is_damaged:
				var rep_cost := BuildingCatalog.get_repair_cost(selected_plot.building_id)
				_add_glossy_btn(
					"res://assets/images/btns/building/Building3.png",
					"res://assets/images/btns/building/Building3_over.png",
					"res://assets/images/btns/building/Building3_down.png",
					"res://assets/images/btns/building/Building3_disabled.png",
					null,
					"修理\n%d材料" % rep_cost,
					materials >= rep_cost and _free_workers() >= 1,
					try_repair_selected
				)
			elif not selected_plot.is_shielded:
				_add_glossy_btn(
					"res://assets/images/btns/building/Building6.png",
					"res://assets/images/btns/building/Building6_over.png",
					"res://assets/images/btns/building/Building6_down.png",
					"res://assets/images/btns/building/Building6_disabled.png",
					null,
					"加固\n$%d" % STRENGTHEN_COST_GOLD,
					gold >= STRENGTHEN_COST_GOLD and _free_workers() >= 1,
					try_strengthen_selected
				)
			var sell_p := BuildingCatalog.get_sell_price(selected_plot.building_id, selected_plot.building_level)
			_add_glossy_btn(
				"res://assets/images/btns/building/Building1.png",
				"res://assets/images/btns/building/Building1_over.png",
				"res://assets/images/btns/building/Building1_down.png",
				"res://assets/images/btns/building/Building1_disabled.png",
				null,
				"出售\n+$%d" % sell_p,
				not selected_plot.is_damaged,
				try_sell_selected
			)
			_add_glossy_btn(
				"res://assets/images/btns/building/Building5.png",
				"res://assets/images/btns/building/Building5_over.png",
				"res://assets/images/btns/building/Building5_down.png",
				"res://assets/images/btns/building/Building5_disabled.png",
				null,
				"拆除\n1矮人",
				_free_workers() >= 1,
				try_demolish_selected
			)
		PlotNode.State.LISTED_FOR_SALE:
			var def := BuildingCatalog.get_def(selected_plot.building_id)
			_avatar_img.texture = GameState.make_house_icon(int(def.get("icon_index", 0)), false)
			_avatar_name.text = "%s (待售)" % str(def["name"])
			_desk_title.text = "正在招揽买主..."
			_desk_hint.text = "买主即将前来出价，也可取消出售"
			_add_glossy_btn(
				"res://assets/images/btns/Reject.png",
				"res://assets/images/btns/Reject_over.png",
				"res://assets/images/btns/Reject_down.png",
				"res://assets/images/btns/Reject_disabled.png",
				null,
				"取消出售",
				true,
				try_reject_offer_selected
			)
		PlotNode.State.BUYER_OFFER:
			var def := BuildingCatalog.get_def(selected_plot.building_id)
			_avatar_img.texture = GameState.make_house_icon(int(def.get("icon_index", 0)), false)
			_avatar_name.text = "%s (出价)" % str(def["name"])
			_desk_title.text = "确定交易?"
			_desk_hint.text = "买主出价：$%d" % selected_plot.buyer_offer_price
			_add_glossy_btn(
				"res://assets/images/btns/Accept.png",
				"res://assets/images/btns/Accept_over.png",
				"res://assets/images/btns/Accept_down.png",
				"res://assets/images/btns/Accept_disabled.png",
				null,
				"成交\n+$%d" % selected_plot.buyer_offer_price,
				true,
				try_accept_offer_selected
			)
			_add_glossy_btn(
				"res://assets/images/btns/Reject.png",
				"res://assets/images/btns/Reject_over.png",
				"res://assets/images/btns/Reject_down.png",
				"res://assets/images/btns/Reject_disabled.png",
				null,
				"拒绝",
				true,
				try_reject_offer_selected
			)
		_:
			var def := BuildingCatalog.get_def(selected_plot.building_id)
			if not def.is_empty():
				_avatar_img.texture = GameState.make_house_icon(int(def.get("icon_index", 0)), false)
			_avatar_name.text = "施工中"
			_desk_title.text = "正在建造..."
			_desk_hint.text = "矮人已经出发，请稍待片刻"


func _add_glossy_btn(n_path: String, h_path: String, d_path: String, dis_path: String, overlay_tex: Texture2D, caption: String, enabled: bool, callback: Callable) -> void:
	var box := VBoxContainer.new()
	box.custom_minimum_size = Vector2(74, 120)
	box.alignment = BoxContainer.ALIGNMENT_CENTER
	box.add_theme_constant_override("separation", 4)

	var btn := TextureButton.new()
	btn.custom_minimum_size = Vector2(58, 58)
	btn.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	btn.ignore_texture_size = true
	btn.stretch_mode = TextureButton.STRETCH_KEEP_ASPECT_CENTERED
	btn.texture_normal = load(n_path)
	btn.texture_hover = load(h_path)
	btn.texture_pressed = load(d_path)
	btn.texture_disabled = load(dis_path)
	btn.disabled = not enabled
	btn.pressed.connect(callback)

	if overlay_tex != null:
		var icon := TextureRect.new()
		icon.layout_mode = 1
		icon.anchors_preset = Control.PRESET_FULL_RECT
		icon.offset_left = 7
		icon.offset_top = 7
		icon.offset_right = -7
		icon.offset_bottom = -7
		icon.texture = overlay_tex
		icon.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		icon.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		icon.mouse_filter = Control.MOUSE_FILTER_IGNORE
		btn.add_child(icon)

	box.add_child(btn)

	var pill := PanelContainer.new()
	var pstyle := StyleBoxFlat.new()
	pstyle.bg_color = Color(0.14, 0.09, 0.04, 0.86)
	pstyle.border_color = Color(0.75, 0.58, 0.28, 0.85)
	pstyle.set_border_width_all(1)
	pstyle.set_corner_radius_all(6)
	pstyle.content_margin_left = 4
	pstyle.content_margin_right = 4
	pstyle.content_margin_top = 2
	pstyle.content_margin_bottom = 2
	pill.add_theme_stylebox_override("panel", pstyle)

	var lbl := Label.new()
	lbl.text = caption
	lbl.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	lbl.add_theme_font_size_override("font_size", 11)
	lbl.add_theme_color_override("font_color", Color(1.0, 0.96, 0.84))
	pill.add_child(lbl)
	box.add_child(pill)

	_desk_row.add_child(box)


func _on_tab_goals_pressed() -> void:
	_switch_tab("goals")


func _on_tab_materials_pressed() -> void:
	_switch_tab("materials")


func _on_tab_blueprints_pressed() -> void:
	_switch_tab("blueprints")


func _on_tab_spells_pressed() -> void:
	_switch_tab("spells")


func _on_intro_close_pressed() -> void:
	AudioManager.play_sfx("click")
	dismiss_intro_dialog()


func _on_pause_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	is_paused = not is_paused
	_pause_modal.visible = is_paused


func _on_resume_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	is_paused = false
	_pause_modal.visible = false


func _on_replay_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	_setup_level(int(level_data["id"]))


func _on_next_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	var next_id: int = mini(LevelCatalog.get_level_count(), int(level_data["id"]) + 1)
	GameState.current_level_id = next_id
	_setup_level(next_id)


func _on_map_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	get_tree().change_scene_to_file("res://scenes/level_select.tscn")


func _update_tutorial_arrow(delta: float) -> void:
	if _tut_arrow == null:
		return
	if int(level_data.get("id", 0)) != 1 or (_intro_dialog != null and _intro_dialog.visible):
		_tut_arrow.visible = false
		return

	var cottages := 0
	for p in plots:
		if p.state == PlotNode.State.READY and p.building_id == "cottage":
			cottages += 1

	var target_pos := Vector2(-999, -999)
	if total_workers < 2 and _active_order.is_empty():
		if active_tab != "spells":
			target_pos = Vector2(410, 588)
		else:
			target_pos = Vector2(495, 620)
	elif cottages < 2 and plots.size() > 1 and plots[1].state == PlotNode.State.EMPTY_PLAYER:
		if selected_plot != plots[1]:
			target_pos = plots[1].position + Vector2(0, -48)
		else:
			target_pos = Vector2(495, 620)
	elif upgrade_count == 0 and plots.size() > 0 and plots[0].state == PlotNode.State.READY and plots[0].building_level == 1:
		if selected_plot != plots[0]:
			target_pos = plots[0].position + Vector2(0, -56)
		else:
			target_pos = Vector2(495, 620)

	if target_pos.x < 0.0:
		_tut_arrow.visible = false
		return
	_tut_arrow.visible = true
	_tut_t += delta * 5.0
	_tut_arrow.position = target_pos + Vector2(0, sin(_tut_t) * 6.0)
