class_name Nation
extends RefCounted
## A playable state. Static identity plus the mutable state treasury.

## Three uppercase letters, unique per scenario (e.g. "VEN").
var tag: String
var name: String
## Compact name for map labels; falls back to `name`.
var short_name: String = ""
var color: Color = Color.GRAY
## Government category key (see data/rules/governments.json).
var government: String = ""
var capital_id: String = ""

## Money amounts are fixed-point thousandths of a ducat (see Money).
var treasury: int = 0
## Ledger of the last monthly settlement, kept for the UI and for saves.
var last_month_income: int = 0
var last_month_expenses: int = 0


func display_short_name() -> String:
	return name if short_name.is_empty() else short_name


func last_month_balance() -> int:
	return last_month_income - last_month_expenses


func validate() -> PackedStringArray:
	var errors := PackedStringArray()
	if not is_valid_tag(tag):
		errors.append("Nation tag '%s' must be exactly three uppercase letters." % tag)
	if name.strip_edges().is_empty():
		errors.append("Nation '%s' has no name." % tag)
	return errors


static func is_valid_tag(value: String) -> bool:
	if value.length() != 3:
		return false
	for i: int in 3:
		var c: String = value[i]
		if c < "A" or c > "Z":
			return false
	return true
