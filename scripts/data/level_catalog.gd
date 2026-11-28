class_name LevelCatalog
extends RefCounted

const CHAPTERS := [
	{"id": 1, "name": "第一章：乡村", "short": "乡村", "levels": [1, 2, 3, 4, 5], "music": "res://assets/music/Episode01.ogg", "speaker": "艾丽莎", "avatar": "res://assets/images/dialogs/1_Witch.png", "intro": "农民们遇到麻烦了，让我们帮他们重建舒适的家园！"},
	{"id": 2, "name": "第二章：海岸", "short": "海岸", "levels": [6, 7, 8, 9, 10, 11], "music": "res://assets/music/Episode02.ogg", "speaker": "艾丽莎", "avatar": "res://assets/images/dialogs/1_Witch.png", "intro": "这里海风习习，建造工厂和公寓来抵御海盗侵扰吧！"},
	{"id": 3, "name": "第三章：森林", "short": "森林", "levels": [12, 13, 14, 15, 16, 17], "music": "res://assets/music/Episode03.ogg", "speaker": "鲁迪", "avatar": "res://assets/images/dialogs/0_Worker.png", "intro": "林间图书馆附近传来奇怪声响，注意保护好建筑！"},
	{"id": 4, "name": "第四章：草原", "short": "草原", "levels": [18, 19, 20, 21, 22, 23], "music": "res://assets/music/Episode04.ogg", "speaker": "艾丽莎", "avatar": "res://assets/images/dialogs/1_Witch.png", "intro": "广阔的草原最适合建设大规模庄园与学校！"},
	{"id": 5, "name": "第五章：雪山", "short": "雪山", "levels": [24, 25, 26, 27, 28, 29], "music": "res://assets/music/Episode05.ogg", "speaker": "鲁迪", "avatar": "res://assets/images/dialogs/0_Worker.png", "intro": "严寒容易损坏屋顶，记得及时修理或为重要建筑施加加固！"},
	{"id": 6, "name": "第六章：郊外", "short": "郊外", "levels": [30, 31, 32, 33, 34], "music": "res://assets/music/Episode06.ogg", "speaker": "艾丽莎", "avatar": "res://assets/images/dialogs/1_Witch.png", "intro": "距离王城越来越近了，善用魔法与仓储中心冲刺高分！"},
	{"id": 7, "name": "第七章：城市", "short": "城市", "levels": [35, 36, 37, 38, 39], "music": "res://assets/music/Episode07.ogg", "speaker": "国王", "avatar": "res://assets/images/dialogs/8_King.png", "intro": "为了王国的最终繁荣，建造顶级庄园，恢复往日荣光！"},
]

