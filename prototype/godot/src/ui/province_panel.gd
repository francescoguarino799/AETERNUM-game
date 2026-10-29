class_name ProvincePanel
extends PanelContainer
## Details of the selected province. Slides in from the right edge.

signal close_requested

const WIDTH: int = 340

var _province_id: String = ""
var _content: VBoxContainer
var _tween: Tween


func _init() -> void:
	custom_minimum_size.x = WIDTH
	var style: StyleBoxFlat = UiTheme.box(UiTheme.INK, UiTheme.RULE, 0, Vector4(26, 22, 26, 22))
	style.border_width_left = 1
	add_theme_stylebox_override("panel", style)
	visible = false
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	add_child(scroll)
	_content = VBoxContainer.new()
	_content.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_content.add_theme_constant_override("separation", 12)
	scroll.add_child(_content)


func province_id() -> String:
	return _province_id


func show_province(province: Province, session: GameSession) -> void:
	var was_hidden: bool = not visible
	_province_id = province.id
	_rebuild(province, session)
	if was_hidden:
		_animate_in()


func refresh(session: GameSession) -> void:
	var province: Province = session.world().get_province(_province_id)
	if visible and province != null:
		_rebuild(province, session)


func close() -> void:
	_province_id = ""
	if _tween != null:
		_tween.kill()
	visible = false


func _animate_in() -> void:
	visible = true
	if _tween != null:
		_tween.kill()
	modulate.a = 0.0
	# Containers reset position on layout, so the slide moves a child offset.
	_content.position.x = 18.0
	_tween = create_tween().set_parallel().set_trans(Tween.TRANS_CUBIC).set_ease(Tween.EASE_OUT)
	_tween.tween_property(self, "modulate:a", 1.0, 0.18)
	_tween.tween_property(_content, "position:x", 0.0, 0.24)


func _rebuild(province: Province, session: GameSession) -> void:
	for child: Node in _content.get_children():
		_content.remove_child(child)
		child.queue_free()
	var world: WorldState = session.world()
	var rules: GameRules = session.simulation.rules
	var owner_nation: Nation = world.get_nation(province.owner_tag)

	var header := HBoxContainer.new()
	var caption := UiTheme.label("Provincia", "Caption", true)
	caption.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	header.add_child(caption)
	var close_button := IconButton.new(IconButton.Glyph.CLOSE, "Chiudi (Esc)")
	close_button.custom_minimum_size = Vector2(26, 26)
	close_button.add_theme_stylebox_override("normal", UiTheme.box(Color.TRANSPARENT))
	close_button.pressed.connect(func() -> void: close_requested.emit())
	header.add_child(close_button)
	_content.add_child(header)

	var title := UiTheme.label(province.name, "Heading")
	title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_content.add_child(title)

	if owner_nation != null:
		var owner_row := HBoxContainer.new()
		owner_row.add_theme_constant_override("separation", 10)
		owner_row.add_child(UiTheme.swatch(owner_nation.color))
		var owner_name := UiTheme.label(owner_nation.name)
		owner_name.add_theme_font_size_override("font_size", 15)
		owner_row.add_child(owner_name)
		_content.add_child(owner_row)
		var subtitle: String = rules.government_name(owner_nation.government)
		if owner_nation.capital_id == province.id:
			subtitle += " · capitale"
		if owner_nation.tag == session.player_tag:
			subtitle += " · il tuo Stato"
		_content.add_child(UiTheme.label(subtitle, "Note"))

	_content.add_child(UiTheme.rule())
	_content.add_child(_table("Sviluppo", [
		["Tasse (base)", str(province.base_tax)],
		["Produzione (base)", str(province.base_production)],
		["Manodopera (base)", str(province.base_manpower)],
	], ["Totale", str(province.development())]))

	_content.add_child(UiTheme.rule())
	_content.add_child(_table("Gettito mensile", [
		["Tasse", Money.format_signed(Money.from_ducats(Economy.province_monthly_tax(province, rules)), 3)],
		["Produzione", Money.format_signed(Money.from_ducats(Economy.province_monthly_production(province, rules)), 3)],
	], ["Totale", Money.format_signed(Money.from_ducats(Economy.province_monthly_income(province, rules)), 3)]))

	_content.add_child(UiTheme.rule())
	_content.add_child(_table("Territorio", [
		["Terreno", rules.terrain_name(province.terrain)],
		["Cultura", province.culture.capitalize()],
		["Religione", province.religion.capitalize()],
	]))

	var neighbor_names := PackedStringArray()
	for neighbor_id: String in province.neighbors:
		neighbor_names.append(world.get_province(neighbor_id).name)
	_content.add_child(UiTheme.label("Confina con", "Caption", true))
	var neighbors := UiTheme.label(", ".join(neighbor_names) if not neighbor_names.is_empty() else "Nessun confine terrestre")
	neighbors.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	neighbors.add_theme_color_override("font_color", UiTheme.PAPER_DIM)
	_content.add_child(neighbors)

	_content.add_child(UiTheme.rule())
	var note := UiTheme.label("Terreno, cultura, religione e manodopera sono dati descrittivi: in questa versione non hanno ancora effetti sulla simulazione.", "Note")
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_content.add_child(note)


static func _table(caption: String, rows: Array, total: Array = []) -> VBoxContainer:
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 4)
	box.add_child(UiTheme.label(caption, "Caption", true))
	for row: Array in rows:
		box.add_child(_row(row[0], row[1], false))
	if not total.is_empty():
		box.add_child(_row(total[0], total[1], true))
	return box


static func _row(name: String, value: String, emphasized: bool) -> HBoxContainer:
	var row := HBoxContainer.new()
	var name_label := UiTheme.label(name)
	name_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	if not emphasized:
		name_label.add_theme_color_override("font_color", UiTheme.PAPER_DIM)
	row.add_child(name_label)
	var value_label := UiTheme.label(value, "Value" if emphasized else "")
	value_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	row.add_child(value_label)
	return row
