class_name BuildingCatalog
extends RefCounted

const ORDER := ["cottage", "farmhouse", "villa", "manor", "mansion", "keep", "workshop", "warehouse", "school", "design_bureau", "treasury", "mill", "lighthouse", "library", "trade_center", "tavern", "flower_shop", "castle"]

const ID_TO_BTYPE := {
	"cottage": 1,
	"farmhouse": 2,
	"villa": 3,
	"manor": 4,
	"mansion": 5,
	"keep": 6,
	"workshop": 7,
	"warehouse": 8,
	"school": 9,
	"design_bureau": 10,
	"treasury": 11,
	"mill": 12,
	"lighthouse": 13,
	"library": 14,
	"trade_center": 15,
	"tavern": 16,
	"flower_shop": 17,
	"castle": 18,
}

const BTYPE_TO_ID := {
	1: "cottage",
	2: "farmhouse",
	3: "villa",
	4: "manor",
	5: "mansion",
	6: "keep",
	7: "workshop",
	8: "warehouse",
	9: "school",
	10: "design_bureau",
	11: "treasury",
	12: "mill",
	13: "lighthouse",
	14: "library",
	15: "trade_center",
	16: "tavern",
	17: "flower_shop",
	18: "castle",
}

const VFRAMES := {
	1: 15, 2: 15, 3: 14, 4: 13, 5: 12, 6: 11,
	7: 9, 8: 9, 9: 9, 10: 9, 11: 9, 12: 9,
	13: 9, 14: 9, 15: 9, 16: 9, 17: 9, 18: 9,
}

const DOOR_VFRAMES := {
	1: 3, 2: 3, 3: 3, 4: 3, 5: 3, 6: 4,
	7: 3, 8: 4, 9: 3, 10: 3, 11: 4, 12: 3,
	13: 3, 14: 3, 15: 3, 16: 3, 17: 3, 18: 4,
}


static func _mdb() -> Node:
	var ml := Engine.get_main_loop() as SceneTree
	if ml != null and ml.root != null:
		return ml.root.get_node_or_null("MetaDB")
	return null


static func btype_from_id(building_id: String) -> int:
	return int(ID_TO_BTYPE.get(building_id, 1))


static func id_from_btype(btype: int) -> String:
	return str(BTYPE_TO_ID.get(btype, "cottage"))


static func is_residential(btype: int) -> bool:
	return btype >= 1 and btype <= 6


static func get_def(building_id: String) -> Dictionary:
	if building_id.is_empty():
		return {}
	var bt: int = btype_from_id(building_id)
	return get_def_by_type(bt)


static func get_def_by_type(btype: int) -> Dictionary:
	var bt: int = clampi(btype, 1, 18)
	var bid: String = id_from_btype(bt)
	var vf: int = int(VFRAMES.get(bt, 9))
	var dvf: int = int(DOOR_VFRAMES.get(bt, 3))
	var mdb := _mdb()
	var stats: Dictionary = mdb.get_building_stats(bt) if mdb != null else {}
	var rents: Array = stats.get("rents", [1300, 2600, 3300, 5900])
	return {
		"id": bid,
		"btype": bt,
		"icon_index": bt - 1,
		"name": str(stats.get("name", "木屋")),
		"texture": "res://assets/images/buildings/Type%d.png" % bt,
		"door_texture": "res://assets/images/buildings/Door%d.png" % bt,
		"vframes": vf,
		"door_vframes": dvf,
		"complete_frame": 5,
		"upgrade_frame": 6,
		"glow_frame": 7,
		"crack_frame": 8,
		"alt_frame": vf - 1,
		"blueprint_cost": int(stats.get("blueprint_price", 13000)),
		"materials_cost": int(stats.get("build_materials", 75)),
		"build_time": float(stats.get("build_time", 6.0)),
		"workers": int(stats.get("build_workers", 1)),
		"demolish_workers": int(stats.get("demolish_workers", 1)),
		"repair_workers": int(stats.get("repair_workers", 1)),
		"upgrade_workers": stats.get("upgrade_workers", [1, 1, 1, 2]),
		"rents": rents,
		"rent": int(rents[0]) if rents.size() > 0 else 1300,
		"upgrade_mat": int(stats.get("upgrade_materials", 75)),
		"repair_mat": int(stats.get("repair_materials", 25)),
		"strengthen_cost": int(stats.get("strengthen_cost", 13000)),
		"buy_price": int(stats.get("buy_price", 65000)),
		"empty_buy_price": int(stats.get("empty_buy_price", 26000)),
		"door_offset": stats.get("door_offset", Vector2(128, 190)),
		"unlock_level": int(stats.get("unlock_level", 1)),
	}


static func get_rent(building_id: String, level: int) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 0
	var rents: Array = def.get("rents", [1300, 2600, 3300, 5900])
	var idx: int = clampi(level - 1, 0, rents.size() - 1)
	return int(rents[idx])


static func get_upgrade_cost(building_id: String, _current_level: int) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 75
	return int(def.get("upgrade_mat", 75))


static func get_upgrade_workers(building_id: String, current_level: int) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 1
	var uw: Array = def.get("upgrade_workers", [1, 1, 1, 2])
	var idx: int = clampi(current_level - 1, 0, uw.size() - 1)
	return maxi(1, int(uw[idx]))


static func get_sell_price(building_id: String, level: int) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 0
	var base_buy: int = int(def.get("buy_price", 65000))
	return int(round(float(base_buy) * (1.0 + 0.35 * float(maxi(0, level - 1)))))


static func get_repair_cost(building_id: String) -> int:
	var def := get_def(building_id)
	if def.is_empty():
		return 25
	return maxi(10, int(def.get("repair_mat", 25)))
