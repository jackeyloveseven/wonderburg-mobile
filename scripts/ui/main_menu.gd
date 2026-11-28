extends Control

var _dragon_timer: float = 0.0
var _eye_timer: float = 0.0
var _sway_t: float = 0.0
var _silent_check: bool = true

@onready var _stage: Control = $Stage
@onready var _left_orn: TextureRect = $LeftOrn
@onready var _right_orn: TextureRect = $RightOrn
@onready var _dragon_body: Sprite2D = $Stage/DragonBody
@onready var _dragon_eye: Sprite2D = $Stage/DragonEye
@onready var _canopy: TextureRect = $Stage/Canopy
@onready var _play_label: Label = $Stage/PlayBtn/Label
@onready var _mode_label: Label = $Stage/ModeBtn/Label
@onready var _audio_label: Label = $Stage/AudioBtn/Label
@onready var _mode_medallion: TextureButton = $Stage/ModeMedallion
@onready var _ota_btn_label: Label = $Stage/OtaBtn/Label
@onready var _ota_modal: Control = $Stage/OtaModal
@onready var _ota_status: Label = $Stage/OtaModal/StatusLabel
@onready var _ota_progress: TextureProgressBar = $Stage/OtaModal/ProgressBar
@onready var _ota_action_btn: TextureButton = $Stage/OtaModal/ActionBtn


func _ready() -> void:
	theme = GameState.get_ui_theme()
	AudioManager.play_bgm("res://assets/music/Menu.ogg")
	resized.connect(_on_resized)
	_on_resized()
	_refresh_labels()

	OtaManager.check_finished.connect(_on_ota_check_finished)
	OtaManager.download_progress.connect(_on_ota_download_progress)
	OtaManager.update_applied.connect(_on_ota_update_applied)
	OtaManager.update_failed.connect(_on_ota_update_failed)
	_silent_check = true
	OtaManager.check_for_update()

	for i in range(4):
		var bf := AmbientButterfly.new()
		_stage.add_child(bf)
		bf.setup(Rect2(60, 140, 880, 480))


func _on_resized() -> void:
	GameState.apply_stage_frame(size, _stage, _left_orn, _right_orn)


func _process(delta: float) -> void:
	if _dragon_body != null:
		_dragon_timer += delta * 6.0
		_dragon_body.frame = int(_dragon_timer) % 8
	if _dragon_eye != null:
		_eye_timer += delta * 4.0
		_dragon_eye.frame = int(_eye_timer) % 8
	if _canopy != null:
		_sway_t += delta * 1.4
		_canopy.position.y = sin(_sway_t) * 3.0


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
	if _ota_btn_label != null:
		_ota_btn_label.text = "v%s 检查更新" % OtaManager.get_current_version()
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


func _on_ota_btn_pressed() -> void:
	AudioManager.play_sfx("click")
	_silent_check = false
	_ota_modal.visible = true
	_ota_progress.visible = false
	_ota_action_btn.visible = false
	_ota_status.text = "当前版本：v%s\n正在连接 Cloudflare R2 检查更新..." % OtaManager.get_current_version()
	OtaManager.check_for_update()


func _on_ota_check_finished(has_update: bool, remote_ver: String, notes: String, err_msg: String) -> void:
	if not err_msg.is_empty():
		if not _silent_check:
			_ota_status.text = err_msg
			_ota_action_btn.visible = false
		return
	if has_update:
		_ota_modal.visible = true
		_ota_progress.visible = false
		_ota_action_btn.visible = true
		_ota_action_btn.disabled = false
		_ota_status.text = "发现新版本 v%s！\n%s" % [remote_ver, notes]
	elif not _silent_check:
		_ota_status.text = "当前已是最新版本 (v%s)" % OtaManager.get_current_version()
		_ota_action_btn.visible = false


func _on_ota_action_pressed() -> void:
	AudioManager.play_sfx("click")
	_ota_action_btn.disabled = true
	_ota_progress.visible = true
	_ota_progress.value = 0.0
	_ota_status.text = "正在下载热更新补丁..."
	OtaManager.download_and_apply_update()


func _on_ota_download_progress(bytes_downloaded: int, total_bytes: int) -> void:
	if total_bytes > 0:
		_ota_progress.value = clampf(float(bytes_downloaded) / float(total_bytes), 0.0, 1.0)


func _on_ota_update_applied(new_version: String) -> void:
	AudioManager.play_sfx("goal")
	_ota_status.text = "热更新 v%s 完成！正在刷新界面..." % new_version
	await get_tree().create_timer(0.8).timeout
	get_tree().reload_current_scene()


func _on_ota_update_failed(err_msg: String) -> void:
	AudioManager.play_sfx("blocked")
	_ota_progress.visible = false
	_ota_action_btn.disabled = false
	_ota_status.text = "更新失败：%s" % err_msg


func _on_ota_close_pressed() -> void:
	AudioManager.play_sfx("click")
	_ota_modal.visible = false
