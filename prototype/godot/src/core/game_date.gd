class_name GameDate
extends RefCounted
## Immutable calendar date used by the simulation.
##
## Uses the proleptic Gregorian calendar, including leap years, for the whole
## 1444-1821 span. Historical Julian dates are not converted (see docs/formulas.md).

const MONTH_NAMES_IT: PackedStringArray = [
	"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno",
	"luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre",
]

var year: int:
	get:
		return _year
var month: int:
	get:
		return _month
var day: int:
	get:
		return _day

var _year: int
var _month: int
var _day: int


func _init(p_year: int = 1444, p_month: int = 1, p_day: int = 1) -> void:
	assert(is_valid(p_year, p_month, p_day), "Invalid date %d-%d-%d" % [p_year, p_month, p_day])
	_year = p_year
	_month = p_month
	_day = p_day


static func is_leap_year(y: int) -> bool:
	return (y % 4 == 0 and y % 100 != 0) or y % 400 == 0


static func days_in_month(y: int, m: int) -> int:
	match m:
		2:
			return 29 if is_leap_year(y) else 28
		4, 6, 9, 11:
			return 30
		_:
			return 31


static func is_valid(y: int, m: int, d: int) -> bool:
	if y < 1 or m < 1 or m > 12 or d < 1:
		return false
	return d <= days_in_month(y, m)


## Parses "YYYY-MM-DD". Returns null when the text is not a valid date.
static func from_iso(text: String) -> GameDate:
	var parts: PackedStringArray = text.strip_edges().split("-")
	if parts.size() != 3:
		return null
	for part: String in parts:
		if not part.is_valid_int():
			return null
	var y: int = parts[0].to_int()
	var m: int = parts[1].to_int()
	var d: int = parts[2].to_int()
	if not is_valid(y, m, d):
		return null
	return GameDate.new(y, m, d)


func next_day() -> GameDate:
	if _day < days_in_month(_year, _month):
		return GameDate.new(_year, _month, _day + 1)
	if _month < 12:
		return GameDate.new(_year, _month + 1, 1)
	return GameDate.new(_year + 1, 1, 1)


func add_days(count: int) -> GameDate:
	assert(count >= 0, "add_days only moves forward")
	var result: GameDate = self
	for i: int in count:
		result = result.next_day()
	return result


## Days elapsed since 0001-01-01 (day 0). Useful for comparisons and spans.
@warning_ignore("integer_division")
func to_ordinal() -> int:
	var y: int = _year - 1
	var total: int = y * 365 + y / 4 - y / 100 + y / 400
	for m: int in range(1, _month):
		total += days_in_month(_year, m)
	return total + _day - 1


func compare(other: GameDate) -> int:
	var a: int = to_ordinal()
	var b: int = other.to_ordinal()
	if a == b:
		return 0
	return -1 if a < b else 1


func equals(other: GameDate) -> bool:
	return other != null and compare(other) == 0


func is_before(other: GameDate) -> bool:
	return compare(other) < 0


func is_first_of_month() -> bool:
	return _day == 1


func to_iso() -> String:
	return "%04d-%02d-%02d" % [_year, _month, _day]


func to_long_string_it() -> String:
	return "%d %s %d" % [_day, MONTH_NAMES_IT[_month - 1], _year]


func _to_string() -> String:
	return to_iso()
