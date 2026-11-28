class_name LevelCatalog
extends RefCounted

const CHAPTERS := [
	{"id": 1, "name": "第一章：乡村", "short": "乡村", "levels": [1, 2, 3, 4, 5], "music": "res://assets/music/Episode01.ogg", "speaker": "鲁迪", "avatar": "res://assets/images/dialogs/0_Worker.png", "intro": "你好！艾丽莎去找线索了，我来教你基本操作。"},
	{"id": 2, "name": "第二章：海岸", "short": "海岸", "levels": [6, 7, 8, 9, 10, 11], "music": "res://assets/music/Episode02.ogg", "speaker": "艾丽莎", "avatar": "res://assets/images/dialogs/1_Witch.png", "intro": "这里海风习习，建造工厂和公寓来抵御海盗侵扰吧！"},
	{"id": 3, "name": "第三章：森林", "short": "森林", "levels": [12, 13, 14, 15, 16, 17], "music": "res://assets/music/Episode03.ogg", "speaker": "鲁迪", "avatar": "res://assets/images/dialogs/0_Worker.png", "intro": "林间图书馆附近传来奇怪声响，注意保护好建筑！"},
	{"id": 4, "name": "第四章：草原", "short": "草原", "levels": [18, 19, 20, 21, 22, 23], "music": "res://assets/music/Episode04.ogg", "speaker": "艾丽莎", "avatar": "res://assets/images/dialogs/1_Witch.png", "intro": "广阔的草原最适合建设大规模庄园与学校！"},
	{"id": 5, "name": "第五章：雪山", "short": "雪山", "levels": [24, 25, 26, 27, 28, 29], "music": "res://assets/music/Episode05.ogg", "speaker": "鲁迪", "avatar": "res://assets/images/dialogs/0_Worker.png", "intro": "严寒容易损坏屋顶，记得及时修理或为重要建筑施加加固！"},
	{"id": 6, "name": "第六章：郊外", "short": "郊外", "levels": [30, 31, 32, 33, 34], "music": "res://assets/music/Episode06.ogg", "speaker": "艾丽莎", "avatar": "res://assets/images/dialogs/1_Witch.png", "intro": "距离王城越来越近了，善用魔法与仓储中心冲刺高分！"},
	{"id": 7, "name": "第七章：城市", "short": "城市", "levels": [35, 36, 37, 38, 39], "music": "res://assets/music/Episode07.ogg", "speaker": "国王", "avatar": "res://assets/images/dialogs/8_King.png", "intro": "为了王国的最终繁荣，建造顶级庄园，恢复往日荣光！"},
]

const LEVEL_NAMES := {
	1: "第 1 关：重建村庄",
	2: "第 2 关：溪畔村落",
	3: "第 3 关：双桥集镇",
	4: "第 4 关：海湾奇城",
	5: "第 5 关：风车原野",
}


static func _mdb() -> Node:
	var ml := Engine.get_main_loop() as SceneTree
	if ml != null and ml.root != null:
		return ml.root.get_node_or_null("MetaDB")
	return null


static func _chapter_for_level(level_id: int) -> Dictionary:
	for ch in CHAPTERS:
		if level_id in ch["levels"]:
			return ch
	return CHAPTERS[0]


static func _format_goal(g: Vector4i, mdb: Node) -> Dictionary:
	# Goal rect fields from MetaDB (0x00451950 / 0x00463c30):
	# g.x = goal_type, g.y = building_type, g.z = amount/count, g.w = extra/count
	var bname: String = ""
	var bid: String = ""
	if g.y > 0:
		bid = BuildingCatalog.id_from_btype(g.y)
		if mdb != null:
			bname = str(mdb.get_building_stats(g.y).get("name", "木屋"))
		else:
			bname = "木屋"
	match g.x:
		0:
			return {"type": "own_building", "building": bid, "btype": g.y, "target": maxi(1, g.z), "label": "拥有 %d 间%s" % [maxi(1, g.z), bname]}
		1:
			return {"type": "rent_income", "target": maxi(1, g.z), "label": "每轮租金达到 $%s" % _fmt_num(maxi(1, g.z))}
		2:
			return {"type": "gold", "target": maxi(1, g.z), "label": "拥有 $%s 金币" % _fmt_num(maxi(1, g.z))}
		3:
			var cnt: int = maxi(1, g.z) if g.z > 0 else 1
			return {"type": "own_building_min_level", "building": bid, "btype": g.y, "min_level": 2, "target": cnt, "label": "升级 %d 间%s" % [cnt, bname]}
		5:
			var rcnt: int = maxi(1, g.w) if g.w > 0 else maxi(1, g.z)
			return {"type": "repair_count", "target": rcnt, "label": "修理 %d 间破损住宅" % rcnt}
		6:
			return {"type": "strengthen_count", "target": maxi(1, g.z), "label": "加固 %d 间住宅" % maxi(1, g.z)}
		14:
			return {"type": "workers", "target": maxi(1, g.z), "label": "招募 %d 名矮人" % maxi(1, g.z)}
		_:
			return {"type": "gold", "target": maxi(1000, g.z), "label": "达成城镇目标 ($%s)" % _fmt_num(maxi(1000, g.z))}


static func _fmt_num(n: int) -> String:
	var s := str(n)
	var out := ""
	var cnt := 0
	for i in range(s.length() - 1, -1, -1):
		if cnt > 0 and cnt % 3 == 0:
			out = "," + out
		out = s[i] + out
		cnt += 1
	return out


