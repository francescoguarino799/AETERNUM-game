extends Node
## Composition root: wires the simulation to the map and the interface.
##
## This is the only script that knows both sides. The simulation never
## references anything here; the UI reads state and calls public methods.

const SCENARIO_ID: String = "demo_1444"
const TOAST_SECONDS: float = 2.6

var _session: GameSession
var _time := TimeController.new()
var _playing: bool = false

var _map: MapView
var _camera: MapCamera
var _ui: Control
var _top_bar: TopBar
var _panel: ProvincePanel
var _picker: NationPicker
var _legend: PanelContainer
var _legend_range: Label
var _hint: Label
var _hover_tip: PanelContainer
var _hover_label: Label
var _toast: Label
var _toast_tween: Tween


func _ready() -> void:
	_map = MapView.new()
	add_child(_map)
	_camera = MapCamera.new()
	add_child(_camera)
	_camera.clicked.connect(_on_map_clicked)
	_camera.hovered.connect(_on_map_hovered)
	_camera.zoom_changed.connect(func(level: float) -> void: _map.zoom_level = level)
	_camera.user_navigated.connect(_retire_hint)

	var layer := CanvasLayer.new()
	add_child(layer)
	_ui = Control.new()
	_ui.set_anchors_preset(Control.PRESET_FULL_RECT)
	_ui.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_ui.theme = UiTheme.build()
	layer.add_child(_ui)
	_build_interface()

	var created: GameSession.Result = GameSession.create(SCENARIO_ID)
	if not created.ok():
		_show_fatal_errors(created.errors)
		return
	_attach(created.session)
	_open_picker()


func _process(delta: float) -> void:
	if not _playing:
		return
	var days: int = _time.consume(delta)
	if days > 0 and _session.simulation.advance_days(days) > 0:
		_refresh_hud()


func _unhandled_key_input(event: InputEvent) -> void:
	var key := event as InputEventKey
	if key == null or not key.pressed or key.echo or not _playing:
		return
	match key.keycode:
		KEY_SPACE:
			_toggle_pause()
		KEY_EQUAL, KEY_PLUS, KEY_KP_ADD:
			_time.speed_up()
			_refresh_hud()
		KEY_MINUS, KEY_KP_SUBTRACT:
			_time.slow_down()
			_refresh_hud()
		KEY_1:
			_set_map_mode(MapView.Mode.POLITICAL)
		KEY_2:
			_set_map_mode(MapView.Mode.DEVELOPMENT)
		KEY_F5:
			_quicksave()
		KEY_F9:
			_quickload()
		KEY_ESCAPE:
			_deselect()
		_:
			return
	get_viewport().set_input_as_handled()


# --- Session lifecycle -------------------------------------------------------

func _attach(session: GameSession) -> void:
	_session = session
	_session.simulation.campaign_ended.connect(_on_campaign_ended)
	_map.set_session(session)
	_map.selected_id = ""
	_map.hovered_id = ""
	_panel.close()
	var range_dev: Vector2i = _map.development_range()
	_legend_range.text = "%d — %d" % [range_dev.x, range_dev.y]


func _open_picker() -> void:
	_playing = false
	_top_bar.visible = false
	_legend.visible = false
	_hint.visible = false
	_picker.visible = true
	_picker.build(_session, _session.scenario_description, _has_quicksave())
	_camera.fit_to(Rect2(Vector2.ZERO, _session.map_size), _free_screen_rect())


func _start_playing(tag: String) -> void:
	_session.player_tag = tag
	_picker.visible = false
	_map.focus_tag = ""
	_playing = true
	if not _time.paused:
		_time.toggle_pause()
	_top_bar.visible = true
	if not _hint.has_meta("retiring"):
		_hint.visible = true
	_set_map_mode(_map.mode)
	_camera.fit_to(Rect2(Vector2.ZERO, _session.map_size), _free_screen_rect())
	var capital: Province = _session.world().get_province(_session.player_nation().capital_id)
	if capital != null:
		_select(capital)
	_refresh_hud()


func _quicksave() -> void:
	var error: String = SaveGame.write(_session, SaveGame.quicksave_path())
	if error.is_empty():
		_show_toast("Partita salvata · %s" % _session.simulation.date.to_long_string_it())
	else:
		_show_toast("Salvataggio non riuscito: " + error, true)
	_refresh_hud()


