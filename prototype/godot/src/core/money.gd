class_name Money
extends RefCounted
## Fixed-point money: every stored amount is an int of thousandths of a ducat.
##
## Floats are used only inside a single monthly calculation and rounded once
## when the result is applied, so treasuries are exact in saves and identical
## on every platform (docs/formulas.md, "Valuta").

const MILLIS_PER_DUCAT: int = 1000


static func from_ducats(ducats: float) -> int:
	return roundi(ducats * MILLIS_PER_DUCAT)


static func to_ducats(millis: int) -> float:
	return float(millis) / MILLIS_PER_DUCAT


## "1.234,5" style with one decimal, Italian separators.
static func format(millis: int, decimals: int = 1) -> String:
	var negative: bool = millis < 0
	var text: String = String.num(absf(to_ducats(millis)), decimals)
	if decimals > 0 and not text.contains("."):
		text += "." + "0".repeat(decimals)
	var parts: PackedStringArray = text.split(".")
	var whole: String = parts[0]
	var grouped: String = ""
	while whole.length() > 3:
		grouped = "." + whole.right(3) + grouped
		whole = whole.left(whole.length() - 3)
	grouped = whole + grouped
	if parts.size() > 1:
		grouped += "," + parts[1]
	return ("-" if negative else "") + grouped


static func format_signed(millis: int, decimals: int = 2) -> String:
	return ("+" if millis >= 0 else "") + format(millis, decimals)
