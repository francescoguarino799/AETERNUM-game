extends CanvasLayer
## The prototype's interface: a slim title, the court of the selected state with
## the ruler's portrait (a placeholder: no portrait exists yet), the province
## under the selection, a compact bar of map modes, a tooltip and a legend.
## Dark walnut panels with a single gold rule; the game's IM FELL fonts.

const INK := Color(0.93, 0.88, 0.76)
const DIM := Color(0.70, 0.63, 0.50)
const GOLD := Color(0.78, 0.64, 0.36)
const GROUND := Color(0.085, 0.07, 0.05, 0.94)
const WINE := Color(0.42, 0.12, 0.09)

var main: Node
var serif: FontFile
var caps: FontFile
var court: PanelContainer
var court_box: VBoxContainer
var province_panel: PanelContainer
var province_box: VBoxContainer
var modes: VBoxContainer
var bar: PanelContainer
var mode_buttons := {}
var tooltip: Label
var legend: PanelContainer
var legend_box: VBoxContainer
var portrait_mat: ShaderMaterial
var heir_mat: ShaderMaterial

func _style(fill: Color, border: Color, width := 1) -> StyleBoxFlat:
	var s := StyleBoxFlat.new()
	s.bg_color = fill
	s.border_color = border
	s.set_border_width_all(width)
	s.set_corner_radius_all(2)
	s.content_margin_left = 14
	s.content_margin_right = 14
	s.content_margin_top = 12
	s.content_margin_bottom = 12
	return s

func _label(text: String, font: Font, size: int, colour: Color, wrap := false) -> Label:
	var l := Label.new()
	l.text = text
	l.add_theme_font_override("font", font)
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", colour)
	if wrap:
		l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	return l

func _rule() -> ColorRect:
	var r := ColorRect.new()
	r.color = Color(GOLD, 0.45)
	r.custom_minimum_size = Vector2(0, 1)
	return r

func build(m: Node, fonts_dir: String) -> void:
	main = m
	serif = FontFile.new()
	serif.load_dynamic_font(fonts_dir.path_join("IMFeENrm28P.ttf"))
	caps = FontFile.new()
	caps.load_dynamic_font(fonts_dir.path_join("IMFeENsc28P.ttf"))
	var root := Control.new()
	root.set_anchors_preset(Control.PRESET_FULL_RECT)
	root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(root)

	# Title: the name, the date, the governed state.
	var title := PanelContainer.new()
	title.add_theme_stylebox_override("panel", _style(GROUND, Color(GOLD, 0.6)))
	title.position = Vector2(18, 16)
	var tb := HBoxContainer.new()
	tb.add_theme_constant_override("separation", 18)
	tb.add_child(_label("AETERNUM", caps, 24, GOLD))
	var player = main.nations.get(main.world.player)
	tb.add_child(_label(_date(main.world.date) + "  ·  " + (player.name if player else ""), serif, 18, INK))
	title.add_child(tb)
	root.add_child(title)

	# The left column: the court of the selected state, then the province.
	var left := VBoxContainer.new()
	left.position = Vector2(18, 78)
	left.add_theme_constant_override("separation", 10)
	left.mouse_filter = Control.MOUSE_FILTER_IGNORE
	root.add_child(left)
	court = PanelContainer.new()
	court.add_theme_stylebox_override("panel", _style(GROUND, Color(GOLD, 0.6)))
	court.custom_minimum_size = Vector2(380, 0)
	court_box = VBoxContainer.new()
	court_box.add_theme_constant_override("separation", 6)
	court.add_child(court_box)
	left.add_child(court)

	province_panel = PanelContainer.new()
	province_panel.add_theme_stylebox_override("panel", _style(GROUND, Color(GOLD, 0.6)))
	province_panel.custom_minimum_size = Vector2(380, 0)
	province_box = VBoxContainer.new()
	province_box.add_theme_constant_override("separation", 4)
	province_panel.add_child(province_box)
	left.add_child(province_panel)

	# Map modes: a narrow column against the right edge.
	bar = PanelContainer.new()
	bar.add_theme_stylebox_override("panel", _style(GROUND, Color(GOLD, 0.6)))
	modes = VBoxContainer.new()
	modes.add_theme_constant_override("separation", 4)
	bar.add_child(modes)
	for spec in [["politica", "Politica", "1"], ["rilievo", "Rilievo", "2"], ["economia", "Economia", "3"], ["religione", "Religione", "4"]]:
		var b := Button.new()
		b.text = spec[1]
		b.tooltip_text = "Tasto " + spec[2]
		b.custom_minimum_size = Vector2(118, 34)
		b.focus_mode = Control.FOCUS_NONE
		b.add_theme_font_override("font", caps)
		b.add_theme_font_size_override("font_size", 17)
		b.add_theme_color_override("font_color", INK)
		b.add_theme_color_override("font_hover_color", Color(1, 0.94, 0.78))
		b.add_theme_stylebox_override("normal", _style(Color(0.13, 0.10, 0.07), Color(GOLD, 0.25)))
		b.add_theme_stylebox_override("hover", _style(Color(0.22, 0.16, 0.10), Color(GOLD, 0.5)))
		b.add_theme_stylebox_override("pressed", _style(WINE, GOLD))
		var key: String = spec[0]
		b.pressed.connect(func(): main.set_mode(key))
		modes.add_child(b)
		mode_buttons[key] = b
	root.add_child(bar)

	legend = PanelContainer.new()
	legend.add_theme_stylebox_override("panel", _style(GROUND, Color(GOLD, 0.6)))
	legend_box = VBoxContainer.new()
	legend.add_child(legend_box)
	root.add_child(legend)

	tooltip = _label("", serif, 17, INK)
	tooltip.add_theme_stylebox_override("normal", _style(Color(0.06, 0.05, 0.035, 0.92), Color(GOLD, 0.5)))
	tooltip.visible = false
	root.add_child(tooltip)

	portrait_mat = ShaderMaterial.new()
	portrait_mat.shader = load("res://shaders/portrait.gdshader")
	heir_mat = ShaderMaterial.new()
	heir_mat.shader = portrait_mat.shader
	get_viewport().size_changed.connect(_layout)
	_layout()