const HANDCRAFTED := [
	{
		"id": 1,
		"chapter": 1,
		"name": "第 1 关：重建村庄",
		"subtitle": "学习建造、升级与收取租金",
		"bg": "res://assets/images/episodes/BG_01.jpg",
		"music": "res://assets/music/Episode01.ogg",
		"time_limit": 180.0,
		"start_gold": 1000,
		"start_materials": 180,
		"start_workers": 1,
		"unlocked_blueprints": ["cottage"],
		"available_blueprints": ["cottage"],
		"enable_spells": false,
		"breakage_interval": 0.0,
		"hub_pos": Vector2(495, 275),
		"road_nodes": [
			Vector2(15, 250), Vector2(215, 265), Vector2(510, 275),
			Vector2(620, 15), Vector2(550, 175), Vector2(465, 445),
			Vector2(640, 460), Vector2(800, 470), Vector2(1010, 490),
		],
		"road_edges": [
			[0, 1], [1, 2], [2, 4], [4, 3], [2, 5], [5, 6], [6, 7], [7, 8],
		],
		"intro_speaker": "艾丽莎",
		"intro_avatar": "res://assets/images/dialogs/1_Witch.png",
		"intro_text": "你好！咱们的王国要出大乱子了！先任意选择一块空地皮，指挥矮人建造木屋并收取租金吧！",
		"plots": [
			{"pos": Vector2(210, 165), "kind": "player_building", "building": "cottage", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(370, 175), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(635, 140), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(605, 365), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(875, 410), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 350},
			{"pos": Vector2(170, 485), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 350},
			{"pos": Vector2(855, 515), "kind": "for_sale", "building": "cottage", "level": 1, "damaged": false, "buy_cost": 450},
		],
		"goals": [
			{"type": "own_building", "building": "cottage", "target": 3, "label": "拥有 3 座木屋"},
			{"type": "upgrade_count", "target": 1, "label": "升级 1 座建筑"},
			{"type": "gold", "target": 2500, "label": "持有 2500 金币"},
		],
	},
	{
		"id": 2,
		"chapter": 1,
		"name": "第 2 关：溪畔村落",
		"subtitle": "购置房产、修理破损与解锁板楼",
		"bg": "res://assets/images/episodes/BG_02.jpg",
		"music": "res://assets/music/Episode01.ogg",
		"time_limit": 210.0,
		"start_gold": 1600,
		"start_materials": 220,
		"start_workers": 1,
		"unlocked_blueprints": ["cottage"],
		"available_blueprints": ["cottage", "farmhouse"],
		"enable_spells": false,
		"breakage_interval": 48.0,
		"hub_pos": Vector2(440, 200),
		"road_nodes": [
			Vector2(15, 160), Vector2(215, 180), Vector2(440, 200),
			Vector2(705, 225), Vector2(915, 240), Vector2(1000, 15),
			Vector2(15, 415), Vector2(365, 440), Vector2(580, 455), Vector2(1010, 485),
		],
		"road_edges": [
			[0, 1], [1, 2], [2, 3], [3, 4], [4, 5],
			[2, 7], [6, 7], [7, 8], [8, 9],
		],
		"intro_speaker": "鲁迪",
		"intro_avatar": "res://assets/images/dialogs/0_Worker.png",
		"intro_text": "鲁迪，没时间开玩笑了！这里的房屋年久失修，快修理破旧的房子并解锁「板楼」蓝图！",
		"plots": [
			{"pos": Vector2(140, 145), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(365, 165), "kind": "player_building", "building": "cottage", "level": 1, "damaged": true, "buy_cost": 0},
			{"pos": Vector2(560, 150), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(825, 195), "kind": "for_sale", "building": "cottage", "level": 1, "damaged": false, "buy_cost": 450},
			{"pos": Vector2(185, 360), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(490, 355), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 400},
			{"pos": Vector2(745, 415), "kind": "for_sale", "building": "farmhouse", "level": 1, "damaged": false, "buy_cost": 850},
			{"pos": Vector2(390, 505), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 400},
		],
		"goals": [
			{"type": "own_building", "building": "farmhouse", "target": 2, "label": "拥有 2 座板楼"},
			{"type": "repair_count", "target": 1, "label": "修理 1 座建筑"},
			{"type": "gold", "target": 4500, "label": "持有 4500 金币"},
		],
	},
	{
		"id": 3,
		"chapter": 1,
		"name": "第 3 关：双桥集镇",
		"subtitle": "建造工厂降本增效，善用法术与矮人",
		"bg": "res://assets/images/episodes/BG_03.jpg",
		"music": "res://assets/music/Episode01.ogg",
		"time_limit": 240.0,
		"start_gold": 2200,
		"start_materials": 280,
		"start_workers": 3,
		"unlocked_blueprints": ["cottage", "farmhouse"],
		"available_blueprints": ["cottage", "farmhouse", "villa", "workshop"],
		"enable_spells": true,
		"breakage_interval": 42.0,
		"hub_pos": Vector2(635, 360),
		"road_nodes": [
			Vector2(710, 15), Vector2(665, 170), Vector2(915, 185), Vector2(855, 360),
			Vector2(635, 360), Vector2(100, 315), Vector2(35, 420),
			Vector2(545, 485), Vector2(780, 520), Vector2(750, 620),
		],
		"road_edges": [
			[0, 1], [1, 2], [2, 3], [3, 4], [4, 5], [5, 6], [6, 7], [7, 8], [8, 9],
		],
		"intro_speaker": "艾丽莎",
		"intro_avatar": "res://assets/images/dialogs/1_Witch.png",
		"intro_text": "我们应该帮助这儿的人重建家园！点开「法术」一栏可使用加速魔法、圣洁之光与巧取豪夺！",
		"plots": [
			{"pos": Vector2(195, 145), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(445, 140), "kind": "player_building", "building": "farmhouse", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(795, 165), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(195, 360), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(395, 365), "kind": "for_sale", "building": "cottage", "level": 1, "damaged": false, "buy_cost": 450},
			{"pos": Vector2(725, 305), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 450},
			{"pos": Vector2(885, 420), "kind": "for_sale", "building": "villa", "level": 1, "damaged": false, "buy_cost": 1550},
			{"pos": Vector2(410, 505), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 450},
			{"pos": Vector2(695, 510), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
		],
		"goals": [
			{"type": "own_building", "building": "workshop", "target": 1, "label": "拥有 1 座工厂"},
			{"type": "own_building_min_level", "building": "villa", "min_level": 2, "target": 2, "label": "拥有 2 座 2 级以上公寓"},
			{"type": "gold", "target": 7500, "label": "持有 7500 金币"},
		],
	},
	{
		"id": 4,
		"chapter": 1,
		"name": "第 4 关：海湾奇城",
		"subtitle": "解锁顶级庄园，打造繁荣海湾新城",
		"bg": "res://assets/images/episodes/BG_04.jpg",
		"music": "res://assets/music/Episode01.ogg",
		"time_limit": 270.0,
		"start_gold": 3200,
		"start_materials": 360,
		"start_workers": 3,
		"unlocked_blueprints": ["cottage", "farmhouse", "workshop"],
		"available_blueprints": ["cottage", "farmhouse", "villa", "manor", "workshop", "keep"],
		"enable_spells": true,
		"breakage_interval": 35.0,
		"hub_pos": Vector2(555, 325),
		"road_nodes": [
			Vector2(585, 175), Vector2(1010, 210), Vector2(555, 325),
			Vector2(170, 310), Vector2(75, 480), Vector2(555, 535),
			Vector2(520, 620), Vector2(1010, 385),
		],
		"road_edges": [
			[0, 1], [0, 2], [2, 3], [3, 4], [4, 5], [5, 6], [2, 7],
		],
		"intro_speaker": "艾丽莎",
		"intro_avatar": "res://assets/images/dialogs/1_Witch.png",
		"intro_text": "顶级的住宅建筑「庄园」已经解锁！加固房屋可以防止破损，让我们把这片海湾建设起来！",
		"plots": [
			{"pos": Vector2(180, 175), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(420, 195), "kind": "player_building", "building": "farmhouse", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(650, 215), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(860, 225), "kind": "for_sale", "building": "villa", "level": 1, "damaged": false, "buy_cost": 1550},
			{"pos": Vector2(215, 365), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(465, 385), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 500},
			{"pos": Vector2(690, 395), "kind": "for_sale", "building": "manor", "level": 1, "damaged": false, "buy_cost": 2400},
			{"pos": Vector2(190, 505), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 500},
			{"pos": Vector2(435, 510), "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0},
			{"pos": Vector2(735, 510), "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 550},
		],
		"goals": [
			{"type": "own_building", "building": "keep", "target": 1, "label": "拥有 1 座庄园"},
			{"type": "own_any_min_level", "min_level": 2, "target": 3, "label": "拥有 3 座 2 级以上建筑"},
			{"type": "gold", "target": 12000, "label": "持有 12000 金币"},
		],
	},
]

const PLOT_ANCHORS := [
	Vector2(175, 160),
	Vector2(390, 155),
	Vector2(620, 155),
	Vector2(845, 180),
	Vector2(195, 345),
	Vector2(455, 345),
	Vector2(705, 345),
	Vector2(870, 390),
	Vector2(240, 495),
	Vector2(640, 500),
]

const EXTRA_LEVEL_NAMES := [
	"林间驿站", "潮汐码头", "海盗据点", "灯塔悬崖", "珊瑚港湾", "渔村清晨", "海风广场",
	"古树密林", "精灵图书馆", "巨魔营地", "蘑菇空地", "幽灵小径", "迷雾庄园",
	"风车草场", "南瓜农田", "稻草人谷", "黄金牧场", "丰收集市", "双溪草甸",
	"冰霜山口", "雪松小镇", "温泉旅馆", "寒风哨站", "冰晶广场", "极光堡垒",
	"翡翠郊野", "魔法学院", "鲜花工坊", "贵族领地", "皇家大道",
	"王城外郭", "商业中心", "大教堂区", "国库广场", "奇迹王都",
]


static func _chapter_for_level(level_id: int) -> Dictionary:
	for ch in CHAPTERS:
		if level_id in ch["levels"]:
			return ch
	return CHAPTERS[0]


static func _build_generated_level(level_id: int) -> Dictionary:
	var ch := _chapter_for_level(level_id)
	var ch_id := int(ch["id"])
	var idx := level_id - 5
	var title_suffix: String = EXTRA_LEVEL_NAMES[idx] if idx >= 0 and idx < EXTRA_LEVEL_NAMES.size() else ("第 %d 关" % level_id)
	var plot_count := mini(10, 7 + (level_id % 4))
	var plots: Array = []

	for i in range(plot_count):
		var offset_x := ((level_id * 17 + i * 29) % 28) - 14
		var offset_y := ((level_id * 13 + i * 23) % 24) - 12
		var ppos: Vector2 = PLOT_ANCHORS[i] + Vector2(offset_x, offset_y)
		if i == 0:
			var start_b := "farmhouse" if ch_id >= 2 else "cottage"
			plots.append({"pos": ppos, "kind": "player_building", "building": start_b, "level": 1, "damaged": (level_id % 5 == 0), "buy_cost": 0})
		elif i % 3 == 1:
			plots.append({"pos": ppos, "kind": "empty_player", "building": "", "level": 1, "damaged": false, "buy_cost": 0})
		elif i % 3 == 2:
			var fs_b := "villa" if ch_id >= 3 else "farmhouse"
			var fs_cost := 1550 if fs_b == "villa" else 850
			plots.append({"pos": ppos, "kind": "for_sale", "building": fs_b, "level": 1, "damaged": false, "buy_cost": fs_cost})
		else:
			plots.append({"pos": ppos, "kind": "empty_nonplayer", "building": "", "level": 1, "damaged": false, "buy_cost": 350 + ch_id * 60})

	var avail := ["cottage", "farmhouse", "villa", "workshop"]
	if ch_id >= 3:
		avail.append("manor")
		avail.append("warehouse")
	if ch_id >= 4:
		avail.append("school")
	if ch_id >= 5:
		avail.append("keep")

	var unlocked := ["cottage", "farmhouse"]
	if ch_id >= 3:
		unlocked.append("workshop")
	if ch_id >= 5:
		unlocked.append("villa")

	var target_gold := 3000 + level_id * 450
	var goals := []
	if ch_id >= 5:
		goals = [
			{"type": "own_building", "building": "keep", "target": 1, "label": "拥有 1 座庄园"},
			{"type": "own_any_min_level", "min_level": 2, "target": 3, "label": "拥有 3 座 2 级以上建筑"},
			{"type": "gold", "target": target_gold, "label": "持有 %d 金币" % target_gold},
		]
	elif ch_id >= 3:
		goals = [
			{"type": "own_building", "building": "manor", "target": 1, "label": "拥有 1 座别墅"},
			{"type": "own_any_min_level", "min_level": 2, "target": 3, "label": "拥有 3 座 2 级以上建筑"},
			{"type": "gold", "target": target_gold, "label": "持有 %d 金币" % target_gold},
		]
	else:
		goals = [
			{"type": "own_building", "building": "villa", "target": 2, "label": "拥有 2 座公寓"},
			{"type": "upgrade_count", "target": 2, "label": "升级 2 次建筑"},
			{"type": "gold", "target": target_gold, "label": "持有 %d 金币" % target_gold},
		]

	return {
		"id": level_id,
		"chapter": ch_id,
		"name": "第 %d 关：%s" % [level_id, title_suffix],
		"subtitle": "%s · 灵活统筹建造与魔法" % str(ch["short"]),
		"bg": "res://assets/images/episodes/BG_%02d.jpg" % level_id,
		"music": str(ch["music"]),
		"time_limit": 210.0 + float(ch_id * 15),
		"start_gold": 1800 + ch_id * 350,
		"start_materials": 240 + ch_id * 35,
		"start_workers": 2 if ch_id < 3 else 3,
		"unlocked_blueprints": unlocked,
		"available_blueprints": avail,
		"enable_spells": true,
		"breakage_interval": maxf(24.0, 48.0 - float(ch_id * 3)),
		"hub_pos": Vector2(512, 260),
		"road_nodes": [
			Vector2(30, 260), Vector2(280, 260), Vector2(512, 260), Vector2(760, 260), Vector2(990, 260),
			Vector2(280, 440), Vector2(512, 440), Vector2(760, 440),
			Vector2(512, 60), Vector2(512, 580),
		],
		"road_edges": [
			[0, 1], [1, 2], [2, 3], [3, 4],
			[1, 5], [5, 6], [6, 7], [7, 3],
			[2, 8], [6, 9],
		],
		"intro_speaker": str(ch["speaker"]),
		"intro_avatar": str(ch["avatar"]),
		"intro_text": str(ch["intro"]),
		"plots": plots,
		"goals": goals,
	}


static func get_level(level_id: int) -> Dictionary:
	for lv in HANDCRAFTED:
		if int(lv["id"]) == level_id:
			return lv
	var clamped := clampi(level_id, 1, get_level_count())
	return _build_generated_level(clamped)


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
