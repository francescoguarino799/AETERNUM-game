extends SceneTree
## Renders the main screens to PNG files (needs a window, not --headless).
##
##   godot --path . -s res://tools/capture_screenshots.gd -- --out=<dir>
##
## Useful for pull requests that change the interface.

const MAIN_SCENE: String = "res://scenes/main.tscn"

var _main: Node
var _frame: int = 0
var _out: String = "user://screenshots"


func _initialize() -> void:
	for arg: String in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			_out = arg.trim_prefix("--out=")
	DirAccess.make_dir_recursive_absolute(_out)
	_main = (load(MAIN_SCENE) as PackedScene).instantiate()
	root.add_child(_main)


func _process(_delta: float) -> bool:
	_frame += 1
	var session: GameSession = _main.get("_session")
	var camera: MapCamera = _main.get("_camera")
	match _frame:
		10:
			camera.clicked.emit(session.world().get_province("firenze").site)
		14:
			_capture("01_nation_picker")
		16:
			var picker: NationPicker = _main.get("_picker")
			picker.start_requested.emit(picker.chosen_tag())
			session.simulation.advance_days(95)
			_main.call("_refresh_hud")
		24:
			_capture("02_political")
		26:
			_main.call("_set_map_mode", MapView.Mode.DEVELOPMENT)
		30:
			_capture("03_development")
		32:
			_main.call("_set_map_mode", MapView.Mode.POLITICAL)
			camera.call("_zoom_at", Vector2(700, 480), 2.6)
		38:
			_capture("04_zoomed")
		40:
			quit(0)
			return true
	return false


func _capture(name: String) -> void:
	var path: String = _out.path_join(name + ".png")
	root.get_viewport().get_texture().get_image().save_png(path)
	print("saved " + ProjectSettings.globalize_path(path))