func _layout() -> void:
	var size := get_viewport().get_visible_rect().size
	legend.position = Vector2(size.x - legend.size.x - 18, size.y - legend.size.y - 18)
	bar.position = Vector2(size.x - bar.size.x - 18, (size.y - bar.size.y) * 0.5)

func _date(iso: String) -> String:
	var months := ["gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"]
	var p := iso.split("-")
	return "%d %s %s" % [int(p[2]), months[int(p[1]) - 1], p[0]] if p.size() == 3 else iso

func blocks(screen: Vector2) -> bool:
	for c in [court, province_panel, legend, bar]:
		if c.visible and c.get_global_rect().has_point(screen):
			return true
	return false

func _clear(box: Container) -> void:
	for c in box.get_children():
		c.queue_free()

func _row(box: Container, label: String, value: String) -> void:
	var h := HBoxContainer.new()
	h.add_theme_constant_override("separation", 10)
	var l := _label(label, serif, 15, DIM)
	l.custom_minimum_size = Vector2(110, 0)
	h.add_child(l)
	var v := _label(value, serif, 17, INK, true)
	v.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	h.add_child(v)
	box.add_child(h)

func _portrait(mat: ShaderMaterial, colour: Color, female: bool, size: Vector2) -> Control:
	var frame := PanelContainer.new()
	var st := _style(Color(0.05, 0.04, 0.03), GOLD, 2)
	st.set_content_margin_all(3)
	frame.add_theme_stylebox_override("panel", st)
	var r := ColorRect.new()
	r.custom_minimum_size = size
	var m := mat.duplicate() as ShaderMaterial
	m.set_shader_parameter("garment", colour)
	m.set_shader_parameter("female", 1.0 if female else 0.0)
	r.material = m
	frame.add_child(r)
	return frame

