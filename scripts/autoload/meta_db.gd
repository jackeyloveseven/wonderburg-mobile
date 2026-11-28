extends Node

const MET_PATH := "res://assets/data/Project_en.met"

var arr_int: Array[int] = []
var arr_float: Array[float] = []
var arr_double: Array[float] = []
var arr_u8: Array[int] = []
var arr_str: Array[String] = []
var arr_pt: Array[Vector2i] = []
var arr_ptd: Array[Vector2] = []
var arr_rect: Array[Vector4i] = []
var arr_rectd: Array[Vector4] = []
var tail_slices: Array[Dictionary] = []
var is_loaded: bool = false


func _ready() -> void:
	load_met()


func load_met() -> bool:
	if is_loaded:
		return true
	if not FileAccess.file_exists(MET_PATH):
		push_error("MetaDB: missing " + MET_PATH)
		return false
	var bytes: PackedByteArray = FileAccess.get_file_as_bytes(MET_PATH)
	if bytes.size() < 16:
		push_error("MetaDB: invalid file size")
		return false

	var sp := StreamPeerBuffer.new()
	sp.big_endian = false
	sp.data_array = bytes

	var magic := sp.get_data(4)
	if magic[0] != OK or (magic[1] as PackedByteArray).get_string_from_ascii() != "META":
		push_error("MetaDB: bad magic")
		return false
	var _ver: int = sp.get_32()

	# arr0: int32
	var c0: int = sp.get_32()
	arr_int.resize(c0)
	for i in range(c0):
		arr_int[i] = sp.get_32()

	# arr1: float32
	var c1: int = sp.get_32()
	arr_float.resize(c1)
	for i in range(c1):
		arr_float[i] = sp.get_float()

	# arr2: float64
	var c2: int = sp.get_32()
	arr_double.resize(c2)
	for i in range(c2):
		arr_double[i] = sp.get_double()

	# arr3: uint8
	var c3: int = sp.get_32()
	arr_u8.resize(c3)
	for i in range(c3):
		arr_u8[i] = sp.get_u8()

	# arr4: UTF-16LE null-terminated strings (parse per-entry to avoid NUL truncation)
	var c4: int = sp.get_32()
	var str_bytes_len: int = sp.get_32()
	var str_raw := sp.get_data(str_bytes_len)
	var str_buf: PackedByteArray = str_raw[1] as PackedByteArray
	arr_str.clear()
	var start_b: int = 0
	var b_idx: int = 0
	while b_idx + 1 < str_buf.size() and arr_str.size() < c4:
		if str_buf[b_idx] == 0 and str_buf[b_idx + 1] == 0:
			if b_idx > start_b:
				arr_str.append(str_buf.slice(start_b, b_idx).get_string_from_utf16())
			else:
				arr_str.append("")
			start_b = b_idx + 2
		b_idx += 2
	while arr_str.size() < c4:
		arr_str.append("")

	# arr5: Point(int32, int32)
	var c5: int = sp.get_32()
	arr_pt.resize(c5)
	for i in range(c5):
		var px: int = sp.get_32()
		var py: int = sp.get_32()
		arr_pt[i] = Vector2i(px, py)

	# arr6: PointD(float64, float64)
	var c6: int = sp.get_32()
	arr_ptd.resize(c6)
	for i in range(c6):
		var fx: float = sp.get_double()
		var fy: float = sp.get_double()
		arr_ptd[i] = Vector2(fx, fy)

	# arr7: Rect/Color(int32 x 4)
	var c7: int = sp.get_32()
	arr_rect.resize(c7)
	for i in range(c7):
		var rx: int = sp.get_32()
		var ry: int = sp.get_32()
		var rw: int = sp.get_32()
		var rh: int = sp.get_32()
		arr_rect[i] = Vector4i(rx, ry, rw, rh)

	# arr8: RectD(float64 x 4)
	var c8: int = sp.get_32()
	arr_rectd.resize(c8)
	for i in range(c8):
		var dx: float = sp.get_double()
		var dy: float = sp.get_double()
		var dw: float = sp.get_double()
		var dh: float = sp.get_double()
		arr_rectd[i] = Vector4(dx, dy, dw, dh)

	# tail slices
	var tc: int = sp.get_32()
	tail_slices.resize(tc)
	for i in range(tc):
		var t: int = sp.get_32()
		var st: int = sp.get_32()
		var cnt: int = sp.get_32()
		tail_slices[i] = {"type": t, "start": st, "count": cnt}

	is_loaded = true
	return true


