extends SceneTree
## Boots the real main scene and drives it like a player would.
##
##   godot --headless --path . -s res://tools/smoke_test.gd
##
## Steps: open the nation picker, choose via a map click, start, run time,
## select a province, switch map mode, quicksave, quickload. Fails on any
## engine/script error or on a state that does not match expectations.

const MAIN_SCENE: String = "res://scenes/main.tscn"


class ErrorCounter:
	extends Logger
	var messages: PackedStringArray = PackedStringArray()
	var _mutex: Mutex = Mutex.new()

	func _log_error(function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		if error_type == ERROR_TYPE_WARNING:
			return
		_mutex.lock()
		messages.append("%s (%s:%d %s)" % [rationale if not rationale.is_empty() else code, file, line, function])
		_mutex.unlock()


var _counter := ErrorCounter.new()
var _main: Node
var _frame: int = 0
var _failures: PackedStringArray = PackedStringArray()
var _saved_date: String = ""


func _initialize() -> void:
	OS.add_logger(_counter)
	# Keep the player's real quicksave out of the test.
	var backup: String = SaveGame.quicksave_path() + ".smoke-backup"
	if FileAccess.file_exists(SaveGame.quicksave_path()):
		DirAccess.rename_absolute(SaveGame.quicksave_path(), backup)
	_main = (load(MAIN_SCENE) as PackedScene).instantiate()
	root.add_child(_main)


func _process(_delta: float) -> bool:
	_frame += 1
	match _frame:
		3:
			var session: GameSession = _main.get("_session")
			_check(session != null, "session created")
			_check((_main.get("_picker") as Control).visible, "picker shown at start")
			var camera: MapCamera = _main.get("_camera")
			# Click Venice on the map while the picker is open.
			camera.clicked.emit(session.world().get_province("venezia").site)
			var picker: NationPicker = _main.get("_picker")
			_check(picker.chosen_tag() == "VEN", "map click chooses the owner nation")
			picker.start_requested.emit(picker.chosen_tag())
			_check(bool(_main.get("_playing")), "game started")
			_check(session.player_tag == "VEN", "player is Venice")
			_check(_main.get("_map").get("selected_id") == "venezia", "capital selected on start")
		4:
			var time: TimeController = _main.get("_time")
			time.toggle_pause()
			time.speed = TimeController.MAX_SPEED
		40:
			var session: GameSession = _main.get("_session")
			_check(session.simulation.date.is_before(GameDate.new(1444, 1, 2)) == false, "time advanced")
			var camera: MapCamera = _main.get("_camera")
			camera.clicked.emit(session.world().get_province("firenze").site)
			_check(_main.get("_map").get("selected_id") == "firenze", "map click selects a province")
			_check((_main.get("_panel") as ProvincePanel).province_id() == "firenze", "panel shows Firenze")
			camera.hovered.emit(session.world().get_province("roma").site)
			_check(_main.get("_map").get("hovered_id") == "roma", "hover tracks province")
			_main.call("_set_map_mode", MapView.Mode.DEVELOPMENT)
			_check((_main.get("_legend") as Control).visible, "legend shown in development mode")
		41:
			var time: TimeController = _main.get("_time")
			time.toggle_pause()
			_main.call("_quicksave")
			var session: GameSession = _main.get("_session")
			_saved_date = session.simulation.date.to_iso()
			_check(FileAccess.file_exists(SaveGame.quicksave_path()), "quicksave written")
		42:
			var session: GameSession = _main.get("_session")
			session.simulation.advance_days(100)
			_main.call("_quickload")
			var reloaded: GameSession = _main.get("_session")
			_check(reloaded != session, "load replaces the session")
			_check(reloaded.simulation.date.to_iso() == _saved_date, "loaded date matches save (%s)" % _saved_date)
		45:
			return _finish()
	return false


func _check(condition: bool, label: String) -> void:
	print(("  ok    " if condition else "  FAIL  ") + label)
	if not condition:
		_failures.append(label)


func _finish() -> bool:
	DirAccess.remove_absolute(SaveGame.quicksave_path())
	var backup: String = SaveGame.quicksave_path() + ".smoke-backup"
	if FileAccess.file_exists(backup):
		DirAccess.rename_absolute(backup, SaveGame.quicksave_path())
	OS.remove_logger(_counter)
	for message: String in _counter.messages:
		_failures.append("engine error: " + message)
		print("  FAIL  engine error: " + message)
	print("smoke test: %s" % ("passed" if _failures.is_empty() else "%d problem(s)" % _failures.size()))
	quit(0 if _failures.is_empty() else 1)
	return true
