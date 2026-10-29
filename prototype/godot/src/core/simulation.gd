class_name Simulation
extends RefCounted
## Advances the world one day at a time. Knows nothing about rendering.

signal day_advanced(date: GameDate)
## Emitted after the monthly settlement, with the first day of the new month.
signal month_settled(date: GameDate)
signal campaign_ended(date: GameDate)

var world: WorldState
var rules: GameRules
var date: GameDate


func _init(p_world: WorldState, p_rules: GameRules, p_date: GameDate) -> void:
	world = p_world
	rules = p_rules
	date = p_date


func has_ended() -> bool:
	return not date.is_before(rules.campaign_end_date)


## Moves to the next day. Returns false (and does nothing) once the campaign is over.
func advance_day() -> bool:
	if has_ended():
		return false
	date = date.next_day()
	if date.is_first_of_month():
		Economy.settle_month(world, rules)
		month_settled.emit(date)
	day_advanced.emit(date)
	if has_ended():
		campaign_ended.emit(date)
	return true


func advance_days(count: int) -> int:
	var advanced: int = 0
	for i: int in count:
		if not advance_day():
			break
		advanced += 1
	return advanced
