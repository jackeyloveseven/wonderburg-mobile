extends Node

signal check_finished(has_update: bool, remote_version: String, notes: String, error_msg: String)
signal download_progress(bytes_downloaded: int, total_bytes: int)
signal update_applied(new_version: String)
signal update_failed(error_msg: String)

const BASE_VERSION := "0.3.0"
const MANIFEST_URL := "https://img.jackeylove.me/wonderburg-ota/manifest.json"
const OTA_DIR := "user://ota"
const PATCH_PATH := "user://ota/patch.pck"
const TMP_PATH := "user://ota/patch.tmp"
const VERSION_PATH := "user://ota/version.txt"

var _installed_version: String = BASE_VERSION
var _remote_version: String = ""
var _remote_pck_url: String = ""
var _remote_sha256: String = ""
var _remote_notes: String = ""

var _check_req: HTTPRequest
var _dl_req: HTTPRequest
var _is_downloading: bool = false


func _ready() -> void:
	DirAccess.make_dir_recursive_absolute(OTA_DIR)
	_load_installed_patch()

	_check_req = HTTPRequest.new()
	_check_req.timeout = 12.0
	add_child(_check_req)
	_check_req.request_completed.connect(_on_check_completed)

	_dl_req = HTTPRequest.new()
	_dl_req.timeout = 60.0
	add_child(_dl_req)
	_dl_req.request_completed.connect(_on_download_completed)


func _load_installed_patch() -> void:
	if not FileAccess.file_exists(VERSION_PATH) or not FileAccess.file_exists(PATCH_PATH):
		_installed_version = BASE_VERSION
		return
	var f := FileAccess.open(VERSION_PATH, FileAccess.READ)
	if f == null:
		return
	var stored_ver := f.get_as_text().strip_edges()
	if not stored_ver.is_empty() and not is_newer_version(BASE_VERSION, stored_ver):
		if ProjectSettings.load_resource_pack(PATCH_PATH, true):
			_installed_version = stored_ver
		else:
			_installed_version = BASE_VERSION
	else:
		_installed_version = BASE_VERSION


func get_current_version() -> String:
	return _installed_version


func is_newer_version(remote_ver: String, local_ver: String) -> bool:
	var r_parts := remote_ver.strip_edges().trim_prefix("v").split(".")
	var l_parts := local_ver.strip_edges().trim_prefix("v").split(".")
	var max_len := maxi(r_parts.size(), l_parts.size())
	for i in range(max_len):
		var rv := int(r_parts[i]) if i < r_parts.size() else 0
		var lv := int(l_parts[i]) if i < l_parts.size() else 0
		if rv > lv:
			return true
		elif rv < lv:
			return false
	return false


func check_for_update() -> void:
	if _check_req == null:
		return
	_check_req.cancel_request()
	var url := "%s?t=%d" % [MANIFEST_URL, int(Time.get_unix_time_from_system())]
	var err := _check_req.request(url)
	if err != OK:
		check_finished.emit(false, "", "", "网络请求初始化失败 (%d)" % err)


func _on_check_completed(result: int, response_code: int, _headers: PackedStringArray, body: PackedByteArray) -> void:
	if result != HTTPRequest.RESULT_SUCCESS or response_code < 200 or response_code >= 300:
		check_finished.emit(false, "", "", "检查更新失败 (HTTP %d)" % response_code)
		return
	var parsed = JSON.parse_string(body.get_string_from_utf8())
	if typeof(parsed) != TYPE_DICTIONARY:
		check_finished.emit(false, "", "", "更新清单格式无效")
		return

	_remote_version = str(parsed.get("version", "")).strip_edges()
	_remote_pck_url = str(parsed.get("pck_url", "")).strip_edges()
	_remote_sha256 = str(parsed.get("sha256", "")).strip_edges().to_lower()
	_remote_notes = str(parsed.get("notes", ""))

	var has_update := not _remote_version.is_empty() and not _remote_pck_url.is_empty() and is_newer_version(_remote_version, _installed_version)
	check_finished.emit(has_update, _remote_version, _remote_notes, "")


func download_and_apply_update() -> void:
	if _is_downloading or _remote_pck_url.is_empty():
		return
	_is_downloading = true
	if FileAccess.file_exists(TMP_PATH):
		DirAccess.remove_absolute(TMP_PATH)
	_dl_req.download_file = TMP_PATH
	var err := _dl_req.request(_remote_pck_url)
	if err != OK:
		_is_downloading = false
		update_failed.emit("下载请求失败 (%d)" % err)


func _process(_delta: float) -> void:
	if _is_downloading and _dl_req != null:
		download_progress.emit(_dl_req.get_downloaded_bytes(), _dl_req.get_body_size())


func _on_download_completed(result: int, response_code: int, _headers: PackedStringArray, _body: PackedByteArray) -> void:
	_is_downloading = false
	if result != HTTPRequest.RESULT_SUCCESS or response_code < 200 or response_code >= 300:
		update_failed.emit("补丁下载失败 (HTTP %d)" % response_code)
		return
	if not FileAccess.file_exists(TMP_PATH):
		update_failed.emit("补丁文件写入失败")
		return

	if not _remote_sha256.is_empty():
		var actual := FileAccess.get_sha256(TMP_PATH).to_lower()
		if actual != _remote_sha256:
			DirAccess.remove_absolute(TMP_PATH)
			update_failed.emit("补丁校验失败 (SHA-256 不匹配)")
			return

	if FileAccess.file_exists(PATCH_PATH):
		DirAccess.remove_absolute(PATCH_PATH)
	var copy_err := DirAccess.rename_absolute(TMP_PATH, PATCH_PATH)
	if copy_err != OK:
		update_failed.emit("替换补丁文件失败 (%d)" % copy_err)
		return

	var vf := FileAccess.open(VERSION_PATH, FileAccess.WRITE)
	if vf != null:
		vf.store_string(_remote_version)
		vf.close()

	if ProjectSettings.load_resource_pack(PATCH_PATH, true):
		_installed_version = _remote_version
		update_applied.emit(_remote_version)
	else:
		update_failed.emit("加载热更新包失败")
