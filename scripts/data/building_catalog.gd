class_name BuildingCatalog
extends RefCounted

const ORDER := ["cottage", "farmhouse", "villa", "manor", "workshop", "keep", "warehouse", "school"]

const DATA := {
	"cottage": {
		"id": "cottage",
		"icon_index": 0,
		"name": "木屋",
		"desc": "经济实惠的起步住宅，建造快，租金稳定。",
		"texture": "res://assets/images/buildings/Type1.png",
		"vframes": 15,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 14,
		"blueprint_cost": 0,
		"materials_cost": 60,
		"build_time": 4.0,
		"workers": 1,
		"rent": 180,
		"bonus_materials": 0,
		"upgrade_mat": 50,
		"sell_price": 350,
		"buy_price": 450,
	},
	"farmhouse": {
		"id": "farmhouse",
		"icon_index": 1,
		"name": "板楼",
		"desc": "宽敞的双层乡村住宅，租金收益几乎翻倍。",
		"texture": "res://assets/images/buildings/Type2.png",
		"vframes": 15,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 14,
		"blueprint_cost": 300,
		"materials_cost": 110,
		"build_time": 5.5,
		"workers": 1,
		"rent": 340,
		"bonus_materials": 0,
		"upgrade_mat": 80,
		"sell_price": 700,
		"buy_price": 850,
	},
	"villa": {
		"id": "villa",
		"icon_index": 2,
		"name": "公寓",
		"desc": "精致的多户公寓，需要2个矮人，租金丰厚。",
		"texture": "res://assets/images/buildings/Type3.png",
		"vframes": 14,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 13,
		"blueprint_cost": 650,
		"materials_cost": 180,
		"build_time": 7.0,
		"workers": 2,
		"rent": 620,
		"bonus_materials": 0,
		"upgrade_mat": 120,
		"sell_price": 1300,
		"buy_price": 1550,
	},
	"manor": {
		"id": "manor",
		"icon_index": 3,
		"name": "别墅",
		"desc": "贵族级豪华别墅，带来极高的周期金币收入。",
		"texture": "res://assets/images/buildings/Type4.png",
		"vframes": 13,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 12,
		"blueprint_cost": 1100,
		"materials_cost": 260,
		"build_time": 8.5,
		"workers": 2,
		"rent": 980,
		"bonus_materials": 0,
		"upgrade_mat": 170,
		"sell_price": 2100,
		"buy_price": 2400,
	},
	"workshop": {
		"id": "workshop",
		"icon_index": 4,
		"name": "工厂",
		"desc": "降低购入建筑材料的成本（8折），并每轮产出45建材。",
		"texture": "res://assets/images/buildings/Type7.png",
		"vframes": 9,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 8,
		"blueprint_cost": 500,
		"materials_cost": 140,
		"build_time": 6.0,
		"workers": 1,
		"rent": 120,
		"bonus_materials": 45,
		"upgrade_mat": 100,
		"sell_price": 900,
		"buy_price": 1100,
	},
	"keep": {
		"id": "keep",
		"icon_index": 5,
		"name": "庄园",
		"desc": "顶级住宅建筑，需要3个矮人，租金收益称霸全镇。",
		"texture": "res://assets/images/buildings/Type6.png",
		"vframes": 11,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 10,
		"blueprint_cost": 1800,
		"materials_cost": 380,
		"build_time": 10.0,
		"workers": 3,
		"rent": 1650,
		"bonus_materials": 0,
		"upgrade_mat": 240,
		"sell_price": 3600,
		"buy_price": 4000,
	},
	"warehouse": {
		"id": "warehouse",
		"icon_index": 7,
		"name": "仓库",
		"desc": "大型建材仓储中心，每轮稳定产出80单位建筑材料。",
		"texture": "res://assets/images/buildings/Type8.png",
		"vframes": 9,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 8,
		"blueprint_cost": 750,
		"materials_cost": 180,
		"build_time": 6.5,
		"workers": 1,
		"rent": 160,
		"bonus_materials": 80,
		"upgrade_mat": 120,
		"sell_price": 1150,
		"buy_price": 1400,
	},
	"school": {
		"id": "school",
		"icon_index": 8,
		"name": "学校",
		"desc": "培养优秀技工与法师，提高城镇租金并加快建设。",
		"texture": "res://assets/images/buildings/Type9.png",
		"vframes": 9,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": 8,
		"blueprint_cost": 950,
		"materials_cost": 220,
		"build_time": 7.5,
		"workers": 2,
		"rent": 420,
		"bonus_materials": 0,
		"upgrade_mat": 140,
		"sell_price": 1500,
		"buy_price": 1800,
	},
}


static func get_def(building_id: String) -> Dictionary:
	return DATA.get(building_id, {})


static func get_rent(building_id: String, level: int) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 0
	var base_rent: int = int(def["rent"])
	match level:
		2:
			return int(round(base_rent * 1.5))
		3:
			return int(round(base_rent * 2.15))
		_:
			return base_rent


static func get_upgrade_cost(building_id: String, current_level: int) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 0
	var base_mat: int = int(def["upgrade_mat"])
	if current_level >= 2:
		return int(round(base_mat * 1.5))
	return base_mat


static func get_sell_price(building_id: String, level: int) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 0
	var base_sell: int = int(def["sell_price"])
	return int(round(base_sell * (1.0 + 0.4 * float(max(0, level - 1)))))


static func get_repair_cost(building_id: String) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 25
	return max(25, int(round(float(def["materials_cost"]) * 0.35)))