func _quickload() -> void:
	var loaded: GameSession.Result = SaveGame.read(SaveGame.quicksave_path())
	if not loaded.ok():
		for error: String in loaded.errors:
			push_warning("Load failed: " + error)
		_show_toast("Caricamento non riuscito: " + loaded.errors[0], true)
		return
	_attach(loaded.session)
	_start_playing(loaded.session.player_tag)
	_show_toast("Partita caricata · %s" % _session.simulation.date.to_long_string_it())


func _has_quicksave() -> bool:
	return FileAccess.file_exists(SaveGame.quicksave_path())


# --- Map interaction ---------------------------------------------------------

func _on_map_clicked(world_position: Vector2) -> void:
	if _session == null:
		return
	var province: Province = _map.province_at(world_position)
	if _picker.visible:
		if province != null:
			var nation: Nation = _session.world().get_nation(province.owner_tag)
			_picker.choose(nation.tag, nation.name)
		return
	if province == null:
		_deselect()
	else:
		_select(province)


func _on_map_hovered(world_position: Vector2) -> void:
	if _session == null:
		return
	var province: Province = _map.province_at(world_position)
	_map.hovered_id = province.id if province != null else ""
	if province == null:
		_hover_tip.visible = false
		return
	var nation: Nation = _session.world().get_nation(province.owner_tag)
	_hover_label.text = "%s  ·  %s" % [province.name, nation.name]
	_hover_tip.visible = true
	_hover_tip.reset_size()
	var mouse: Vector2 = _ui.get_local_mouse_position()
	var limit: Vector2 = _ui.size - _hover_tip.size - Vector2(8, 8)
	_hover_tip.position = (mouse + Vector2(16, 20)).clamp(Vector2.ZERO, limit)


## The controls hint has done its job once the player zooms or pans.
func _retire_hint() -> void:
	if not _playing or not _hint.visible or _hint.has_meta("retiring"):
		return
	_hint.set_meta("retiring", true)
	var tween: Tween = create_tween()
	tween.tween_interval(1.5)
	tween.tween_property(_hint, "modulate:a", 0.0, 0.6)
	tween.tween_callback(func() -> void: _hint.visible = false)


func _clear_hover() -> void:
	_map.hovered_id = ""
	_hover_tip.visible = false


func _select(province: Province) -> void:
	_map.selected_id = province.id
	_panel.show_province(province, _session)


func _deselect() -> void:
	_map.selected_id = ""
	_panel.close()


func _set_map_mode(mode: MapView.Mode) -> void:
	_map.mode = mode
	_top_bar.select_mode(mode)
	_legend.visible = _playing and mode == MapView.Mode.DEVELOPMENT


# --- HUD ---------------------------------------------------------------------

func _toggle_pause() -> void:
	if _session.simulation.has_ended():
		_show_toast("La campagna è terminata.")
		return
	_time.toggle_pause()
	_refresh_hud()


func _refresh_hud() -> void:
	if _playing:
		_top_bar.update_view(_session, _time, _has_quicksave())


func _on_campaign_ended(date: GameDate) -> void:
	if not _time.paused:
		_time.toggle_pause()
	_show_toast("La campagna si è conclusa il %s." % date.to_long_string_it())
	_refresh_hud()


func _show_toast(text: String, is_error: bool = false) -> void:
	_toast.text = text
	_toast.add_theme_color_override("font_color", UiTheme.NEGATIVE if is_error else UiTheme.PAPER)
	_toast.visible = true
	if _toast_tween != null:
		_toast_tween.kill()
	_toast.modulate.a = 1.0
	_toast_tween = create_tween()
	_toast_tween.tween_interval(TOAST_SECONDS)
	_toast_tween.tween_property(_toast, "modulate:a", 0.0, 0.5)
	_toast_tween.tween_callback(func() -> void: _toast.visible = false)


func _free_screen_rect() -> Rect2:
	var viewport: Vector2 = _ui.get_viewport_rect().size
	if _picker.visible:
		return Rect2(NationPicker.COLUMN_WIDTH, 0, viewport.x - NationPicker.COLUMN_WIDTH, viewport.y)
	# The province panel is open on start (capital selected), so frame beside it.
	return Rect2(0, TopBar.HEIGHT, viewport.x - ProvincePanel.WIDTH, viewport.y - TopBar.HEIGHT)


# --- Construction ------------------------------------------------------------

