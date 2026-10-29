extends SceneTree
## Headless test runner.
##
##   godot --headless --path . -s res://tests/run_tests.gd [-- --filter=<text>]
##
## Runs every test_* method of every res://tests/unit/test_*.gd script.
## Any engine or script error logged while a test runs fails that test, so a
## crash inside a test cannot be mistaken for a pass. Exit code 0 = all passed.

const TEST_DIR: String = "res://tests/unit"


class ErrorCounter:
	extends Logger
	var messages: PackedStringArray = PackedStringArray()
	var _mutex: Mutex = Mutex.new()

	func _log_error(function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		if error_type == ERROR_TYPE_WARNING:
			return
		var text: String = rationale if not rationale.is_empty() else code
		_mutex.lock()
		messages.append("%s (%s:%d in %s)" % [text, file, line, function])
		_mutex.unlock()

	func take() -> PackedStringArray:
		_mutex.lock()
		var copy: PackedStringArray = messages.duplicate()
		messages.clear()
		_mutex.unlock()
		return copy


func _initialize() -> void:
	var filter: String = ""
	for arg: String in OS.get_cmdline_user_args():
		if arg.begins_with("--filter="):
			filter = arg.trim_prefix("--filter=")

	var counter := ErrorCounter.new()
	OS.add_logger(counter)

	var files: PackedStringArray = DirAccess.get_files_at(TEST_DIR)
	files.sort()
	var passed: int = 0
	var failed: int = 0
	var assertions: int = 0
	var started_ms: int = Time.get_ticks_msec()

	for file: String in files:
		if not (file.begins_with("test_") and file.ends_with(".gd")):
			continue
		var path: String = TEST_DIR.path_join(file)
		var script: GDScript = load(path) as GDScript
		if script == null or not script.can_instantiate():
			print("FAIL  %s: script does not compile" % path)
			counter.take()
			failed += 1
			continue
		print(file.get_basename())
		for method: Dictionary in script.get_script_method_list():
			var name: String = method["name"]
			if not name.begins_with("test_"):
				continue
			if not filter.is_empty() and not (file + ":" + name).contains(filter):
				continue
			var test: TestCase = script.new() as TestCase
			if test == null:
				print("  FAIL  %s: does not extend TestCase" % name)
				failed += 1
				break
			counter.take()
			test.before_each()
			test.call(name)
			test.after_each()
			var problems: PackedStringArray = test.failures.duplicate()
			for logged: String in counter.take():
				problems.append("engine error: " + logged)
			assertions += test.assertion_count
			if test.assertion_count == 0 and problems.is_empty():
				problems.append("test made no assertions")
			if problems.is_empty():
				passed += 1
				print("  ok    %s" % name)
			else:
				failed += 1
				print("  FAIL  %s" % name)
				for problem: String in problems:
					print("        - " + problem)

	OS.remove_logger(counter)
	print("\n%d passed, %d failed, %d assertions in %d ms" % [passed, failed, assertions, Time.get_ticks_msec() - started_ms])
	quit(0 if failed == 0 and passed > 0 else 1)
