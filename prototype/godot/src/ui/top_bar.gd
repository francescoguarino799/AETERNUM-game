class_name TopBar
extends PanelContainer
## State summary and time controls for the player's nation.

signal pause_toggled
signal speed_up_requested
signal slow_down_requested
signal map_mode_selected(mode: MapView.Mode)
signal save_requested
signal load_requested

const HEIGHT: int = 58

var _nation_swatch: ColorRect
var _nation_name: Label
var _treasury: Label
var _balance: BalanceLabel
var _date: Label
var _play: IconButton
var _pips: Array[ColorRect] = []
var _mode_buttons: Array[Button] = []
var _load: Button


func _init() -> void:
	custom_minimum_size.y = HEIGHT
	var style: StyleBoxFlat = UiTheme.box(UiTheme.INK, UiTheme.RULE, 0, Vector4(20, 0, 14, 0))
	style.border_width_bottom = 1
	add_theme_stylebox_override("panel", style)

	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 0)
	add_child(row)

	var identity := HBoxContainer.new()
	identity.add_theme_constant_override("separation", 10)
	_nation_swatch = UiTheme.swatch(Color.GRAY, 14)
	_nation_name = UiTheme.label("", "Value")
	identity.add_child(_nation_swatch)
	identity.add_child(_nation_name)
	row.add_child(identity)

	row.add_child(_spacer(36))
	_treasury = UiTheme.label("", "Value")
	row.add_child(_stat("Tesoro", _treasury))
	row.add_child(_spacer(28))
	_balance = BalanceLabel.new()
	_balance.theme_type_variation = "Value"
	row.add_child(_stat("Saldo previsto al mese", _balance))

	var filler := Control.new()
	filler.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	filler.mouse_filter = Control.MOUSE_FILTER_IGNORE
	row.add_child(filler)

	var modes := HBoxContainer.new()
	modes.add_theme_constant_override("separation", -1)
	modes.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	var group := ButtonGroup.new()
	for entry: Array in [[MapView.Mode.POLITICAL, "Politica", "Mappa politica (1)"], [MapView.Mode.DEVELOPMENT, "Sviluppo", "Sviluppo delle province (2)"]]:
		var button := Button.new()
		button.text = entry[1]
		button.tooltip_text = entry[2]
		button.toggle_mode = true
		button.button_group = group
		button.focus_mode = Control.FOCUS_NONE
		var mode: MapView.Mode = entry[0]
		button.pressed.connect(func() -> void: map_mode_selected.emit(mode))
		modes.add_child(button)
		_mode_buttons.append(button)
	_mode_buttons[0].button_pressed = true
	row.add_child(modes)

	row.add_child(_spacer(18))
	var files := HBoxContainer.new()
	files.add_theme_constant_override("separation", 6)
	files.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	var save := Button.new()
	save.text = "Salva"
	save.tooltip_text = "Salvataggio rapido (F5)"
	save.focus_mode = Control.FOCUS_NONE
	save.pressed.connect(func() -> void: save_requested.emit())
	_load = Button.new()
	_load.text = "Carica"
	_load.tooltip_text = "Carica il salvataggio rapido (F9)"
	_load.focus_mode = Control.FOCUS_NONE
	_load.pressed.connect(func() -> void: load_requested.emit())
	files.add_child(save)
	files.add_child(_load)
	row.add_child(files)

	row.add_child(_spacer(28))
	var time_box := HBoxContainer.new()
	time_box.add_theme_constant_override("separation", 8)
	time_box.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	_date = UiTheme.label("", "Value")
	_date.custom_minimum_size.x = 190
	_date.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	time_box.add_child(_date)
	_play = IconButton.new(IconButton.Glyph.PLAY, "Avvia / pausa (Spazio)")
	_play.pressed.connect(func() -> void: pause_toggled.emit())
	time_box.add_child(_play)
	var slower := IconButton.new(IconButton.Glyph.MINUS, "Rallenta (-)")
	slower.pressed.connect(func() -> void: slow_down_requested.emit())
	time_box.add_child(slower)
	var pips := HBoxContainer.new()
	pips.add_theme_constant_override("separation", 3)
	pips.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	pips.tooltip_text = "Velocità"
	for i: int in TimeController.MAX_SPEED:
		var pip := ColorRect.new()
		pip.custom_minimum_size = Vector2(5, 12)
		pip.mouse_filter = Control.MOUSE_FILTER_IGNORE
		pips.add_child(pip)
		_pips.append(pip)
	time_box.add_child(pips)
	var faster := IconButton.new(IconButton.Glyph.PLUS, "Accelera (+)")
	faster.pressed.connect(func() -> void: speed_up_requested.emit())
	time_box.add_child(faster)
	row.add_child(time_box)


func update_view(session: GameSession, time: TimeController, has_save: bool) -> void:
	var nation: Nation = session.player_nation()
	if nation != null:
		_nation_swatch.color = nation.color
		_nation_name.text = nation.name
		_treasury.text = Money.format(nation.treasury) + " ducati"
		_treasury.add_theme_color_override("font_color", UiTheme.NEGATIVE if nation.treasury < 0 else UiTheme.PAPER)
		var breakdown: Dictionary = Economy.monthly_breakdown(session.world(), nation.tag, session.simulation.rules)
		_balance.set_data(breakdown, nation, session.world().provinces_of(nation.tag).size(), session.simulation.rules)
	_date.text = session.simulation.date.to_long_string_it()
	_date.add_theme_color_override("font_color", UiTheme.PAPER_DIM if time.paused else UiTheme.PAPER)
	_play.glyph = IconButton.Glyph.PLAY if time.paused else IconButton.Glyph.PAUSE
	for i: int in _pips.size():
		_pips[i].color = UiTheme.ACCENT if i < time.speed else UiTheme.RULE
	_load.disabled = not has_save


func select_mode(mode: MapView.Mode) -> void:
	_mode_buttons[int(mode)].button_pressed = true


static func _stat(caption: String, value: Control) -> VBoxContainer:
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", -2)
	box.alignment = BoxContainer.ALIGNMENT_CENTER
	box.add_child(UiTheme.label(caption, "Caption", true))
	box.add_child(value)
	return box


static func _spacer(width: int) -> Control:
	var spacer := Control.new()
	spacer.custom_minimum_size.x = width
	spacer.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return spacer
