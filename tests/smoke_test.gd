extends SceneTree


func _init() -> void:
	print("=== Wonderburg Mobile Smoke Test ===")
	call_deferred("_run_checks")


func _fail(msg: String) -> void:
	printerr("FAIL: " + msg)
	quit(1)


func _assert(cond: bool, msg: String) -> void:
	if not cond:
		_fail(msg)


func _run_checks() -> void:
	# 1. Verify critical assets load
	var asset_paths := [
		"res://assets/images/interface/MainBG.jpg",
		"res://assets/images/interface/MapBG.jpg",
		"res://assets/images/episodes/BG_01.jpg",
		"res://assets/images/episodes/BG_02.jpg",
		"res://assets/images/episodes/BG_03.jpg",
		"res://assets/images/episodes/BG_04.jpg",
		"res://assets/images/buildings/Type1.png",
		"res://assets/images/buildings/Type2.png",
		"res://assets/images/buildings/Type3.png",
		"res://assets/images/buildings/Type4.png",
		"res://assets/images/buildings/Type5.png",
		"res://assets/images/buildings/Type6.png",
		"res://assets/images/characters/C01_left.png",
		"res://assets/images/characters/C01_right.png",
		"res://assets/images/characters/C01_top.png",
		"res://assets/images/characters/C01_bottom.png",
		"res://assets/music/Menu.ogg",
		"res://assets/music/Episode01.ogg",
		"res://assets/sounds/UIClick.ogg",
		"res://assets/sounds/HouseBuildingReady.ogg",
	]
	for p in asset_paths:
		var res = load(p)
		_assert(res != null, "Failed to load asset: " + p)
	_assert(LevelCatalog.get_level_count() == 39, "Expected 39 total levels")
	for lv_id in range(1, 40):
		var lv := LevelCatalog.get_level(lv_id)
		_assert(load(str(lv["bg"])) != null, "Failed to load BG for level %d" % lv_id)
	print("OK: All %d key assets and all 39 level BGs loaded." % asset_paths.size())

	# 2. Verify all 3 scenes instantiate cleanly
	for sp in [
		"res://scenes/main_menu.tscn",
		"res://scenes/level_select.tscn",
		"res://scenes/game_level.tscn",
	]:
		var packed := load(sp) as PackedScene
		_assert(packed != null, "Failed to load scene: " + sp)
		var inst := packed.instantiate()
		_assert(inst != null, "Failed to instantiate scene: " + sp)
		inst.free()
	print("OK: All 3 scenes instantiated cleanly.")

	# 3. Run core gameplay simulation on Level 1 & Level 3
	var game_packed := load("res://scenes/game_level.tscn") as PackedScene
	var game := game_packed.instantiate()
	root.add_child(game)
	await process_frame

	_assert(game.plots.size() == 7, "Level 1 should have 7 plots")
	_assert(game.gold == 1000, "Level 1 start gold should be 1000")
	_assert(game.materials == 180, "Level 1 start materials should be 180")

	# Build cottage on empty player plot index 1
	var p1: PlotNode = game.plots[1]
	game.select_plot(p1)
	_assert(game.try_build_on_selected("cottage"), "Should start building cottage on plot 1")
	_assert(p1.state == PlotNode.State.BUILDING, "Plot 1 should be BUILDING")
	_assert(game.materials == 120, "Materials should drop by 60")
	_assert(game.busy_workers == 1, "Busy workers should be 1")

	# Advance time to complete build
	p1.tick(4.1, 1.0)
	_assert(p1.state == PlotNode.State.READY, "Plot 1 should be READY after 4.1s")
	_assert(game.busy_workers == 0, "Busy workers should return to 0")

	# Collect rent cycle (2 ready cottages = 360 gold)
	var rent_res: Dictionary = game.collect_rent_cycle()
	_assert(int(rent_res["gold"]) == 360, "2 cottages should yield 360 gold")
	_assert(game.gold == 1360, "Gold should be 1360 after rent")

	# Upgrade plot 0
	var p0: PlotNode = game.plots[0]
	game.select_plot(p0)
	_assert(game.try_upgrade_selected(), "Should start upgrading plot 0")
	p0.tick(4.1, 1.0)
	_assert(p0.building_level == 2, "Plot 0 should be level 2")
	_assert(game.upgrade_count == 1, "Upgrade count should be 1")

	# Buy for-sale cottage on plot 6 and check damage + repair
	var p6: PlotNode = game.plots[6]
	game.select_plot(p6)
	_assert(game.try_buy_selected(), "Should buy for-sale cottage on plot 6")
	_assert(p6.state == PlotNode.State.READY, "Plot 6 should now be READY")
	p6.set_damaged(true)
	_assert(game.try_repair_selected(), "Should repair damaged plot 6")
	p6.tick(3.1, 1.0)
	_assert(not p6.is_damaged, "Plot 6 should no longer be damaged")

	# Sell plot 6 via buyer offer flow
	var gold_before_sell: int = game.gold
	_assert(game.try_sell_selected(), "Should list plot 6 for sale")
	_assert(p6.state == PlotNode.State.LISTED_FOR_SALE, "Plot 6 should be LISTED_FOR_SALE")
	p6.tick(2.7, 1.0)
	_assert(p6.state == PlotNode.State.BUYER_OFFER, "Plot 6 should receive BUYER_OFFER")
	_assert(game.try_accept_offer_selected(), "Should accept buyer offer on plot 6")
	_assert(game.gold > gold_before_sell, "Gold should increase after selling")
	_assert(p6.state == PlotNode.State.EMPTY_PLAYER, "Plot 6 should revert to EMPTY_PLAYER")

	# Timed dwarf hire flow
	var w_before: int = game.total_workers
	_assert(game.try_hire_worker(1, 400), "Should start hiring 1 dwarf")
	for i in range(40):
		game._process(0.06)
	_assert(game.total_workers == w_before + 1, "Dwarf should arrive after delivery timer")

	# Test spells on Level 3
	game._setup_level(3)
	await process_frame
	_assert(game.try_cast_speed(), "Should cast Speed spell in Level 3")
	_assert(game.speed_active > 0.0, "Speed spell should be active")
	_assert(game.try_cast_euphoria(), "Should cast Euphoria spell in Level 3")
	_assert(game.euphoria_active > 0.0, "Euphoria spell should be active")

	game.queue_free()
	assert_ota_helpers()
	print("OK: All gameplay simulation & OTA assertions passed!")
	quit(0)


func assert_ota_helpers() -> void:
	var ota: Node = (load("res://scripts/autoload/ota_manager.gd") as GDScript).new()
	_assert(ota.get_current_version() == "0.4.1", "Base OTA version should be 0.4.1")
	_assert(ota.is_newer_version("0.4.2", "0.4.1"), "0.4.2 > 0.4.1")
	_assert(ota.is_newer_version("1.0.0", "0.4.9"), "1.0.0 > 0.4.9")
	_assert(not ota.is_newer_version("0.4.1", "0.4.1"), "0.4.1 == 0.4.1")
	_assert(not ota.is_newer_version("0.4.0", "0.4.1"), "0.4.0 < 0.4.1")
	ota.free()

	var rg := RoadGraph.new()
	rg.setup([Vector2(0, 0), Vector2(100, 0), Vector2(100, 100)], [[0, 1], [1, 2]])
	var path := rg.find_path(Vector2(5, 5), Vector2(95, 95))
	_assert(path.size() >= 3, "RoadGraph should route via intermediate road node (100, 0)")
