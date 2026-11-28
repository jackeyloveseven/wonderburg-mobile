extends Control

const LOGO_P4_PATH := "res://assets/images/interface/MenuLogo_p4.png"
const LOGO_TM_PATH := "res://assets/images/interface/MenuLogo_tm.png"
const SMOKE_PATH := "res://assets/images/effects/Smoke.png"
const STAR_PATH := "res://assets/images/effects/GUIWhiteStar.png"

var _dragon_body_frame: float = 0.0
var _dragon_wait: float = 0.6
var _dragon_snorted: bool = false
var _dragon_eye_frame: float = 0.0
var _hovering_btn: bool = false
var _sway_t: float = 0.0
var _logo_t: float = 0.0
var _smoke_spawn_t: float = 0.0
var _trail_cd: float = 0.0
var _silent_check: bool = true

var _logo_items: Array[Dictionary] = []
var _smoke_particles: Array[Dictionary] = []
var _trail_stars: Array[Dictionary] = []

@onready var _stage: Control = $Stage
@onready var _left_orn: TextureRect = $LeftOrn
@onready var _right_orn: TextureRect = $RightOrn
@onready var _dragon_body: Sprite2D = $Stage/DragonLayer/DragonBody
@onready var _dragon_eye: Sprite2D = $Stage/DragonLayer/DragonEye
@onready var _dragon_smoke_layer: Node2D = $Stage/DragonLayer/DragonSmokeLayer
@onready var _smoke_layer: Node2D = $Stage/SmokeLayer
@onready var _canopy: TextureRect = $Stage/Canopy
@onready var _logo_layer: Node2D = $Stage/LogoLayer
@onready var _trail_layer: Node2D = $Stage/TrailLayer
@onready var _play_btn: TextureButton = $Stage/PlayBtn
@onready var _levels_btn: TextureButton = $Stage/LevelsBtn
@onready var _mode_btn: TextureButton = $Stage/ModeBtn
@onready var _audio_btn: TextureButton = $Stage/AudioBtn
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
	_build_wonderburg_logo()
	_bind_roadmark_hover()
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


func _build_wonderburg_logo() -> void:
	var logo_tex := load(LOGO_P4_PATH) as Texture2D
	var tm_tex := load(LOGO_TM_PATH) as Texture2D
	var pts: Array = MetaDB.get_slice(0x1be)
	if pts.is_empty():
		pts = [
			Vector2(150, 26), Vector2(250, 26), Vector2(313, 19), Vector2(370, 42),
			Vector2(434, 34), Vector2(493, 14), Vector2(595, 14), Vector2(679, 34),
			Vector2(742, 10), Vector2(828, 32), Vector2(910, 48),
		]
	var offset := MetaDB.get_fpoint(0x3f)
	if offset == Vector2.ZERO:
		offset = Vector2(-20, 0)
	for i in range(pts.size()):
		var p: Vector2 = pts[i] + offset + Vector2(0, 38)
		var spr := Sprite2D.new()
		spr.position = p
		if i < 10:
			spr.texture = logo_tex
			spr.vframes = 10
			spr.frame = i
		else:
			spr.texture = tm_tex
		_logo_layer.add_child(spr)
		_logo_items.append({
			"node": spr,
			"base_pos": p,
			"phase": randf_range(0.0, TAU),
			"speed": randf_range(1.6, 2.3),
		})


func _bind_roadmark_hover() -> void:
	var btns: Array[TextureButton] = [_play_btn, _levels_btn, _mode_btn, _audio_btn]
	for b in btns:
		if b == null:
			continue
		var lbl := b.get_node_or_null("Label") as Label
		b.mouse_entered.connect(func() -> void:
			_hovering_btn = true
			if lbl != null:
				lbl.add_theme_color_override("font_color", Color(1.0, 1.0, 0.0, 1.0))
			b.scale = Vector2(1.03, 1.03)
		)
		b.mouse_exited.connect(func() -> void:
			_hovering_btn = false
			if lbl != null:
				lbl.add_theme_color_override("font_color", Color(0.99, 0.94, 0.78, 1.0))
			b.scale = Vector2(1.0, 1.0)
		)


func _on_resized() -> void:
	GameState.apply_stage_frame(size, _stage, _left_orn, _right_orn)


func _process(delta: float) -> void:
	_sway_t += delta
	_logo_t += delta
	if _canopy != null:
		# C++ 0x00458140: sin(t * 0.02 * 60) * 0.05 rad around (146, 94)
		_canopy.rotation = sin(_sway_t * 1.2) * 0.032

	for item in _logo_items:
		var spr: Sprite2D = item["node"]
		var bp: Vector2 = item["base_pos"]
		var ph: float = float(item["phase"])
		var sp: float = float(item["speed"])
		spr.position.y = bp.y + sin(_logo_t * sp + ph) * 3.8
		spr.rotation = cos(_logo_t * sp * 0.85 + ph) * 0.035

	_update_dragon(delta)
	_update_smoke(delta)
	_update_mouse_trail(delta)