static func get_level(level_id: int) -> Dictionary:
	var clamped: int = clampi(level_id, 1, get_level_count())
	var mdb := _mdb()
	var ch := _chapter_for_level(clamped)
	var lv_cfg: Dictionary = mdb.get_level_config(clamped) if mdb != null else {}

	var road_nodes: Array[Vector2] = []
	var road_pts_raw: Array = lv_cfg.get("road_pts", [])
	for pt in road_pts_raw:
		var p2i: Vector2i = pt
		road_nodes.append(Vector2(p2i.x, p2i.y))

	var road_edges: Array = []
	var road_adj_raw: Array = lv_cfg.get("road_adj", [])
	var seen_edges: Dictionary = {}
	for u in range(road_adj_raw.size()):
		var adj: Vector4i = road_adj_raw[u]
		for v in [adj.x, adj.y, adj.z, adj.w]:
			if v >= 0 and v < road_nodes.size() and v != u:
				var a: int = mini(u, v)
				var b: int = maxi(u, v)
				var ek := "%d_%d" % [a, b]
				if not seen_edges.has(ek):
					seen_edges[ek] = true
					road_edges.append([a, b])

	var plots: Array = []
	var plot_pts_raw: Array = lv_cfg.get("plot_pts", [])
	var plot_cfg_raw: Array = lv_cfg.get("plot_cfg", [])
	for i in range(mini(plot_pts_raw.size(), plot_cfg_raw.size())):
		var pt: Vector2i = plot_pts_raw[i]
		var cfg: Vector4i = plot_cfg_raw[i]
		# cfg = (btype, is_cursed, is_player, init_damaged)
		var bt: int = cfg.x
		var is_cursed: bool = cfg.y != 0
		var is_player: bool = cfg.z != 0
		var is_damaged: bool = cfg.w != 0
		var kind := "empty_player"
		var bid := ""
		var buy_cost := 26000
		if bt > 0:
			bid = BuildingCatalog.id_from_btype(bt)
			var bstats: Dictionary = BuildingCatalog.get_def_by_type(bt)
			buy_cost = int(bstats.get("buy_price", 65000))
			kind = "player_building" if is_player else "npc_building"
		else:
			kind = "empty_player" if is_player else "empty_nonplayer"
			if mdb != null:
				buy_cost = mdb.get_int(0x4a)
		plots.append({
			"pos": Vector2(pt.x, pt.y),
			"kind": kind,
			"building": bid,
			"btype": bt,
			"level": 1,
			"damaged": is_damaged,
			"cursed": is_cursed,
			"is_player": is_player,
			"buy_cost": buy_cost,
		})

	var goals: Array = []
	var goals_raw: Array = lv_cfg.get("goals", [])
	for g in goals_raw:
		goals.append(_format_goal(g, mdb))

	var overlays: Array = []
	var ovl_pts_raw: Array = lv_cfg.get("overlay_pts", [])
	var ovl_ids_raw: Array = lv_cfg.get("overlay_ids", [])
	for i in range(mini(ovl_pts_raw.size(), ovl_ids_raw.size())):
		var oid: int = int(ovl_ids_raw[i])
		var opt: Vector2i = ovl_pts_raw[i]
		if oid > 0 and opt.x >= 0 and opt.y >= 0:
			overlays.append({"id": oid, "pos": Vector2(opt.x, opt.y), "path": "res://assets/images/episodes/Overlay_%03d.png" % oid})

	var unlocked_bps: Array[String] = []
	var avail_bps: Array[String] = []
	var unlocked_types: Array = lv_cfg.get("unlocked_types", [1])
	for bt_val in unlocked_types:
		unlocked_bps.append(BuildingCatalog.id_from_btype(int(bt_val)))
	for bt_i in range(1, 19):
		var bdef := BuildingCatalog.get_def_by_type(bt_i)
		if int(bdef.get("unlock_level", 99)) <= clamped + 2:
			avail_bps.append(str(bdef["id"]))

	var lv_name: String = str(LEVEL_NAMES.get(clamped, "第 %d 关：%s" % [clamped, str(ch["short"])]))
	var hub: Vector2 = road_nodes[1] if road_nodes.size() > 1 else (road_nodes[0] if road_nodes.size() > 0 else Vector2(512, 300))

	return {
		"id": clamped,
		"chapter": int(ch["id"]),
		"name": lv_name,
		"subtitle": "%s · 1:1 原版复刻" % str(ch["short"]),
		"bg": str(lv_cfg.get("bg", "res://assets/images/episodes/BG_%02d.jpg" % clamped)),
		"music": str(ch["music"]),
		"time_limit": float(lv_cfg.get("time_limit", 750.0)),
		"start_gold": int(lv_cfg.get("start_gold", 200000)),
		"start_materials": int(lv_cfg.get("start_materials", 0)),
		"start_workers": int(lv_cfg.get("start_workers", 0)),
		"unlocked_blueprints": unlocked_bps,
		"available_blueprints": avail_bps,
		"enable_spells": clamped >= 3,
		"breakage_interval": 48.0 if clamped >= 2 else 0.0,
		"hub_pos": hub,
		"road_nodes": road_nodes,
		"road_edges": road_edges,
		"overlays": overlays,
		"intro_speaker": str(ch["speaker"]),
		"intro_avatar": str(ch["avatar"]),
		"intro_text": str(ch["intro"]),
		"plots": plots,
		"goals": goals,
	}


static func get_level_count() -> int:
	return 39


static func get_chapter_levels(chapter_id: int) -> Array[Dictionary]:
	var res: Array[Dictionary] = []
	for ch in CHAPTERS:
		if int(ch["id"]) == chapter_id:
			for lid in ch["levels"]:
				res.append(get_level(int(lid)))
			break
	return res
