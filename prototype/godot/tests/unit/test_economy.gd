extends TestCase

var rules: GameRules
var world: WorldState


func before_each() -> void:
	rules = GameRules.new()
	rules.tax_income_per_base_tax_yearly = 1.2
	rules.production_income_per_base_production_yearly = 0.6
	rules.court_upkeep_monthly = 0.5
	rules.administration_upkeep_per_province_monthly = 0.1
	world = WorldState.new()
	for tag: String in ["AAA", "BBB"]:
		var nation := Nation.new()
		nation.tag = tag
		nation.name = tag
		nation.treasury = 10000
		world.add_nation(nation)
	for pair: Array in [["a1", 5, 4], ["a2", 1, 2]]:
		var province := Province.new()
		province.id = pair[0]
		province.owner_tag = "AAA"
		province.base_tax = pair[1]
		province.base_production = pair[2]
		world.add_province(province)


func test_province_income_formula() -> void:
	var province: Province = world.get_province("a1")
	assert_almost_eq(Economy.province_monthly_tax(province, rules), 5 * 1.2 / 12.0)
	assert_almost_eq(Economy.province_monthly_production(province, rules), 4 * 0.6 / 12.0)
	assert_almost_eq(Economy.province_monthly_income(province, rules), 0.5 + 0.2)


func test_nation_breakdown() -> void:
	var b: Dictionary = Economy.monthly_breakdown(world, "AAA", rules)
	# tax: (5 + 1) * 1.2 / 12 = 0.6; production: (4 + 2) * 0.6 / 12 = 0.3
	assert_almost_eq(b["tax"], 0.6)
	assert_almost_eq(b["production"], 0.3)
	assert_almost_eq(b["income"], 0.9)
	assert_almost_eq(b["court"], 0.5)
	assert_almost_eq(b["administration"], 0.2)
	assert_almost_eq(b["expenses"], 0.7)
	assert_almost_eq(b["balance"], 0.2)


func test_landless_nation_has_no_budget() -> void:
	var b: Dictionary = Economy.monthly_breakdown(world, "BBB", rules)
	assert_almost_eq(b["income"], 0.0)
	assert_almost_eq(b["expenses"], 0.0)


func test_settle_month_updates_treasury_and_ledger() -> void:
	Economy.settle_month(world, rules)
	var a: Nation = world.get_nation("AAA")
	assert_eq(a.treasury, 10200)
	assert_eq(a.last_month_income, 900)
	assert_eq(a.last_month_expenses, 700)
	assert_eq(world.get_nation("BBB").treasury, 10000)


func test_settlement_rounds_to_thousandths() -> void:
	rules.tax_income_per_base_tax_yearly = 1.0
	rules.production_income_per_base_production_yearly = 0.0
	# (5 + 2) tax * 1.0 / 12 = 0.58333... ducats, stored once as 583 millis.
	world.get_province("a2").base_tax = 2
	Economy.settle_month(world, rules)
	assert_eq(world.get_nation("AAA").last_month_income, 583, "7/12 ducat = 0.58333 -> 583 millis")


func test_treasury_may_go_negative() -> void:
	rules.court_upkeep_monthly = 20.0
	Economy.settle_month(world, rules)
	assert_true(world.get_nation("AAA").treasury < 0)


func test_default_rule_files_load() -> void:
	var errors := PackedStringArray()
	var loaded: GameRules = GameRules.load_from_dir(GameRules.DEFAULT_DIR, errors)
	assert_no_errors(errors)
	assert_almost_eq(loaded.tax_income_per_base_tax_yearly, 1.0)
	assert_eq(loaded.campaign_end_date.to_iso(), "1821-12-31")
	assert_eq(loaded.government_name("republic"), "Repubblica")
	assert_eq(loaded.government_name("unknown_key"), "unknown_key", "falls back to the key")
