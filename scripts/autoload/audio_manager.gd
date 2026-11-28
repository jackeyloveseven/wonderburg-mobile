extends Node

const SFX_PATHS := {
	"click": "res://assets/sounds/UIClick.ogg",
	"blocked": "res://assets/sounds/UIClickButtonBlocked.ogg",
	"slot": "res://assets/sounds/SlotClick.ogg",
	"build_start": "res://assets/sounds/HouseBuilding.ogg",
	"build_ready": "res://assets/sounds/HouseBuildingReady.ogg",
	"upgrade_start": "res://assets/sounds/HouseUpgrade.ogg",
	"upgrade_ready": "res://assets/sounds/HouseUpgradeReady.ogg",
	"repair_start": "res://assets/sounds/HouseRepairing.ogg",
	"repair_ready": "res://assets/sounds/HouseRepairUncurseReady.ogg",
	"demolish_start": "res://assets/sounds/HouseDestruction.ogg",
	"demolish_ready": "res://assets/sounds/HouseDestructionReady.ogg",
	"bought": "res://assets/sounds/HouseBought_Player.ogg",
	"sold": "res://assets/sounds/HouseSold_Player.ogg",
	"breakage": "res://assets/sounds/HouseBreakage.ogg",
	"rent": "res://assets/sounds/RentGetting.ogg",
	"rent_premium": "res://assets/sounds/RentPremiumGetting.ogg",
	"goal": "res://assets/sounds/GoalExecution.ogg",
	"order_materials": "res://assets/sounds/OrderMaterials.ogg",
	"order_workers": "res://assets/sounds/OrderWorkers.ogg",
	"order_blueprint": "res://assets/sounds/OrderBlueprint.ogg",
	"spell_speed": "res://assets/sounds/SpellSpeed.ogg",
	"spell_euphoria": "res://assets/sounds/SpellEuphoria.ogg",
	"win": "res://assets/sounds/UILevelCompleted.ogg",
	"lose": "res://assets/sounds/UILevelFailed.ogg",
	"hit_man": "res://assets/sounds/HitInMan.ogg",
	"hit_woman": "res://assets/sounds/HitInWoman.ogg",
	"hit_kid": "res://assets/sounds/HitInKid.ogg",
	"order_ready": "res://assets/sounds/OrderReady.ogg",
	"customer_call": "res://assets/sounds/HouseCustomerCall.ogg",
	"for_sale_player": "res://assets/sounds/HouseForSale_Player.ogg",
}

var _bgm_player: AudioStreamPlayer
var _sfx_players: Array[AudioStreamPlayer] = []
var _sfx_cache: Dictionary = {}
var _current_bgm_path: String = ""


func _ready() -> void:
	_bgm_player = AudioStreamPlayer.new()
	_bgm_player.bus = "Master"
	_bgm_player.volume_db = -6.0
	add_child(_bgm_player)

	for i in range(8):
		var p := AudioStreamPlayer.new()
		p.bus = "Master"
		p.volume_db = -2.0
		add_child(p)
		_sfx_players.append(p)


func play_bgm(path: String) -> void:
	_current_bgm_path = path
	if not GameState.music_enabled:
		_bgm_player.stop()
		return
	if path.is_empty():
		return
	if _bgm_player.playing and _bgm_player.stream != null and _bgm_player.stream.resource_path == path:
		return
	var stream := load(path) as AudioStream
	if stream == null:
		return
	if stream is AudioStreamOggVorbis:
		stream.loop = true
	_bgm_player.stream = stream
	_bgm_player.play()


func stop_bgm() -> void:
	_bgm_player.stop()


func refresh_music_state() -> void:
	if GameState.music_enabled:
		if not _current_bgm_path.is_empty():
			play_bgm(_current_bgm_path)
	else:
		stop_bgm()


func play_sfx(sfx_name: String) -> void:
	if not GameState.sound_enabled:
		return
	var path: String = SFX_PATHS.get(sfx_name, "")
	if path.is_empty():
		return
	var stream: AudioStream = _sfx_cache.get(path, null)
	if stream == null:
		stream = load(path)
		if stream == null:
			return
		_sfx_cache[path] = stream
	for p in _sfx_players:
		if not p.playing:
			p.stream = stream
			p.play()
			return
	_sfx_players[0].stream = stream
	_sfx_players[0].play()