func on_select(id: int) -> void:
	_clear(court_box)
	_clear(province_box)
	var p: Dictionary = main.province(id)
	court.visible = false
	province_panel.visible = not p.is_empty()
	if p.is_empty():
		return
	# Province.
	province_box.add_child(_label(p.name, caps, 24, GOLD))
	province_box.add_child(_rule())
	var owner = main.nations.get(p.owner)
	_row(province_box, "Titolare", owner.name if owner else "nessuno Stato nello scenario")
	if p.controller != "" and p.controller != p.owner:
		var c = main.nations.get(p.controller)
		_row(province_box, "Occupata da", c.name if c else p.controller)
	if int(p.development) >= 0:
		_row(province_box, "Sviluppo", "%d  ·  %s ducati al mese" % [int(p.development), ("%.2f" % float(p.income)).replace(".", ",")])
	_row(province_box, "Quota", "%d m al punto di riferimento" % int(main.height_m(p.label[0], p.label[1])))
	_row(province_box, "Superficie", "%s km²" % _thousands(int(p.area_km2)))
	_row(province_box, "Confini", "bozza (non verificata)" if p.status == "draft" else String(p.status))
	if owner == null:
		_layout.call_deferred()
		return
	# Court.
	court.visible = true
	var head := HBoxContainer.new()
	head.add_theme_constant_override("separation", 14)
	var r = owner.ruler
	var colour := Color8(int(owner.color[0]), int(owner.color[1]), int(owner.color[2]))
	head.add_child(_portrait(portrait_mat, colour, r != null and r.sex == "f", Vector2(104, 128)))
	var who := VBoxContainer.new()
	who.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	who.add_child(_label(owner.name, caps, 20, GOLD, true))
	if r:
		who.add_child(_label(r.name, serif, 22, INK, true))
		who.add_child(_label(String(r.title).capitalize() + "  ·  " + r.age, serif, 16, DIM, true))
		who.add_child(_label(r.reign, serif, 15, DIM, true))
		who.add_child(_label(r.house, serif, 15, DIM, true))
	head.add_child(who)
	court_box.add_child(head)
	var caption := _label("ritratto da produrre", serif, 13, Color(DIM, 0.8))
	court_box.add_child(caption)
	court_box.add_child(_rule())
	if r:
		var t := ""
		for tr in r.traits:
			t += ("" if t == "" else "   ") + tr.name
		_row(court_box, "Tratti", t)
		_row(court_box, "Origine", r.origin)
	_row(court_box, "Governo", owner.government if owner.government != "" else "non documentato")
	_row(court_box, "Religione", owner.religion)
	_row(court_box, "Tesoro", "%s ducati  ·  stabilità %d" % [("%.1f" % float(owner.treasury)).replace(".", ","), int(owner.stability)])
	var rel := ""
	for t in owner.allies:
		rel += ("" if rel == "" else ", ") + (main.nations[t].name if main.nations.has(t) else t)
	_row(court_box, "Alleati", rel if rel != "" else "nessuno")
	var war := ""
	for t in owner.wars:
		war += ("" if war == "" else ", ") + (main.nations[t].name if main.nations.has(t) else t)
	if war != "":
		_row(court_box, "In guerra con", war)
	court_box.add_child(_rule())
	var h = owner.heir
	if h:
		var hb := HBoxContainer.new()
		hb.add_theme_constant_override("separation", 12)
		hb.add_child(_portrait(heir_mat, colour.darkened(0.15), h.sex == "f", Vector2(58, 72)))
		var hv := VBoxContainer.new()
		hv.add_child(_label("Erede  ·  1° nella linea", serif, 14, DIM))
		hv.add_child(_label(h.name, serif, 19, INK, true))
		hv.add_child(_label("%s  ·  %s" % [h.relation, h.age], serif, 15, DIM, true))
		hb.add_child(hv)
		court_box.add_child(hb)
	else:
		court_box.add_child(_label(owner.no_heir, serif, 15, DIM, true))
	_layout.call_deferred()

func _thousands(n: int) -> String:
	var s := str(n)
	var out := ""
	while s.length() > 3:
		out = "." + s.right(3) + out
		s = s.left(s.length() - 3)
	return s + out

func on_hover(id: int) -> void:
	var p: Dictionary = main.province(id)
	tooltip.visible = not p.is_empty()
	if p.is_empty():
		return
	var owner = main.nations.get(p.owner)
	tooltip.text = p.name + ("  ·  " + owner.name if owner else "")

func _process(_delta: float) -> void:
	if tooltip.visible:
		tooltip.position = get_viewport().get_mouse_position() + Vector2(18, 20)

func on_mode(m: String) -> void:
	for k in mode_buttons:
		var b: Button = mode_buttons[k]
		var active: bool = k == m
		b.add_theme_stylebox_override("normal", _style(WINE if active else Color(0.13, 0.10, 0.07), GOLD if active else Color(GOLD, 0.25)))
	_clear(legend_box)
	legend.visible = m == "economia" or m == "religione"
	if not legend.visible:
		return
	legend_box.add_child(_label("Sviluppo delle province" if m == "economia" else "Religione della corte", caps, 17, GOLD))
	var entries: Array = []
	if m == "economia":
		var bounds: Array = main.theme_rules.economy.upper_bounds
		var cols: Array = main.theme_rules.economy.colors
		var lo := 3
		for k in cols.size():
			var hi: int = int(bounds[k]) if k < bounds.size() else -1
			entries.append([cols[k], ("%d–%d" % [lo, hi]) if hi >= 0 else ("%d e oltre" % lo)])
			lo = hi + 1
	else:
		var seen := {}
		for p in main.provinces:
			var n = main.nations.get(p.owner)
			if n and n.religion != "":
				seen[n.religion] = seen.get(n.religion, 0) + 1
		var names := seen.keys()
		names.sort_custom(func(a, b): return seen[a] > seen[b])
		for name in names.slice(0, 8):
			var c = main.theme_rules.religion.colors.get(name, [128, 128, 128])
			var short: String = name if name.length() <= 30 else name.substr(0, 28) + "…"
			entries.append([c, "%s  ·  %d" % [short, seen[name]]])
	for e in entries:
		var h := HBoxContainer.new()
		var sw := ColorRect.new()
		sw.color = Color8(int(e[0][0]), int(e[0][1]), int(e[0][2]))
		sw.custom_minimum_size = Vector2(18, 12)
		sw.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		h.add_child(sw)
		h.add_child(_label(e[1], serif, 15, INK))
		legend_box.add_child(h)
	_layout.call_deferred()
