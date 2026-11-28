class_name RoadGraph
extends RefCounted

var nodes: Array[Vector2] = []
var adj: Dictionary = {}
var edges: Array[Vector2i] = []


func setup(road_nodes: Array, road_edges: Array) -> void:
	nodes.clear()
	adj.clear()
	edges.clear()
	for i in range(road_nodes.size()):
		nodes.append(road_nodes[i] as Vector2)
		adj[i] = []
	for e in road_edges:
		var a: int = int(e[0])
		var b: int = int(e[1])
		if a >= 0 and a < nodes.size() and b >= 0 and b < nodes.size() and a != b:
			if not (b in adj[a]):
				adj[a].append(b)
			if not (a in adj[b]):
				adj[b].append(a)
			var lo: int = mini(a, b)
			var hi: int = maxi(a, b)
			var edge_v := Vector2i(lo, hi)
			if not (edge_v in edges):
				edges.append(edge_v)


func nearest_node(pos: Vector2) -> int:
	if nodes.is_empty():
		return -1
	var best_idx: int = 0
	var best_dist: float = pos.distance_squared_to(nodes[0])
	for i in range(1, nodes.size()):
		var d: float = pos.distance_squared_to(nodes[i])
		if d < best_dist:
			best_dist = d
			best_idx = i
	return best_idx


func project_point_to_road(pos: Vector2) -> Dictionary:
	if nodes.is_empty():
		return {"pos": pos, "u": -1, "v": -1, "dist": 0.0}
	if edges.is_empty():
		var ni: int = nearest_node(pos)
		return {"pos": nodes[ni], "u": ni, "v": ni, "dist": pos.distance_to(nodes[ni])}

	var best_pos: Vector2 = nodes[0]
	var best_u: int = 0
	var best_v: int = 0
	var best_d2: float = INF
	for e in edges:
		var a: Vector2 = nodes[e.x]
		var b: Vector2 = nodes[e.y]
		var ab: Vector2 = b - a
		var len2: float = ab.length_squared()
		var t: float = 0.0
		if len2 > 0.0001:
			t = clampf((pos - a).dot(ab) / len2, 0.0, 1.0)
		var proj: Vector2 = a + ab * t
		var d2: float = pos.distance_squared_to(proj)
		if d2 < best_d2:
			best_d2 = d2
			best_pos = proj
			best_u = e.x
			best_v = e.y
	return {"pos": best_pos, "u": best_u, "v": best_v, "dist": sqrt(best_d2)}


func find_road_path(from_pos: Vector2, to_pos: Vector2) -> Array[Vector2]:
	var result: Array[Vector2] = []
	if nodes.is_empty():
		result.append(to_pos)
		return result

	var sp: Dictionary = project_point_to_road(from_pos)
	var ep: Dictionary = project_point_to_road(to_pos)
	var s_pt: Vector2 = sp["pos"]
	var e_pt: Vector2 = ep["pos"]
	var su: int = int(sp["u"])
	var sv: int = int(sp["v"])
	var eu: int = int(ep["u"])
	var ev: int = int(ep["v"])

	if from_pos.distance_to(s_pt) > 3.0:
		result.append(s_pt)

	# Same road segment -> direct straight walk along road
	if (su == eu and sv == ev) or (su == ev and sv == eu):
		result.append(e_pt)
		return result

	# Dijkstra across all (start_endpoint -> end_endpoint) combinations
	var best_total: float = INF
	var best_node_path: Array[int] = []
	for s_node in ([su] if su == sv else [su, sv]):
		var s_cost: float = s_pt.distance_to(nodes[s_node])
		var dist_map: Dictionary = {s_node: 0.0}
		var parent: Dictionary = {s_node: -1}
		var unvisited: Array[int] = []
		for i in range(nodes.size()):
			unvisited.append(i)
		while not unvisited.is_empty():
			var cur: int = -1
			var cur_d: float = INF
			for idx in unvisited:
				var d: float = float(dist_map.get(idx, INF))
				if d < cur_d:
					cur_d = d
					cur = idx
			if cur == -1 or cur_d == INF:
				break
			unvisited.erase(cur)
			for nxt in adj.get(cur, []):
				var nid: int = int(nxt)
				var alt: float = cur_d + nodes[cur].distance_to(nodes[nid])
				if alt < float(dist_map.get(nid, INF)):
					dist_map[nid] = alt
					parent[nid] = cur

		for e_node in ([eu] if eu == ev else [eu, ev]):
			if not dist_map.has(e_node):
				continue
			var total: float = s_cost + float(dist_map[e_node]) + nodes[e_node].distance_to(e_pt)
			if total < best_total:
				best_total = total
				best_node_path.clear()
				var tr: int = e_node
				while tr != -1:
					best_node_path.push_front(tr)
					tr = int(parent.get(tr, -1))

	for ni in best_node_path:
		var pt: Vector2 = nodes[ni]
		if result.is_empty() or result[-1].distance_to(pt) > 2.0:
			result.append(pt)
	if result.is_empty() or result[-1].distance_to(e_pt) > 2.0:
		result.append(e_pt)
	return result


func find_path(from_pos: Vector2, to_pos: Vector2) -> Array[Vector2]:
	return find_road_path(from_pos, to_pos)


func get_spawn_nodes() -> Array[int]:
	var out: Array[int] = []
	for i in range(nodes.size()):
		var p: Vector2 = nodes[i]
		if p.x <= 5.0 or p.x >= 1019.0 or p.y <= 5.0 or p.y >= 625.0:
			out.append(i)
	if out.is_empty() and not nodes.is_empty():
		out.append(0)
	return out


func random_neighbor(node_idx: int, avoid_idx: int = -1) -> int:
	var nbrs: Array = adj.get(node_idx, [])
	if nbrs.is_empty():
		return node_idx
	if nbrs.size() == 1:
		return int(nbrs[0])
	var pool: Array[int] = []
	for n in nbrs:
		if int(n) != avoid_idx:
			pool.append(int(n))
	if pool.is_empty():
		return int(nbrs[0])
	return pool[randi() % pool.size()]