func get_int(i: int) -> int:
	if not is_loaded:
		load_met()
	return arr_int[i] if i >= 0 and i < arr_int.size() else 0


func get_float(i: int) -> float:
	if not is_loaded:
		load_met()
	return arr_float[i] if i >= 0 and i < arr_float.size() else 0.0


func get_str(i: int) -> String:
	if not is_loaded:
		load_met()
	return arr_str[i] if i >= 0 and i < arr_str.size() else ""


func get_point(i: int) -> Vector2i:
	if not is_loaded:
		load_met()
	return arr_pt[i] if i >= 0 and i < arr_pt.size() else Vector2i.ZERO


func get_fpoint(i: int) -> Vector2:
	if not is_loaded:
		load_met()
	return arr_ptd[i] if i >= 0 and i < arr_ptd.size() else Vector2.ZERO


func get_rect(i: int) -> Vector4i:
	if not is_loaded:
		load_met()
	return arr_rect[i] if i >= 0 and i < arr_rect.size() else Vector4i.ZERO


func get_slice(slice_idx: int) -> Array:
	if not is_loaded:
		load_met()
	if slice_idx < 0 or slice_idx >= tail_slices.size():
		return []
	var s: Dictionary = tail_slices[slice_idx]
	var t: int = int(s["type"])
	var st: int = int(s["start"])
	var cnt: int = int(s["count"])
	var out: Array = []
	for k in range(cnt):
		var idx: int = st + k
		match t:
			1:
				if idx < arr_int.size(): out.append(arr_int[idx])
			2:
				if idx < arr_float.size(): out.append(arr_float[idx])
			3:
				if idx < arr_double.size(): out.append(arr_double[idx])
			4:
				if idx < arr_u8.size(): out.append(arr_u8[idx])
			5:
				if idx < arr_str.size(): out.append(arr_str[idx])
			6:
				if idx < arr_pt.size(): out.append(arr_pt[idx])
			7:
				if idx < arr_ptd.size(): out.append(arr_ptd[idx])
			8:
				if idx < arr_rect.size(): out.append(arr_rect[idx])
			9:
				if idx < arr_rectd.size(): out.append(arr_rectd[idx])
	return out


func get_level_config(level_num: int) -> Dictionary:
	if not is_loaded:
		load_met()
	var lv: int = clampi(level_num - 1, 0, 38)
	var time_arr := get_slice(204)
	var gold_arr := get_slice(254)
	var mat_arr := get_slice(253)
	var work_arr := get_slice(255)
	var unlock_arr := get_slice(252)

	var unlocked_types: Array[int] = []
	for bi in range(unlock_arr.size()):
		if int(unlock_arr[bi]) <= lv:
			unlocked_types.append(bi + 1)

	return {
		"level_num": level_num,
		"lv_idx": lv,
		"bg": "res://assets/images/episodes/BG_%02d.jpg" % level_num,
		"road_pts": get_slice(39 + lv),
		"road_adj": get_slice(79 + lv),
		"plot_pts": get_slice(120 + lv),
		"plot_cfg": get_slice(160 + lv),
		"goals": get_slice(287 + lv),
		"overlay_pts": get_slice(454 + lv),
		"overlay_ids": get_slice(494 + lv),
		"start_gold": int(gold_arr[lv]) if lv < gold_arr.size() else 50000,
		"start_materials": int(mat_arr[lv]) if lv < mat_arr.size() else 0,
		"start_workers": int(work_arr[lv]) if lv < work_arr.size() else 1,
		"time_limit": float(time_arr[lv]) if lv < time_arr.size() else 600.0,
		"unlocked_types": unlocked_types,
	}


