class_name Economy
extends RefCounted
## Monthly state budget. Formulas are documented in docs/formulas.md.


static func province_monthly_tax(province: Province, rules: GameRules) -> float:
	return province.base_tax * rules.tax_income_per_base_tax_yearly / 12.0


static func province_monthly_production(province: Province, rules: GameRules) -> float:
	return province.base_production * rules.production_income_per_base_production_yearly / 12.0


static func province_monthly_income(province: Province, rules: GameRules) -> float:
	return province_monthly_tax(province, rules) + province_monthly_production(province, rules)


## Itemised forecast for the coming month; the UI shows it as-is.
static func monthly_breakdown(world: WorldState, tag: String, rules: GameRules) -> Dictionary:
	var owned: Array[Province] = world.provinces_of(tag)
	var tax: float = 0.0
	var production: float = 0.0
	for province: Province in owned:
		tax += province_monthly_tax(province, rules)
		production += province_monthly_production(province, rules)
	var court: float = 0.0
	var administration: float = 0.0
	# A nation without land has no state apparatus left to pay for.
	if not owned.is_empty():
		court = rules.court_upkeep_monthly
		administration = rules.administration_upkeep_per_province_monthly * owned.size()
	return {
		"tax": tax,
		"production": production,
		"income": tax + production,
		"court": court,
		"administration": administration,
		"expenses": court + administration,
		"balance": tax + production - court - administration,
	}


## Applies one month of income and expenses to every nation.
## Income and expenses are each rounded once to fixed-point (Money).
static func settle_month(world: WorldState, rules: GameRules) -> void:
	for nation: Nation in world.nations.values():
		var breakdown: Dictionary = monthly_breakdown(world, nation.tag, rules)
		nation.last_month_income = Money.from_ducats(breakdown["income"])
		nation.last_month_expenses = Money.from_ducats(breakdown["expenses"])
		nation.treasury += nation.last_month_balance()
