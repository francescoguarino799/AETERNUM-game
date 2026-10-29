extends TestCase

const TEMP_DIR: String = "user://test_scenarios/broken"


func after_each() -> void:
	if not DirAccess.dir_exists_absolute(TEMP_DIR):
		return
	for file: String in DirAccess.get_files_at(TEMP_DIR):
		DirAccess.remove_absolute(TEMP_DIR.path_join(file))


func _write(file: String, data: Variant) -> void:
	DirAccess.make_dir_recursive_absolute(TEMP_DIR)
	var handle := FileAccess.open(TEMP_DIR.path_join(file), FileAccess.WRITE)
	handle.store_string(data if typeof(data) == TYPE_STRING else JSON.stringify(data))
	handle.close()


func _write_valid_scenario() -> void:
	_write("scenario.json", {"id": "broken", "name": "Broken", "start_date": "1444-01-01", "map": "demo_peninsula"})
	_write("nations.json", {"nations": [
		{"tag": "AAA", "name": "A", "color": "#112233", "government": "monarchy", "capital": "torino", "treasury": 10},
	]})
	_write("provinces.json", {"provinces": [
		{"id": "torino", "name": "Torino", "owner": "AAA", "site": [225, 258], "base_tax": 3, "base_production": 3, "base_manpower": 3},
	]})


func test_demo_scenario_loads() -> void:
	var loaded: ScenarioLoader.Result = ScenarioLoader.load_scenario(ScenarioLoader.scenario_dir("demo_1444"))
	assert_no_errors(loaded.errors)
	assert_true(loaded.ok())
	if not loaded.ok():
		return
	assert_eq(loaded.scenario_id, "demo_1444")
	assert_eq(loaded.start_date.to_iso(), "1444-01-01")
	assert_eq(loaded.world.nations.size(), 13)
	assert_eq(loaded.world.provinces.size(), 46)
	var venice: Nation = loaded.world.get_nation("VEN")
	assert_eq(venice.name, "Repubblica di Venezia")
	assert_eq(venice.capital_id, "venezia")
	assert_eq(venice.treasury, 120000, "120 ducats in thousandths")
	assert_eq(loaded.world.provinces_of("VEN").size(), 5)


func test_minimal_valid_scenario_loads() -> void:
	_write_valid_scenario()
	var loaded: ScenarioLoader.Result = ScenarioLoader.load_scenario(TEMP_DIR)
	assert_no_errors(loaded.errors)
	assert_true(loaded.ok())


func test_unknown_owner_is_rejected() -> void:
	_write_valid_scenario()
	_write("provinces.json", {"provinces": [
		{"id": "torino", "name": "Torino", "owner": "ZZZ", "site": [225, 258], "base_tax": 3, "base_production": 3, "base_manpower": 3},
	]})
	var loaded: ScenarioLoader.Result = ScenarioLoader.load_scenario(TEMP_DIR)
	assert_false(loaded.ok())
	assert_error_contains(loaded.errors, "unknown owner 'ZZZ'")


func test_duplicate_province_is_rejected() -> void:
	_write_valid_scenario()
	var entry: Dictionary = {"id": "torino", "name": "Torino", "owner": "AAA", "site": [225, 258], "base_tax": 3, "base_production": 3, "base_manpower": 3}
	_write("provinces.json", {"provinces": [entry, entry]})
	assert_error_contains(ScenarioLoader.load_scenario(TEMP_DIR).errors, "duplicate province id 'torino'")


func test_wrong_types_are_reported_not_crashing() -> void:
	_write_valid_scenario()
	_write("provinces.json", {"provinces": [
		{"id": "torino", "name": "Torino", "owner": "AAA", "site": "here", "base_tax": "many", "base_production": 2.5, "base_manpower": 3},
	]})
	var errors: PackedStringArray = ScenarioLoader.load_scenario(TEMP_DIR).errors
	assert_error_contains(errors, "'site' must be [x, y]")
	assert_error_contains(errors, "'base_tax' must be a number")
	assert_error_contains(errors, "'base_production' must be a whole number")


func test_invalid_json_reports_line() -> void:
	_write_valid_scenario()
	_write("nations.json", "{\n\"nations\": [\n}")
	assert_error_contains(ScenarioLoader.load_scenario(TEMP_DIR).errors, "nations.json:")


func test_invalid_start_date_and_color() -> void:
	_write_valid_scenario()
	_write("scenario.json", {"id": "broken", "name": "Broken", "start_date": "1444-02-30", "map": "demo_peninsula"})
	assert_error_contains(ScenarioLoader.load_scenario(TEMP_DIR).errors, "start_date")
	_write_valid_scenario()
	_write("nations.json", {"nations": [
		{"tag": "AAA", "name": "A", "color": "purple-ish", "government": "monarchy", "capital": "torino", "treasury": 10},
	]})
	assert_error_contains(ScenarioLoader.load_scenario(TEMP_DIR).errors, "'color'")


func test_map_id_cannot_be_a_path() -> void:
	_write_valid_scenario()
	_write("scenario.json", {"id": "broken", "name": "Broken", "start_date": "1444-01-01", "map": "../scenarios/demo_1444"})
	assert_error_contains(ScenarioLoader.load_scenario(TEMP_DIR).errors, "'map' must be a lowercase snake_case id")


func test_site_in_the_sea_is_rejected() -> void:
	_write_valid_scenario()
	_write("provinces.json", {"provinces": [
		{"id": "torino", "name": "Torino", "owner": "AAA", "site": [5, 1300], "base_tax": 3, "base_production": 3, "base_manpower": 3},
	]})
	assert_error_contains(ScenarioLoader.load_scenario(TEMP_DIR).errors, "outside every landmass")
