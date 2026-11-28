class_name RoadGraph
extends RefCounted

var nodes: Array[Vector2] = []
var adj: Dictionary = {}


func setup(road_nodes: Array, road_edges: Array) -> void:
	nodes.clear()
	adj.clear()
	for i in range(road_nodes.size()):
		nodes.append(road_nodes[i] as Vector2)
		adj[i] = []
	for e in road_edges:
		var a := int(e[0])
		var b := int(e[1])
		if a >= 0 and a < nodes.size() and b >= 0 and b < nodes.size():
			if not (b in adj[a]):
				adj[a].append(b)
			if not (a in adj[b]):
				adj[b].append(a)


func nearest_node(pos: Vector2) -> int:
	if nodes.is_empty():
		return -1
	var best_idx := 0
	var best_dist := pos.distance_squared_to(nodes[0])
	for i in range(1, nodes.size()):
		var d := pos.distance_squared_to(nodes[i])
		if d < best_dist:
			best_dist = d
			best_idx = i
	return best_idx


func find_path(from_pos: Vector2, to_pos: Vector2) -> Array[Vector2]:
	var result: Array[Vector2] = []
	if nodes.is_empty():
		result.append(to_pos)
		return result

	var start_idx := nearest_node(from_pos)
	var end_idx := nearest_node(to_pos)
	if start_idx == -1 or end_idx == -1:
		result.append(to_pos)
		return result

	var queue: Array[int] = [start_idx]
	var parent: Dictionary = {start_idx: -1}
	var head := 0
	while head < queue.size():
		var cur: int = queue[head]
		head += 1
		if cur == end_idx:
			break
		for nxt in adj.get(cur, []):
			if not parent.has(nxt):
				parent[nxt] = cur
				queue.append(int(nxt))

	var idx_path: Array[int] = []
	var trace := end_idx
	if parent.has(end_idx):
		while trace != -1:
			idx_path.push_front(trace)
			trace = int(parent[trace])
	else:
		idx_path.append(start_idx)
		idx_path.append(end_idx)

	for idx in idx_path:
		result.append(nodes[idx])
	result.append(to_pos)
	return result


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
