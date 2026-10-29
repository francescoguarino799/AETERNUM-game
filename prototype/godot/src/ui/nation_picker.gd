class_name NationPicker
extends Control
## Opening screen: scenario description and the list of playable nations.
##
## Occupies a left column only, so the live map stays visible beside it; the
## hovered or chosen nation is brought forward on the map (MapView.focus_tag).

signal nation_previewed(tag: String)
signal start_requested(tag: String)
signal load_requested

const COLUMN_WIDTH: int = 640

var _rows: Dictionary[String, Button] = {}
var _chosen_tag: String = ""
var _start: Button
var _load: Button
var _choice_label: Label


func _init() -> void:
	set_anchors_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_IGNORE


func build(session: GameSession, scenario_description: String, has_save: bool) -> void:
	for child: Node in get_children():
		child.queue_free()
	_rows.clear()
	_chosen_tag = ""

	var column := PanelContainer.new()
	column.add_theme_stylebox_override("panel", UiTheme.box(Color(UiTheme.INK, 0.96), Color.TRANSPARENT, 0, Vector4(56, 52, 48, 40)))
	column.set_anchors_preset(Control.PRESET_LEFT_WIDE)
	column.custom_minimum_size.x = COLUMN_WIDTH
	column.mouse_filter = Control.MOUSE_FILTER_STOP
	add_child(column)

	var layout := VBoxContainer.new()
	layout.add_theme_constant_override("separation", 0)
	column.add_child(layout)

	layout.add_child(UiTheme.label("Prototipo · milestone 1", "Caption", true))
	layout.add_child(_gap(10))
	layout.add_child(UiTheme.label("AETERNUM", "Display"))
	layout.add_child(UiTheme.label("Grand strategy, 1444 – 1821", "Note"))
	layout.add_child(_gap(34))
	layout.add_child(UiTheme.label(session.scenario_name, "Heading"))
	layout.add_child(_gap(8))
	var description := UiTheme.label(scenario_description)
	description.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	description.add_theme_color_override("font_color", UiTheme.PAPER_DIM)
	layout.add_child(description)
	layout.add_child(_gap(30))

	layout.add_child(_header_row())
	layout.add_child(_gap(6))
	layout.add_child(UiTheme.rule())

	var scroll := ScrollContainer.new()
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	var list := VBoxContainer.new()
	list.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	list.add_theme_constant_override("separation", 0)
	scroll.add_child(list)
	layout.add_child(scroll)

	var world: WorldState = session.world()
	var nations: Array[Nation] = []
	nations.assign(world.nations.values())
	nations.sort_custom(func(a: Nation, b: Nation) -> bool: return world.total_development(a.tag) > world.total_development(b.tag))
	for nation: Nation in nations:
		var row: Button = _nation_row(nation, world, session.simulation.rules)
		list.add_child(row)
		_rows[nation.tag] = row

	layout.add_child(UiTheme.rule())
	layout.add_child(_gap(18))
	_choice_label = UiTheme.label("Scegli uno Stato dall'elenco o direttamente sulla mappa.", "Note")
	layout.add_child(_choice_label)
	layout.add_child(_gap(14))
	var actions := HBoxContainer.new()
	actions.add_theme_constant_override("separation", 10)
	_start = Button.new()
	_start.text = "Inizia la partita"
	_start.disabled = true
	_start.add_theme_stylebox_override("normal", UiTheme.box(UiTheme.ACCENT, UiTheme.ACCENT, 1, Vector4(18, 9, 18, 9)))
	_start.add_theme_stylebox_override("hover", UiTheme.box(UiTheme.ACCENT.lightened(0.1), UiTheme.ACCENT.lightened(0.1), 1, Vector4(18, 9, 18, 9)))
	_start.add_theme_stylebox_override("pressed", UiTheme.box(UiTheme.ACCENT.darkened(0.15), UiTheme.ACCENT, 1, Vector4(18, 9, 18, 9)))
	_start.add_theme_color_override("font_color", UiTheme.INK)
	_start.add_theme_color_override("font_hover_color", UiTheme.INK)
	_start.add_theme_color_override("font_pressed_color", UiTheme.INK)
	_start.pressed.connect(func() -> void: start_requested.emit(_chosen_tag))
	actions.add_child(_start)
	_load = Button.new()
	_load.text = "Carica partita rapida"
	_load.disabled = not has_save
	_load.add_theme_stylebox_override("normal", UiTheme.box(UiTheme.INK, UiTheme.RULE, 1, Vector4(18, 9, 18, 9)))
	_load.pressed.connect(func() -> void: load_requested.emit())
	actions.add_child(_load)
	layout.add_child(actions)


## Chooses a nation (from the list or from a click on the map).
func choose(tag: String, display_name: String) -> void:
	_chosen_tag = tag
	for row_tag: String in _rows:
		_rows[row_tag].button_pressed = row_tag == tag
	_start.disabled = tag.is_empty()
	_start.text = "Inizia come %s" % display_name if not tag.is_empty() else "Inizia la partita"
	_choice_label.text = "Selezionato: %s." % display_name
	nation_previewed.emit(tag)


func chosen_tag() -> String:
	return _chosen_tag


func _nation_row(nation: Nation, world: WorldState, rules: GameRules) -> Button:
	var row := Button.new()
	row.theme_type_variation = "RowButton"
	row.toggle_mode = true
	row.custom_minimum_size.y = 38
	row.focus_mode = Control.FOCUS_NONE
	var cells := _cells([
		nation.name,
		rules.government_name(nation.government),
		str(world.provinces_of(nation.tag).size()),
		str(world.total_development(nation.tag)),
		Money.format(nation.treasury, 0),
	], false)
	cells.set_anchors_preset(Control.PRESET_FULL_RECT)
	cells.offset_left = 10
	cells.offset_right = -2
	cells.mouse_filter = Control.MOUSE_FILTER_IGNORE
	cells.add_child(UiTheme.swatch(nation.color))
	cells.move_child(cells.get_child(cells.get_child_count() - 1), 0)
	row.add_child(cells)
	row.pressed.connect(func() -> void: choose(nation.tag, nation.name))
	row.mouse_entered.connect(func() -> void: nation_previewed.emit(nation.tag))
	row.mouse_exited.connect(func() -> void: nation_previewed.emit(_chosen_tag))
	return row


func _header_row() -> HBoxContainer:
	var header: HBoxContainer = _cells(["Stato", "Governo", "Prov.", "Svil.", "Tesoro"], true)
	var lead := Control.new()
	lead.custom_minimum_size.x = 22
	header.add_child(lead)
	header.move_child(lead, 0)
	return header


## Fixed column widths shared by header and rows so the table aligns.
static func _cells(values: Array, caption: bool) -> HBoxContainer:
	var widths: Array[int] = [0, 100, 42, 42, 60]
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 12)
	for i: int in values.size():
		var cell := UiTheme.label(str(values[i]), "Caption" if caption else "", caption)
		cell.mouse_filter = Control.MOUSE_FILTER_IGNORE
		cell.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		if i == 0:
			cell.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			cell.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
			if not caption:
				cell.add_theme_font_override("font", UiTheme.serif())
				cell.add_theme_font_size_override("font_size", 16)
		else:
			cell.custom_minimum_size.x = widths[i]
			cell.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT if i >= 2 else HORIZONTAL_ALIGNMENT_LEFT
			if not caption:
				cell.add_theme_color_override("font_color", UiTheme.PAPER_DIM)
		row.add_child(cell)
	return row


static func _gap(height: int) -> Control:
	var gap := Control.new()
	gap.custom_minimum_size.y = height
	gap.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return gap
