extends Control

var _dragon_timer: float = 0.0

@onready var _stage: Control = $Stage
@onready var _left_orn: TextureRect = $LeftOrn
@onready var _right_orn: TextureRect = $RightOrn
@onready var _dragon_body: Sprite2D = $Stage/DragonBody
@onready var _play_label: Label = $Stage/PlayBtn/Label
@onready var _mode_label: Label = $Stage/ModeBtn/Label
@onready var _audio_label: Label = $Stage/AudioBtn/Label
@onready var _mode_medallion: TextureButton = $Stage/ModeMedallion


func _ready() -> void:
	theme = GameState.get_ui_theme()
	AudioManager.play_bgm("res://assets/music/Menu.ogg")
	resized.connect(_on_resized)
	_on_resized()
	_refresh_labels()


func _on_resized() -> void:
	GameState.apply_stage_frame(size, _stage, _left_orn, _right_orn)


func _process(delta: float) -> void:
	if _dragon_body != null:
		_dragon_timer += delta * 6.0
		_dragon_body.frame = int(_dragon_timer) % 8


func _refresh_labels() -> void:
	if _play_label != null:
		_play_label.text = "进入游戏（第 %d 关）" % GameState.unlocked_level
	if _mode_label != null:
		_mode_label.text = "休闲模式" if GameState.relaxed_mode else "限时模式"
	if _audio_label != null:
		if GameState.music_enabled and GameState.sound_enabled:
			_audio_label.text = "声音：全开"
		elif GameState.sound_enabled:
			_audio_label.text = "仅开音效"
		else:
			_audio_label.text = "声音：关"
	if _mode_medallion != null:
		if GameState.relaxed_mode:
			_mode_medallion.texture_normal = load("res://assets/images/interface/UntimedButton_normal.png")
			_mode_medallion.texture_hover = load("res://assets/images/interface/UntimedButton_over.png")
			_mode_medallion.texture_pressed = load("res://assets/images/interface/UntimedButton_down.png")
		else:
			_mode_medallion.texture_normal = load("res://assets/images/interface/TimeButton_normal.png")
			_mode_medallion.texture_hover = load("res://assets/images/interface/TimeButton_over.png")
			_mode_medallion.texture_pressed = load("res://assets/images/interface/TimeButton_down.png")


func _on_play_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	GameState.current_level_id = GameState.unlocked_level
	get_tree().change_scene_to_file("res://scenes/game_level.tscn")


func _on_levels_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	get_tree().change_scene_to_file("res://scenes/level_select.tscn")


func _on_mode_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	GameState.relaxed_mode = not GameState.relaxed_mode
	GameState.save_progress()
	_refresh_labels()


func _on_audio_btn_pressed() -> void:
	if GameState.music_enabled and GameState.sound_enabled:
		GameState.music_enabled = false
	elif GameState.sound_enabled:
		GameState.sound_enabled = false
	else:
		GameState.music_enabled = true
		GameState.sound_enabled = true
	GameState.save_progress()
	AudioManager.refresh_music_state()
	AudioManager.play_sfx("click")
	_refresh_labels()
