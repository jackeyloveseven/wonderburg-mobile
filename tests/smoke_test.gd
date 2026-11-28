extends SceneTree


func _init() -> void:
	print("=== Wonderburg Mobile Smoke Test (v0.5.0 1:1) ===")
	call_deferred("_run_checks")


func _fail(msg: String) -> void:
	printerr("FAIL: " + msg)
	quit(1)


func _assert(cond: bool, msg: String) -> void:
	if not cond:
		_fail(msg)


func _run_checks() -> void:
	# 1. Verify MetaDB parsed Project_en.met faithfully
	var mdb := root.get_node_or_null("MetaDB")
	_assert(mdb != null and mdb.is_loaded, "MetaDB should be loaded")
	_assert(mdb.arr_int.size() == 2186, "MetaDB arr_int should be 2186")
	_assert(mdb.arr_str.size() == 984, "MetaDB arr_str should be 984")
	_assert(mdb.get_building_stats(1)["name"] == "木屋", "Building 1 name should be 木屋")
	_assert(mdb.tail_slices.size() == 772, "MetaDB tail_slices should be 772")

	# 2. Verify critical assets & all 39 level BGs load
	var asset_paths := [
		"res://assets/images/interface/MainBG.jpg",
		"res://assets/images/interface/MenuLogo_p4.png",
		"res://assets/images/interface/MapBG.jpg",
		"res://assets/images/episodes/BG_01.jpg",
		"res://assets/images/buildings/Type1.png",
		"res://assets/images/buildings/Door1.png",
		"res://assets/images/buildings/Cracked.png",
		"res://assets/images/game_ui/ProgressBar.png",
		"res://assets/images/game_ui/ProgressBar_BG.png",
		"res://assets/images/effects/IndicateBar.png",
		"res://assets/images/effects/IndicateBar_BG.png",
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
	print("OK: MetaDB, %d key assets, and all 39 level BGs loaded." % asset_paths.size())

	# 3. Verify all 3 scenes instantiate cleanly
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

	# 4. Run 1:1 Level 1 simulation
	var game_packed := load("res://scenes/game_level.tscn") as PackedScene
	var game := game_packed.instantiate()
	root.add_child(game)
	await process_frame

	_assert(game.plots.size() == 6, "Level 1 should have 6 plots from Project_en.met")
	_assert(game.gold == 200000, "Level 1 start gold should be 200000")
	_assert(game.materials == 0, "Level 1 start materials should be 0")
	_assert(game.total_workers == 0, "Level 1 start workers should be 0")
	_assert(game.plots[1].is_damaged, "Level 1 plot 1 should start damaged")

	# Hire 1 worker ($65,000, 7.0s)
	_assert(game.try_hire_worker(1, 65000), "Should start hiring 1 dwarf")
	for _i in range(130):
		game._process(0.06)
	_assert(game.total_workers == 1, "Dwarf should arrive after order completes")

	# Buy 250 materials ($30,000, 7.0s)
	_assert(game.try_buy_materials(250, 30000), "Should start buying 250 materials")
	for _i in range(130):
		game._process(0.06)
	_assert(game.materials == 250, "Materials should be 250 after delivery")

	# Build cottage on empty player plot index 3 (75 materials, 1 worker)
	var p3: PlotNode = game.plots[3]
	game.select_plot(p3)
	_assert(game.try_build_on_selected("cottage"), "Should start building cottage on plot 3")
	_assert(p3.state == PlotNode.State.BUILDING, "Plot 3 should be BUILDING")
	_assert(game.materials == 175, "Materials should drop by 75 to 175")
	_assert(game.busy_workers == 1, "Busy workers should be 1")

	# Step simulation so worker walks along road to plot 3 door, triggers work, and completes 6s build
	for _i in range(220):
		game._process(0.06)
	_assert(p3.state == PlotNode.State.READY, "Plot 3 should be READY after dwarf arrives & builds")
	_assert(game.busy_workers == 0, "Busy workers should return to 0")

	# Repair damaged cottage on plot 1 (25 materials)
	var p1: PlotNode = game.plots[1]
	game.select_plot(p1)
	_assert(game.try_repair_selected(), "Should start repairing damaged plot 1")
	for _i in range(200):
		game._process(0.06)
	_assert(not p1.is_damaged, "Plot 1 should be repaired")
	_assert(game.repair_count == 1, "Repair count should be 1")

	# Upgrade plot 1 (75 materials)
	_assert(game.try_upgrade_selected(), "Should upgrade plot 1")
	for _i in range(200):
		game._process(0.06)
	_assert(p1.building_level == 2, "Plot 1 should be level 2")
	_assert(game.upgrade_count == 1, "Upgrade count should be 1")

	# Collect rent cycle: plot 1 (Lv2=2600) + plot 3 (Lv1=1300) + plot 0 (Lv1=1300) + plot 2 (Lv1=1300) = 6500
	var rent_res: Dictionary = game.collect_rent_cycle()
	_assert(int(rent_res["gold"]) >= 3900, "Rent cycle should yield >= 3900 gold")

	# Sell & buyer offer flow on plot 3
	var gold_before_sell: int = game.gold
	game.select_plot(p3)
	_assert(game.try_sell_selected(), "Should list plot 3 for sale")
	_assert(p3.state == PlotNode.State.LISTED_FOR_SALE, "Plot 3 should be LISTED_FOR_SALE")
	p3.tick(3.2, 1.0)
	_assert(p3.state == PlotNode.State.BUYER_OFFER, "Plot 3 should receive BUYER_OFFER")
	_assert(game.try_accept_offer_selected(), "Should accept buyer offer")
	_assert(game.gold > gold_before_sell, "Gold should increase after selling")

	# Test spells on Level 3
	game._setup_level(3)
	await process_frame
	game.gold = 200000
	_assert(game.try_cast_speed(), "Should cast Speed spell in Level 3")
	_assert(game.speed_active > 0.0, "Speed spell should be active")
	_assert(game.try_cast_euphoria(), "Should cast Euphoria spell in Level 3")
	_assert(game.euphoria_active > 0.0, "Euphoria spell should be active")

	game.queue_free()
	assert_ota_and_road_helpers()
	print("OK: All gameplay simulation & OTA assertions passed!")
	quit(0)


func assert_ota_and_road_helpers() -> void:
	var ota: Node = (load("res://scripts/autoload/ota_manager.gd") as GDScript).new()
	_assert(ota.get_current_version() == "0.5.0", "Base OTA version should be 0.5.0")
	_assert(ota.is_newer_version("0.5.1", "0.5.0"), "0.5.1 > 0.5.0")
	_assert(not ota.is_newer_version("0.5.0", "0.5.0"), "0.5.0 == 0.5.0")
	ota.free()

	var rg := RoadGraph.new()
	rg.setup([Vector2(0, 0), Vector2(100, 0), Vector2(100, 100)], [[0, 1], [1, 2]])
	var path := rg.find_road_path(Vector2(5, 10), Vector2(90, 95))
	_assert(path.size() >= 3, "RoadGraph should route via road junction (100, 0)")
