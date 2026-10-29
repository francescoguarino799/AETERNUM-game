class_name UiTheme
extends RefCounted
## Visual language: dark ink panels, parchment type, square hairline frames.
## One accent (terracotta) marks selection and focus; nothing else is colored
## except data (nation colors, the development ramp, positive/negative sums).

const INK := Color("#15191b")
const INK_RAISED := Color("#1f2528")
const RULE := Color("#353d41")
const PAPER := Color("#ebe4cf")
const PAPER_DIM := Color("#a19d8b")
const PAPER_FAINT := Color("#6b6c63")
const ACCENT := Color("#c27752")
const POSITIVE := Color("#9dbb83")
const NEGATIVE := Color("#d97a63")

const SEA := Color("#9fb0ae")
const SEA_SHALLOW := Color("#aebdba")
const SEA_SHALLOWER := Color("#bccac5")
const COAST := Color("#262d2f")
const MAP_INK := Color("#1c2224")
const LAND_MUTED := Color("#cfc8b2")
const DEV_LOW := Color("#efe5c8")
const DEV_HIGH := Color("#7b3a20")

const SERIF_FAMILIES: PackedStringArray = ["Georgia", "Palatino Linotype", "Book Antiqua", "Times New Roman", "serif"]
const SANS_FAMILIES: PackedStringArray = ["Segoe UI", "Helvetica Neue", "Noto Sans", "Arial", "sans-serif"]

static var _serif: Font
static var _serif_italic: Font
static var _sans: Font
static var _caption: Font


static func serif() -> Font:
	if _serif == null:
		_serif = _system_font(SERIF_FAMILIES, 400, false)
	return _serif


static func serif_italic() -> Font:
	if _serif_italic == null:
		_serif_italic = _system_font(SERIF_FAMILIES, 400, true)
	return _serif_italic


static func sans() -> Font:
	if _sans == null:
		_sans = _system_font(SANS_FAMILIES, 400, false)
	return _sans


## Small tracked capitals for field labels.
static func caption() -> Font:
	if _caption == null:
		var variation := FontVariation.new()
		variation.base_font = _system_font(SANS_FAMILIES, 600, false)
		variation.spacing_glyph = 1
		_caption = variation
	return _caption


static func _system_font(families: PackedStringArray, weight: int, italic: bool) -> SystemFont:
	var font := SystemFont.new()
	font.font_names = families
	font.font_weight = weight
	font.font_italic = italic
	return font


static func box(background: Color, border: Color = Color.TRANSPARENT, border_width: int = 0, padding: Vector4 = Vector4(12, 8, 12, 8)) -> StyleBoxFlat:
	var style := StyleBoxFlat.new()
	style.bg_color = background
	style.border_color = border
	style.set_border_width_all(border_width)
	style.set_corner_radius_all(0)
	style.content_margin_left = padding.x
	style.content_margin_top = padding.y
	style.content_margin_right = padding.z
	style.content_margin_bottom = padding.w
	return style


static func build() -> Theme:
	var theme := Theme.new()
	theme.default_font = sans()
	theme.default_font_size = 14

	theme.set_color("font_color", "Label", PAPER)
	theme.set_stylebox("panel", "PanelContainer", box(INK, Color.TRANSPARENT, 0, Vector4(0, 0, 0, 0)))
	theme.set_stylebox("panel", "Panel", box(INK))

	var button_padding := Vector4(12, 6, 12, 6)
	theme.set_stylebox("normal", "Button", box(INK, RULE, 1, button_padding))
	theme.set_stylebox("hover", "Button", box(INK_RAISED, PAPER_DIM, 1, button_padding))
	theme.set_stylebox("pressed", "Button", box(INK_RAISED, ACCENT, 1, button_padding))
	theme.set_stylebox("hover_pressed", "Button", box(INK_RAISED, ACCENT, 1, button_padding))
	theme.set_stylebox("disabled", "Button", box(INK, Color(RULE, 0.5), 1, button_padding))
	theme.set_stylebox("focus", "Button", box(Color.TRANSPARENT, ACCENT, 1, button_padding))
	for state: String in ["font_color", "font_hover_color", "font_focus_color", "font_hover_pressed_color"]:
		theme.set_color(state, "Button", PAPER)
	theme.set_color("font_pressed_color", "Button", ACCENT)
	theme.set_color("font_disabled_color", "Button", PAPER_FAINT)

	# Flat rows (nation list, segmented toggles): no frame until hovered.
	theme.set_type_variation("RowButton", "Button")
	theme.set_stylebox("normal", "RowButton", box(Color.TRANSPARENT, Color.TRANSPARENT, 0, Vector4(0, 0, 0, 0)))
	theme.set_stylebox("hover", "RowButton", box(INK_RAISED, Color.TRANSPARENT, 0, Vector4(0, 0, 0, 0)))
	# The chosen row carries an accent rule on its leading edge.
	var chosen: StyleBoxFlat = box(INK_RAISED, ACCENT, 0, Vector4(0, 0, 0, 0))
	chosen.border_width_left = 2
	theme.set_stylebox("pressed", "RowButton", chosen)
	theme.set_stylebox("hover_pressed", "RowButton", chosen)
	theme.set_stylebox("focus", "RowButton", box(Color.TRANSPARENT, Color(ACCENT, 0.6), 1, Vector4(0, 0, 0, 0)))

	theme.set_type_variation("Display", "Label")
	theme.set_font("font", "Display", serif())
	theme.set_font_size("font_size", "Display", 54)

	theme.set_type_variation("Heading", "Label")
	theme.set_font("font", "Heading", serif())
	theme.set_font_size("font_size", "Heading", 28)

	theme.set_type_variation("Value", "Label")
	theme.set_font("font", "Value", serif())
	theme.set_font_size("font_size", "Value", 19)

	theme.set_type_variation("Caption", "Label")
	theme.set_font("font", "Caption", caption())
	theme.set_font_size("font_size", "Caption", 10)
	theme.set_color("font_color", "Caption", PAPER_DIM)

	theme.set_type_variation("Note", "Label")
	theme.set_font("font", "Note", serif_italic())
	theme.set_font_size("font_size", "Note", 13)
	theme.set_color("font_color", "Note", PAPER_DIM)

	theme.set_stylebox("panel", "TooltipPanel", box(Color("#0e1112"), RULE, 1, Vector4(10, 8, 10, 8)))
	theme.set_color("font_color", "TooltipLabel", PAPER)
	theme.set_font("font", "TooltipLabel", sans())
	theme.set_font_size("font_size", "TooltipLabel", 13)

	theme.set_stylebox("separator", "HSeparator", box(RULE, Color.TRANSPARENT, 0, Vector4(0, 0, 0, 0)))
	theme.set_constant("separation", "HSeparator", 1)
	return theme


static func label(text: String, variation: String = "", uppercase: bool = false) -> Label:
	var result := Label.new()
	result.text = text
	result.theme_type_variation = variation
	result.uppercase = uppercase
	return result


static func swatch(color: Color, side: int = 12) -> ColorRect:
	var rect := ColorRect.new()
	rect.color = color
	rect.custom_minimum_size = Vector2(side, side)
	rect.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	rect.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return rect


static func rule() -> HSeparator:
	var separator := HSeparator.new()
	separator.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return separator
