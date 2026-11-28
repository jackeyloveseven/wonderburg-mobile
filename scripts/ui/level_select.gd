extends Control

const CHAPTER_PIN_POSITIONS := [
	Vector2(180, 480),
	Vector2(335, 390),
	Vector2(475, 290),
	Vector2(625, 250),
	Vector2(760, 355),
	Vector2(875, 465),
]

var current_chapter_id: int = 1
var selected_level_id: int = 1
var _pin_buttons: Array[TextureButton] = []
var _pin_glows: Array[Sprite2D] = []
var _chapter_btns: Array[Button] = []
var _pulse_t: float = 0.0

@onready var _stage: Control = $Stage
@onready var _left_orn: TextureRect = $LeftOrn
@onready var _right_orn: TextureRect = $RightOrn
@onready var _chapter_bar: HBoxContainer = $Stage/ChapterBar
@onready var _pins_layer: Control = $Stage/PinsLayer
@onready var _info_title: Label = $Stage/InfoPanel/Title
@onready var _info_desc: Label = $Stage/InfoPanel/Desc
@onready var _info_stars: Label = $Stage/InfoPanel/Stars
@onready var _enter_btn: TextureButton = $Stage/EnterBtn


func _ready() -> void:
	theme = GameState.get_ui_theme()
	AudioManager.play_bgm("res://assets/music/Menu.ogg")
	selected_level_id = GameState.unlocked_level
	current_chapter_id = int(LevelCatalog.get_level(selected_level_id).get("chapter", 1))
	resized.connect(_on_resized)
	_on_resized()
	_build_chapter_bar()
	_build_map_pins()
	_refresh_selection()


func _on_resized() -> void:
	GameState.apply_stage_frame(size, _stage, _left_orn, _right_orn)


func _process(delta: float) -> void:
	_pulse_t += delta * 4.0
	for g in _pin_glows:
		if g.visible:
			g.frame = int(_pulse_t) % 3


func _build_chapter_bar() -> void:
	for child in _chapter_bar.get_children():
		child.queue_free()
	_chapter_btns.clear()
	for ch in LevelCatalog.CHAPTERS:
		var ch_id := int(ch["id"])
		var btn := Button.new()
		btn.text = "%d.%s" % [ch_id, str(ch["short"])]
		btn.custom_minimum_size = Vector2(104, 38)
		btn.add_theme_font_size_override("font_size", 15)
		btn.pressed.connect(func() -> void:
			AudioManager.play_sfx("click")
			current_chapter_id = ch_id
			var ch_levels := LevelCatalog.get_chapter_levels(ch_id)
			if not ch_levels.is_empty():
				selected_level_id = int(ch_levels[0]["id"])
			_build_map_pins()
			_refresh_selection()
		)
		_chapter_bar.add_child(btn)
		_chapter_btns.append(btn)


func _build_map_pins() -> void:
	for child in _pins_layer.get_children():
		child.queue_free()
	_pin_buttons.clear()
	_pin_glows.clear()

	var ch_levels := LevelCatalog.get_chapter_levels(current_chapter_id)
	for i in range(ch_levels.size()):
		var lv: Dictionary = ch_levels[i]
		var lv_id := int(lv["id"])
		var pos: Vector2 = CHAPTER_PIN_POSITIONS[i % CHAPTER_PIN_POSITIONS.size()]
		var unlocked := lv_id <= GameState.unlocked_level

		var holder := Control.new()
		holder.position = pos - Vector2(36, 36)
		holder.size = Vector2(72, 72)

		var glow := Sprite2D.new()
		glow.texture = load("res://assets/images/interface/MapPoints_eff.png")
		glow.vframes = 3
		glow.position = Vector2(36, 36)
		glow.scale = Vector2(1.4, 1.4)
		glow.visible = false
		holder.add_child(glow)
		_pin_glows.append(glow)

		var pin := TextureButton.new()
		pin.custom_minimum_size = Vector2(64, 64)
		pin.position = Vector2(4, 4)
		pin.stretch_mode = TextureButton.STRETCH_KEEP_ASPECT_CENTERED
		pin.disabled = not unlocked
		pin.pressed.connect(func() -> void:
			AudioManager.play_sfx("click")
			selected_level_id = lv_id
			_refresh_selection()
		)
		holder.add_child(pin)
		_pin_buttons.append(pin)

		var tag := Label.new()
		tag.position = Vector2(-52, 58)
		tag.size = Vector2(176, 28)
		tag.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		var star_txt := " " + "★".repeat(GameState.get_stars(lv_id)) if GameState.get_stars(lv_id) > 0 else ""
		tag.text = "第 %d 关%s" % [lv_id, star_txt]
		tag.add_theme_font_size_override("font_size", 16)
		tag.add_theme_color_override("font_color", Color(1.0, 0.95, 0.78) if unlocked else Color(0.65, 0.62, 0.56))
		tag.add_theme_color_override("font_outline_color", Color(0.12, 0.06, 0.02))
		tag.add_theme_constant_override("outline_size", 5)
		tag.mouse_filter = Control.MOUSE_FILTER_IGNORE
		holder.add_child(tag)

		_pins_layer.add_child(holder)


func _refresh_selection() -> void:
	for i in range(_chapter_btns.size()):
		var ch_id := int(LevelCatalog.CHAPTERS[i]["id"])
		_chapter_btns[i].modulate = Color(1.0, 0.88, 0.45) if ch_id == current_chapter_id else Color(0.85, 0.80, 0.75)

	var ch_levels := LevelCatalog.get_chapter_levels(current_chapter_id)
	for i in range(ch_levels.size()):
		var lv_id := int(ch_levels[i]["id"])
		var unlocked := lv_id <= GameState.unlocked_level
		var is_sel := lv_id == selected_level_id
		var frame_idx := 3
		if unlocked:
			frame_idx = 1 if is_sel else 0
		var tex := GameState.make_atlas("res://assets/images/interface/MapPoints.png", 0, frame_idx, 1, 4)
		_pin_buttons[i].texture_normal = tex
		_pin_buttons[i].texture_disabled = tex
		_pin_glows[i].visible = is_sel

	var lv := LevelCatalog.get_level(selected_level_id)
	_info_title.text = str(lv["name"])
	var goal_texts: Array[String] = []
	for g in lv["goals"]:
		goal_texts.append("· " + str(g["label"]))
	_info_desc.text = str(lv["subtitle"]) + "\n" + "  ".join(goal_texts)
	var stars := GameState.get_stars(selected_level_id)
	_info_stars.text = "最高评价：%s" % ("★".repeat(stars) if stars > 0 else "尚未通关")
	_enter_btn.disabled = selected_level_id > GameState.unlocked_level


func _on_unlock_all_pressed() -> void:
	AudioManager.play_sfx("goal")
	GameState.unlocked_level = LevelCatalog.get_level_count()
	GameState.save_progress()
	_build_map_pins()
	_refresh_selection()


func _on_enter_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	GameState.current_level_id = selected_level_id
	get_tree().change_scene_to_file("res://scenes/game_level.tscn")


func _on_back_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	get_tree().change_scene_to_file("res://scenes/main_menu.tscn")
