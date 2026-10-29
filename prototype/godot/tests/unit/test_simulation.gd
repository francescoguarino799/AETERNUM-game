extends TestCase

var settlements: int = 0
var days: int = 0


func _simulation(start: GameDate, end: GameDate = GameDate.new(1821, 12, 31)) -> Simulation:
	var rules := GameRules.new()
	rules.campaign_end_date = end
	var world := WorldState.new()
	var nation := Nation.new()
	nation.tag = "AAA"
	world.add_nation(nation)
	var province := Province.new()
	province.id = "a"
	province.owner_tag = "AAA"
	province.base_tax = 12
	province.base_production = 1
	world.add_province(province)
	var simulation := Simulation.new(world, rules, start)
	simulation.month_settled.connect(func(_date: GameDate) -> void: settlements += 1)
	simulation.day_advanced.connect(func(_date: GameDate) -> void: days += 1)
	return simulation


func before_each() -> void:
	settlements = 0
	days = 0


func test_advance_day_moves_date() -> void:
	var simulation := _simulation(GameDate.new(1444, 1, 1))
	assert_true(simulation.advance_day())
	assert_eq(simulation.date.to_iso(), "1444-01-02")
	assert_eq(days, 1)
	assert_eq(settlements, 0)


func test_month_is_settled_on_first_day() -> void:
	var simulation := _simulation(GameDate.new(1444, 1, 30))
	simulation.advance_day()
	assert_eq(settlements, 0, "31 January: no settlement yet")
	simulation.advance_day()
	assert_eq(simulation.date.to_iso(), "1444-02-01")
	assert_eq(settlements, 1)


func test_one_year_has_twelve_settlements() -> void:
	var simulation := _simulation(GameDate.new(1444, 1, 1))
	assert_eq(simulation.advance_days(366), 366)
	assert_eq(simulation.date.to_iso(), "1445-01-01")
	assert_eq(settlements, 12)
	# Income: 12 tax * 1.0 / 12 + 1 production * 0.5 / 12 = 1.041666 -> 1042 millis.
	# Expenses: court 0.5 + one province * 0.05 = 550 millis.
	assert_eq(simulation.world.get_nation("AAA").treasury, (1042 - 550) * 12)


func test_campaign_end_stops_time() -> void:
	var simulation := _simulation(GameDate.new(1821, 12, 29))
	var ended: Array[bool] = [false]
	simulation.campaign_ended.connect(func(_date: GameDate) -> void: ended[0] = true)
	assert_eq(simulation.advance_days(10), 2)
	assert_eq(simulation.date.to_iso(), "1821-12-31")
	assert_true(simulation.has_ended())
	assert_true(ended[0])
	assert_false(simulation.advance_day())
	assert_eq(simulation.date.to_iso(), "1821-12-31")


func test_session_rejects_unknown_player() -> void:
	var result: GameSession.Result = GameSession.create("demo_1444", "ZZZ")
	assert_false(result.ok())
	assert_error_contains(result.errors, "Unknown player nation 'ZZZ'")


func test_session_for_demo_scenario() -> void:
	var result: GameSession.Result = GameSession.create("demo_1444", "VEN")
	assert_no_errors(result.errors)
	if not result.ok():
		return
	assert_eq(result.session.player_nation().tag, "VEN")
	assert_eq(result.session.simulation.date.to_iso(), "1444-01-01")
