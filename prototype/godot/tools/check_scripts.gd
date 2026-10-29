extends SceneTree
## Compiles every GDScript under res://src, res://tests and res://tools.
##
##   godot --headless --path . -s res://tools/check_scripts.gd
##
## Catches parse errors and typing violations (untyped declarations are
## errors in project.godot) in scripts that no unit test loads, such as UI.

const ROOTS: PackedStringArray = ["res://src", "res://tests", "res://tools"]


class ErrorCounter:
	extends Logger
	var count: int = 0
	var _mutex: Mutex = Mutex.new()

	func _log_error(_function: String, _file: String, _line: int, _code: String, _rationale: String, _editor_notify: bool, error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		if error_type == ERROR_TYPE_WARNING:
			return
		_mutex.lock()
		count += 1
		_mutex.unlock()


func _initialize() -> void:
	var counter := ErrorCounter.new()
	OS.add_logger(counter)
	var scripts: PackedStringArray = PackedStringArray()
	for root: String in ROOTS:
		_collect(root, scripts)
	var broken: int = 0
	# Reloading the running script with CACHE_MODE_IGNORE corrupts the VM; it is
	# already compiled (and checked) by the fact that it is running.
	var own_path: String = (get_script() as Script).resource_path
	for path: String in scripts:
		if path == own_path:
			continue
		var before: int = counter.count
		var script: GDScript = ResourceLoader.load(path, "GDScript", ResourceLoader.CACHE_MODE_IGNORE) as GDScript
		if script == null or counter.count > before:
			broken += 1
			print("FAIL  " + path)
	OS.remove_logger(counter)
	print("%d scripts checked, %d failed" % [scripts.size(), broken])
	quit(0 if broken == 0 else 1)


func _collect(dir: String, into: PackedStringArray) -> void:
	for file: String in DirAccess.get_files_at(dir):
		if file.ends_with(".gd"):
			into.append(dir.path_join(file))
	for sub: String in DirAccess.get_directories_at(dir):
		_collect(dir.path_join(sub), into)