func _update_dragon(delta: float) -> void:
	if _dragon_body == null or _dragon_eye == null:
		return
	# 0x00458210: 0.09 frames per tick (~5.4 fps)
	if _dragon_wait > 0.0:
		_dragon_wait -= delta
	else:
		_dragon_body_frame += delta * 5.4
		var fr: int = int(_dragon_body_frame)
		if fr == 4 and not _dragon_snorted:
			_dragon_snorted = true
			_dragon_wait = 1.6
			_spawn_smoke(_dragon_smoke_layer, Vector2(360, 465), Vector2(18, -28), 0.7)
		elif fr >= 8:
			_dragon_body_frame = 0.0
			_dragon_snorted = false
			_dragon_wait = randf_range(1.6, 2.4)
		_dragon_body.frame = clampi(int(_dragon_body_frame), 0, 7)

	# Dragon eye: open to frame 4 on hover, blink closed otherwise
	if _hovering_btn:
		if _dragon_eye_frame < 4.0:
			_dragon_eye_frame = minf(4.0, _dragon_eye_frame + delta * 12.0)
	elif _dragon_eye_frame > 0.0:
		_dragon_eye_frame += delta * 12.0
		if _dragon_eye_frame >= 8.0:
			_dragon_eye_frame = 0.0
	_dragon_eye.frame = clampi(int(_dragon_eye_frame), 0, 7)


func _update_smoke(delta: float) -> void:
	_smoke_spawn_t += delta
	if _smoke_spawn_t >= 0.55:
		_smoke_spawn_t = 0.0
		_spawn_smoke(_smoke_layer, Vector2(455, 250), Vector2(randf_range(-8, 12), randf_range(-34, -24)), 0.45)

	for i in range(_smoke_particles.size() - 1, -1, -1):
		var p: Dictionary = _smoke_particles[i]
		var spr: Sprite2D = p["node"]
		p["life"] = float(p["life"]) + delta
		var t: float = float(p["life"]) / float(p["max_life"])
		if t >= 1.0:
			spr.queue_free()
			_smoke_particles.remove_at(i)
		else:
			spr.position += (p["vel"] as Vector2) * delta
			var sc: float = float(p["base_scale"]) * (0.6 + t * 0.9)
			spr.scale = Vector2(sc, sc)
			spr.modulate.a = (1.0 - t) * 0.65


func _spawn_smoke(parent: Node2D, pos: Vector2, vel: Vector2, base_scale: float) -> void:
	if parent == null:
		return
	var spr := Sprite2D.new()
	spr.texture = load(SMOKE_PATH) as Texture2D
	spr.position = pos
	spr.scale = Vector2(base_scale * 0.6, base_scale * 0.6)
	spr.modulate = Color(1, 1, 1, 0.65)
	parent.add_child(spr)
	_smoke_particles.append({
		"node": spr,
		"vel": vel,
		"life": 0.0,
		"max_life": randf_range(1.6, 2.3),
		"base_scale": base_scale,
	})


func _update_mouse_trail(delta: float) -> void:
	_trail_cd -= delta
	if _trail_cd <= 0.0:
		var mpos := _stage.get_local_mouse_position()
		if Rect2(0, 0, 1024, 768).has_point(mpos) and Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
			_trail_cd = 0.045
			var star := Sprite2D.new()
			star.texture = load(STAR_PATH) as Texture2D
			star.position = mpos + Vector2(randf_range(-6, 6), randf_range(-6, 6))
			star.scale = Vector2(0.45, 0.45)
			_trail_layer.add_child(star)
			_trail_stars.append({"node": star, "life": 0.0})

	for i in range(_trail_stars.size() - 1, -1, -1):
		var st: Dictionary = _trail_stars[i]
		var spr: Sprite2D = st["node"]
		st["life"] = float(st["life"]) + delta
		var t: float = float(st["life"]) / 0.45
		if t >= 1.0:
			spr.queue_free()
			_trail_stars.remove_at(i)
		else:
			spr.position.y += delta * 24.0
			spr.rotation += delta * 3.0
			spr.modulate.a = 1.0 - t


func _refresh_labels() -> void:
	if _play_label != null:
		_play_label.text = "开始第 %d 关" % GameState.unlocked_level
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
			_mode_medallion.texture_normal = load("res://assets/images/interface/UntimedButton_normal.png") as Texture2D
			_mode_medallion.texture_hover = load("res://assets/images/interface/UntimedButton_over.png") as Texture2D
			_mode_medallion.texture_pressed = load("res://assets/images/interface/UntimedButton_down.png") as Texture2D
		else:
			_mode_medallion.texture_normal = load("res://assets/images/interface/TimeButton_normal.png") as Texture2D
			_mode_medallion.texture_hover = load("res://assets/images/interface/TimeButton_over.png") as Texture2D
			_mode_medallion.texture_pressed = load("res://assets/images/interface/TimeButton_down.png") as Texture2D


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
