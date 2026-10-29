class_name GameRules
extends RefCounted
## Tunable rule values, loaded from data/rules/*.json.
##
## Every formula that reads these values is documented in docs/formulas.md.

const DEFAULT_DIR: String = "res://data/rules"

# Economy (economy.json)
var tax_income_per_base_tax_yearly: float = 1.0
var production_income_per_base_production_yearly: float = 0.5
var court_upkeep_monthly: float = 0.5
var administration_upkeep_per_province_monthly: float = 0.05

# Campaign (campaign.json)
var campaign_end_date: GameDate = GameDate.new(1821, 12, 31)

# Display names, key -> name (governments.json, terrains.json). Descriptive only.
var government_names: Dictionary[String, String] = {}
var terrain_names: Dictionary[String, String] = {}


static func load_from_dir(dir: String, errors: PackedStringArray) -> GameRules:
	var rules := GameRules.new()

	var economy := JsonDocument.read(dir.path_join("economy.json"))
	if not economy.ok() or typeof(economy.data) != TYPE_DICTIONARY:
		errors.append(economy.error if not economy.ok() else "economy.json must be an object.")
	else:
		var e: Dictionary = economy.data
		var ctx: String = "economy.json"
		rules.tax_income_per_base_tax_yearly = JsonDocument.get_number(e, "tax_income_per_base_tax_yearly", ctx, errors)
		rules.production_income_per_base_production_yearly = JsonDocument.get_number(e, "production_income_per_base_production_yearly", ctx, errors)
		rules.court_upkeep_monthly = JsonDocument.get_number(e, "court_upkeep_monthly", ctx, errors)
		rules.administration_upkeep_per_province_monthly = JsonDocument.get_number(e, "administration_upkeep_per_province_monthly", ctx, errors)

	var campaign := JsonDocument.read(dir.path_join("campaign.json"))
	if not campaign.ok() or typeof(campaign.data) != TYPE_DICTIONARY:
		errors.append(campaign.error if not campaign.ok() else "campaign.json must be an object.")
	else:
		var text: String = JsonDocument.get_string(campaign.data, "end_date", "campaign.json", errors)
		var end_date: GameDate = GameDate.from_iso(text)
		if end_date == null:
			errors.append("campaign.json: 'end_date' must be a valid YYYY-MM-DD date.")
		else:
			rules.campaign_end_date = end_date

	_load_names(dir.path_join("governments.json"), rules.government_names, errors)
	_load_names(dir.path_join("terrains.json"), rules.terrain_names, errors)

	for pair: Array in [
		["tax_income_per_base_tax_yearly", rules.tax_income_per_base_tax_yearly],
		["production_income_per_base_production_yearly", rules.production_income_per_base_production_yearly],
		["court_upkeep_monthly", rules.court_upkeep_monthly],
		["administration_upkeep_per_province_monthly", rules.administration_upkeep_per_province_monthly],
	]:
		var value: float = pair[1]
		if value < 0.0:
			errors.append("economy.json: '%s' cannot be negative." % pair[0])
	return rules


## Reads {"key": {"name": "Display name"}, ...} into `target`.
static func _load_names(path: String, target: Dictionary[String, String], errors: PackedStringArray) -> void:
	var file: String = path.get_file()
	var doc := JsonDocument.read(path)
	if not doc.ok() or typeof(doc.data) != TYPE_DICTIONARY:
		errors.append(doc.error if not doc.ok() else "%s must be an object." % file)
		return
	var entries: Dictionary = doc.data
	for key: Variant in entries:
		var entry: Variant = entries[key]
		if typeof(entry) != TYPE_DICTIONARY:
			errors.append("%s: '%s' must be an object." % [file, key])
			continue
		target[str(key)] = JsonDocument.get_string(entry, "name", "%s/%s" % [file, key], errors)


func government_name(key: String) -> String:
	return government_names.get(key, key)


func terrain_name(key: String) -> String:
	return terrain_names.get(key, key)