func _build_interface() -> void:
	_top_bar = TopBar.new()
	_top_bar.set_anchors_preset(Control.PRESET_TOP_WIDE)
	_top_bar.pause_toggled.connect(_toggle_pause)
	_top_bar.speed_up_requested.connect(func() -> void:
		_time.speed_up()
		_refresh_hud())
	_top_bar.slow_down_requested.connect(func() -> void:
		_time.slow_down()
		_refresh_hud())
	_top_bar.map_mode_selected.connect(_set_map_mode)
	_top_bar.save_requested.connect(_quicksave)
	_top_bar.load_requested.connect(_quickload)
	_top_bar.mouse_entered.connect(_clear_hover)
	_ui.add_child(_top_bar)

	_panel = ProvincePanel.new()
	_panel.set_anchors_preset(Control.PRESET_RIGHT_WIDE)
	_panel.offset_top = TopBar.HEIGHT
	_panel.offset_left = -ProvincePanel.WIDTH
	_panel.close_requested.connect(_deselect)
	_panel.mouse_entered.connect(_clear_hover)
	_ui.add_child(_panel)

	_legend = PanelContainer.new()
	_legend.add_theme_stylebox_override("panel", UiTheme.box(Color(UiTheme.INK, 0.92), UiTheme.RULE, 1, Vector4(14, 10, 14, 12)))
	_legend.set_anchors_preset(Control.PRESET_BOTTOM_LEFT)
	_legend.grow_vertical = Control.GROW_DIRECTION_BEGIN
	_legend.position = Vector2(20, -20)
	var legend_box := VBoxContainer.new()
	legend_box.add_theme_constant_override("separation", 6)
	legend_box.add_child(UiTheme.label("Sviluppo provinciale", "Caption", true))
	var ramp := TextureRect.new()
	var gradient := Gradient.new()
	gradient.set_color(0, UiTheme.DEV_LOW)
	gradient.set_color(1, UiTheme.DEV_HIGH)
	var texture := GradientTexture2D.new()
	texture.gradient = gradient
	texture.width = 200
	texture.height = 8
	ramp.texture = texture
	legend_box.add_child(ramp)
	_legend_range = UiTheme.label("", "Note")
	legend_box.add_child(_legend_range)
	_legend.add_child(legend_box)
	_ui.add_child(_legend)
	_legend.offset_left = 20
	_legend.offset_bottom = -20

	_hint = UiTheme.label("Clic: seleziona · Trascina: sposta · Rotella: zoom · Spazio: pausa · 1/2: mappe · F5/F9: salva/carica", "Note")
	_hint.set_anchors_preset(Control.PRESET_BOTTOM_RIGHT)
	_hint.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	_hint.grow_vertical = Control.GROW_DIRECTION_BEGIN
	_hint.offset_right = -ProvincePanel.WIDTH - 20
	_hint.offset_bottom = -14
	_hint.add_theme_color_override("font_color", Color(UiTheme.MAP_INK, 0.75))
	_hint.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_ui.add_child(_hint)

	_toast = UiTheme.label("", "Value")
	_toast.set_anchors_preset(Control.PRESET_CENTER_TOP)
	_toast.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_toast.offset_top = TopBar.HEIGHT + 18
	_toast.add_theme_constant_override("outline_size", 6)
	_toast.add_theme_color_override("font_outline_color", Color(UiTheme.INK, 0.85))
	_toast.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_toast.visible = false
	_ui.add_child(_toast)

	_hover_tip = PanelContainer.new()
	_hover_tip.add_theme_stylebox_override("panel", UiTheme.box(Color(UiTheme.INK, 0.94), Color.TRANSPARENT, 0, Vector4(10, 5, 10, 6)))
	_hover_tip.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_hover_tip.visible = false
	_hover_label = UiTheme.label("")
	_hover_label.add_theme_font_size_override("font_size", 13)
	_hover_tip.add_child(_hover_label)
	_ui.add_child(_hover_tip)

	_picker = NationPicker.new()
	_picker.visible = false
	_picker.nation_previewed.connect(func(tag: String) -> void: _map.focus_tag = tag)
	_picker.start_requested.connect(_start_playing)
	_picker.load_requested.connect(_quickload)
	_ui.add_child(_picker)


func _show_fatal_errors(errors: PackedStringArray) -> void:
	for error: String in errors:
		push_error(error)
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel", UiTheme.box(UiTheme.INK, Color.TRANSPARENT, 0, Vector4(56, 48, 56, 48)))
	panel.set_anchors_preset(Control.PRESET_FULL_RECT)
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 10)
	box.add_child(UiTheme.label("Impossibile caricare lo scenario", "Heading"))
	box.add_child(UiTheme.label("I dati in data/ contengono errori. Correggili e riavvia:", "Note"))
	for error: String in errors:
		var line := UiTheme.label("· " + error)
		line.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		box.add_child(line)
	panel.add_child(box)
	_ui.add_child(panel)
