class_name BalanceLabel
extends Label
## Forecast monthly balance; hovering shows the itemised formula as a table.

var _breakdown: Dictionary = {}
var _last_month: int = 0
var _province_count: int = 0
var _admin_rate: float = 0.0


func _init() -> void:
	mouse_filter = Control.MOUSE_FILTER_STOP
	# Any non-empty tooltip text enables _make_custom_tooltip.
	tooltip_text = " "


func set_data(breakdown: Dictionary, nation: Nation, province_count: int, rules: GameRules) -> void:
	_breakdown = breakdown
	_last_month = nation.last_month_balance()
	_province_count = province_count
	_admin_rate = rules.administration_upkeep_per_province_monthly
	var balance: int = Money.from_ducats(breakdown["balance"])
	text = Money.format_signed(balance)
	add_theme_color_override("font_color", UiTheme.POSITIVE if balance >= 0 else UiTheme.NEGATIVE)


func _make_custom_tooltip(_for_text: String) -> Object:
	if _breakdown.is_empty():
		return null
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 6)
	box.add_child(UiTheme.label("Previsione del prossimo mese", "Caption", true))
	var grid := GridContainer.new()
	grid.columns = 2
	grid.add_theme_constant_override("h_separation", 28)
	grid.add_theme_constant_override("v_separation", 2)
	var rows: Array[Array] = [
		["Tasse", _breakdown["tax"]],
		["Produzione", _breakdown["production"]],
		["Corte", -float(_breakdown["court"])],
		["Amministrazione (%d × %s)" % [_province_count, Money.format(Money.from_ducats(_admin_rate), 2)], -float(_breakdown["administration"])],
	]
	for row: Array in rows:
		grid.add_child(UiTheme.label(row[0]))
		grid.add_child(_amount(Money.from_ducats(row[1])))
	box.add_child(grid)
	box.add_child(UiTheme.rule())
	var total := HBoxContainer.new()
	var total_label := UiTheme.label("Saldo")
	total_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	total.add_child(total_label)
	total.add_child(_amount(Money.from_ducats(_breakdown["balance"])))
	box.add_child(total)
	box.add_child(UiTheme.label("Mese scorso: %s · formule in docs/formulas.md" % Money.format_signed(_last_month), "Note"))
	return box


static func _amount(millis: int) -> Label:
	var result := UiTheme.label(Money.format_signed(millis))
	result.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	result.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	return result
