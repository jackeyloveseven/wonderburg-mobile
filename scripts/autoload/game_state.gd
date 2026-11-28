extends Node

const SAVE_PATH := "user://save.json"

var current_level_id: int = 1
var relaxed_mode: bool = false
var unlocked_level: int = 1
var level_stars: Dictionary = {}
var sound_enabled: bool = true
var music_enabled: bool = true

var _cached_theme: Theme = null


func _ready() -> void:
	load_progress()


func load_progress() -> void:
	if not FileAccess.file_exists(SAVE_PATH):
		return
	var file := FileAccess.open(SAVE_PATH, FileAccess.READ)
	if file == null:
		return
	var parsed = JSON.parse_string(file.get_as_text())
	if typeof(parsed) != TYPE_DICTIONARY:
		return
	unlocked_level = clampi(int(parsed.get("unlocked_level", 1)), 1, LevelCatalog.get_level_count())
	relaxed_mode = bool(parsed.get("relaxed_mode", false))
	sound_enabled = bool(parsed.get("sound_enabled", true))
	music_enabled = bool(parsed.get("music_enabled", true))
	var stars_raw = parsed.get("level_stars", {})
	if typeof(stars_raw) == TYPE_DICTIONARY:
		level_stars = stars_raw.duplicate()


func save_progress() -> void:
	var payload := {
		"unlocked_level": unlocked_level,
		"relaxed_mode": relaxed_mode,
		"sound_enabled": sound_enabled,
		"music_enabled": music_enabled,
		"level_stars": level_stars,
	}
	var file := FileAccess.open(SAVE_PATH, FileAccess.WRITE)
	if file != null:
		file.store_string(JSON.stringify(payload, "\t"))


func record_level_win(level_id: int, stars: int) -> void:
	var key := str(level_id)
	var prev := int(level_stars.get(key, 0))
	level_stars[key] = max(prev, stars)
	if level_id >= unlocked_level and level_id < LevelCatalog.get_level_count():
		unlocked_level = level_id + 1
	save_progress()


func get_stars(level_id: int) -> int:
	return int(level_stars.get(str(level_id), 0))


func get_ui_theme() -> Theme:
	if _cached_theme != null:
		return _cached_theme

	var t := Theme.new()
	var sys_font := SystemFont.new()
	sys_font.font_names = PackedStringArray([
		"Microsoft YaHei",
		"PingFang SC",
		"Noto Sans CJK SC",
		"SimHei",
		"sans-serif",
	])
	t.default_font = sys_font
	t.default_font_size = 20

	var btn_normal := StyleBoxFlat.new()
	btn_normal.bg_color = Color(0.45, 0.27, 0.12, 0.95)
	btn_normal.border_color = Color(0.88, 0.72, 0.36, 1.0)
	btn_normal.set_border_width_all(2)
	btn_normal.set_corner_radius_all(12)
	btn_normal.content_margin_left = 14
	btn_normal.content_margin_right = 14
	btn_normal.content_margin_top = 8
	btn_normal.content_margin_bottom = 8

	var btn_hover := btn_normal.duplicate()
	btn_hover.bg_color = Color(0.56, 0.34, 0.15, 0.98)
	btn_hover.border_color = Color(1.0, 0.85, 0.45, 1.0)

	var btn_pressed := btn_normal.duplicate()
	btn_pressed.bg_color = Color(0.32, 0.18, 0.08, 1.0)

	var btn_disabled := btn_normal.duplicate()
	btn_disabled.bg_color = Color(0.25, 0.22, 0.20, 0.72)
	btn_disabled.border_color = Color(0.48, 0.44, 0.38, 0.7)

	t.set_stylebox("normal", "Button", btn_normal)
	t.set_stylebox("hover", "Button", btn_hover)
	t.set_stylebox("pressed", "Button", btn_pressed)
	t.set_stylebox("disabled", "Button", btn_disabled)
	t.set_color("font_color", "Button", Color(1.0, 0.96, 0.85))
	t.set_color("font_hover_color", "Button", Color(1.0, 1.0, 0.92))
	t.set_color("font_disabled_color", "Button", Color(0.7, 0.68, 0.64))

	var panel_box := StyleBoxFlat.new()
	panel_box.bg_color = Color(0.16, 0.11, 0.07, 0.90)
	panel_box.border_color = Color(0.82, 0.65, 0.32, 0.95)
	panel_box.set_border_width_all(2)
	panel_box.set_corner_radius_all(14)
	t.set_stylebox("panel", "PanelContainer", panel_box)

	t.set_color("font_color", "Label", Color(0.98, 0.95, 0.86))
	_cached_theme = t
	return _cached_theme


func make_atlas(tex_path: String, col: int, row: int, cols: int, rows: int) -> AtlasTexture:
	var tex := load(tex_path) as Texture2D
	var atlas := AtlasTexture.new()
	if tex == null:
		return atlas
	var w: int = tex.get_width() / maxi(1, cols)
	var h: int = tex.get_height() / maxi(1, rows)
	atlas.atlas = tex
	atlas.region = Rect2(col * w, row * h, w, h)
	return atlas


func make_house_icon(house_index: int, grey: bool = false) -> AtlasTexture:
	var path := "res://assets/images/btns/Houses_grey.png" if grey else "res://assets/images/btns/Houses_colored.png"
	return make_atlas(path, 0, clampi(house_index, 0, 17), 1, 18)


func apply_stage_frame(viewport_size: Vector2, stage: Control, left_orn: TextureRect = null, right_orn: TextureRect = null) -> void:
	if stage == null or viewport_size.y <= 1.0:
		return
	var s := minf(viewport_size.x / 1024.0, viewport_size.y / 768.0)
	stage.scale = Vector2(s, s)
	var stage_w := 1024.0 * s
	var stage_h := 768.0 * s
	var ox := (viewport_size.x - stage_w) * 0.5
	var oy := (viewport_size.y - stage_h) * 0.5
	stage.position = Vector2(ox, oy)
	if left_orn != null:
		left_orn.visible = ox > 4.0
		left_orn.position = Vector2(ox - 68.0 * s, oy)
		left_orn.size = Vector2(68.0 * s, stage_h)
	if right_orn != null:
		right_orn.visible = ox > 4.0
		right_orn.position = Vector2(ox + stage_w, oy)
		right_orn.size = Vector2(68.0 * s, stage_h)