func get_building_stats(btype: int) -> Dictionary:
	if not is_loaded:
		load_met()
	var bt: int = clampi(btype, 1, 18)
	var idx: int = bt - 1
	var names := get_slice(711)
	var build_mats := get_slice(240)
	var upg_mats := get_slice(241)
	var rep_mats := get_slice(242)
	var build_wks := get_slice(257)
	var demo_wks := get_slice(258)
	var rep_wks := get_slice(259)
	var upg_wks := get_slice(260)
	var build_ts := get_slice(203)
	var rent_rects := get_slice(230)
	var buy_prices := get_slice(238)
	var bp_prices := get_slice(248)
	var str_costs := get_slice(250)
	var door_pts := get_slice(200)
	var unlock_arr := get_slice(252)

	var rr: Vector4i = rent_rects[idx] if idx < rent_rects.size() else Vector4i.ZERO
	var rents: Array[int] = [rr.x * 10, rr.y * 10, rr.z * 10, rr.w * 10]
	var uw: Vector4i = upg_wks[idx] if idx < upg_wks.size() else Vector4i(1, 1, 1, 2)
	var upg_w_arr: Array[int] = [uw.x, uw.y, uw.z, uw.w]
	var d_pt: Vector2i = door_pts[bt] if bt < door_pts.size() else Vector2i(128, 185)

	return {
		"btype": bt,
		"name": str(names[bt]) if bt < names.size() else "建筑",
		"build_materials": int(build_mats[idx]) if idx < build_mats.size() else 100,
		"upgrade_materials": int(upg_mats[idx]) if idx < upg_mats.size() else 75,
		"repair_materials": int(rep_mats[idx]) if idx < rep_mats.size() else 25,
		"build_workers": int(build_wks[idx]) if idx < build_wks.size() else 1,
		"demolish_workers": int(demo_wks[idx]) if idx < demo_wks.size() else 1,
		"repair_workers": int(rep_wks[idx]) if idx < rep_wks.size() else 1,
		"upgrade_workers": upg_w_arr,
		"build_time": float(build_ts[idx]) if idx < build_ts.size() else 6.0,
		"rents": rents,
		"buy_price": int(buy_prices[idx]) if idx < buy_prices.size() else 65000,
		"empty_buy_price": get_int(0x4a),
		"blueprint_price": int(bp_prices[idx]) if idx < bp_prices.size() else 13000,
		"strengthen_cost": int(str_costs[idx]) if idx < str_costs.size() else 13000,
		"door_offset": Vector2(d_pt.x, d_pt.y),
		"unlock_level": int(unlock_arr[idx]) + 1 if idx < unlock_arr.size() else 1,
	}


func get_hire_worker_offers() -> Array[Dictionary]:
	if not is_loaded:
		load_met()
	var cnts := get_slice(247)
	var costs := get_slice(251)
	var labels := get_slice(0x2d0)
	var order_t := get_slice(0xce)
	var dur: float = float(order_t[0]) if order_t.size() > 0 else 7.0
	var out: Array[Dictionary] = []
	for i in range(mini(cnts.size(), 3)):
		out.append({
			"count": int(cnts[i]),
			"cost": int(costs[i]) if i < costs.size() else 65000,
			"label": str(labels[i]) if i < labels.size() else "%d个矮人" % int(cnts[i]),
			"duration": dur,
		})
	return out


func get_material_offers() -> Array[Dictionary]:
	if not is_loaded:
		load_met()
	var amts := get_slice(246)
	var costs := get_slice(249)
	var order_t := get_slice(0xce)
	var dur: float = float(order_t[1]) if order_t.size() > 1 else 7.0
	var out: Array[Dictionary] = []
	for i in range(mini(amts.size(), costs.size())):
		out.append({
			"amount": int(amts[i]),
			"cost": int(costs[i]),
			"duration": dur,
		})
	return out


func get_spell_configs() -> Array[Dictionary]:
	if not is_loaded:
		load_met()
	var costs := get_slice(251)
	var durs := get_slice(0xcf)
	var cds := get_slice(0xd0)
	var names := get_slice(0x2ce)
	var descs := get_slice(0x2ca)
	var out: Array[Dictionary] = []
	for i in range(3):
		out.append({
			"id": ["speed", "force_sell", "euphoria"][i],
			"name": str(names[i]) if i < names.size() else "",
			"desc": str(descs[3 + i]) if 3 + i < descs.size() else "",
			"cost": int(costs[3 + i]) if 3 + i < costs.size() else 50000,
			"duration": float(durs[i]) if i < durs.size() else 30.0,
			"cooldown": float(cds[i]) if i < cds.size() else 60.0,
		})
	return out
