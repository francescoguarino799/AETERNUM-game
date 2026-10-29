extends TestCase

const TEMP_DIR: String = "user://test_saves"


func after_each() -> void:
	if not DirAccess.dir_exists_absolute(TEMP_DIR):
		return
	for file: String in DirAccess.get_files_at(TEMP_DIR):
		DirAccess.remove_absolute(TEMP_DIR.path_join(file))


func _new_session() -> GameSession:
	var result: GameSession.Result = GameSession.create("demo_1444", "VEN")
	assert_no_errors(result.errors, "demo session")
	return result.session


func test_round_trip_preserves_state() -> void:
	var session := _new_session()
	if session == null:
		return
	session.simulation.advance_days(75)
	session.world().transfer_province("ferrara", "VEN")
	session.world().get_province("venezia").base_production = 12
	var path: String = TEMP_DIR.path_join("round_trip.json")
	assert_eq(SaveGame.write(session, path), "")

	var loaded: GameSession.Result = SaveGame.read(path)
	assert_no_errors(loaded.errors)
	if not loaded.ok():
		return
	var copy: GameSession = loaded.session
	assert_eq(copy.simulation.date.to_iso(), session.simulation.date.to_iso())
	assert_eq(copy.player_tag, "VEN")
	assert_eq(copy.world().get_province("ferrara").owner_tag, "VEN")
	assert_eq(copy.world().get_province("venezia").base_production, 12)
	for nation: Nation in session.world().nations.values():
		var restored: Nation = copy.world().get_nation(nation.tag)
		assert_eq(restored.treasury, nation.treasury, "treasury of %s is bit-exact" % nation.tag)
		assert_eq(restored.last_month_income, nation.last_month_income)
	assert_false(copy.world().get_province("venezia").polygons.is_empty(), "geometry is rebuilt from the scenario")


func test_loaded_game_continues_identically() -> void:
	var session := _new_session()
	if session == null:
		return
	session.simulation.advance_days(40)
	var path: String = TEMP_DIR.path_join("continue.json")
	SaveGame.write(session, path)
	var copy: GameSession = SaveGame.read(path).session
	session.simulation.advance_days(400)
	copy.simulation.advance_days(400)
	assert_eq(copy.simulation.date.to_iso(), session.simulation.date.to_iso())
	assert_eq(copy.world().get_nation("NAP").treasury, session.world().get_nation("NAP").treasury, "determinism after load")


func test_overwriting_an_existing_save() -> void:
	var session := _new_session()
	if session == null:
		return
	var path: String = TEMP_DIR.path_join("slot.json")
	assert_eq(SaveGame.write(session, path), "")
	session.simulation.advance_days(31)
	assert_eq(SaveGame.write(session, path), "")
	assert_eq(SaveGame.read(path).session.simulation.date.to_iso(), "1444-02-01")
	assert_false(FileAccess.file_exists(path + ".tmp"), "temporary file is cleaned up")


func test_rejects_newer_version() -> void:
	var data: Dictionary = SaveGame.serialize(_new_session())
	data["version"] = SaveGame.VERSION + 1
	assert_error_contains(SaveGame.deserialize(data).errors, "newer than this build")


func test_rejects_foreign_file() -> void:
	assert_error_contains(SaveGame.deserialize({"hello": "world"}).errors, "Not an AETERNUM save")
	assert_error_contains(SaveGame.deserialize([1, 2, 3]).errors, "Not an AETERNUM save")


func test_rejects_inconsistent_content() -> void:
	var data: Dictionary = SaveGame.serialize(_new_session())
	(data["provinces"] as Dictionary)["atlantide"] = {"owner": "VEN", "base_tax": 1, "base_production": 1, "base_manpower": 1}
	assert_error_contains(SaveGame.deserialize(data).errors, "province 'atlantide'")

	data = SaveGame.serialize(_new_session())
	((data["provinces"] as Dictionary)["roma"] as Dictionary)["owner"] = "ZZZ"
	assert_error_contains(SaveGame.deserialize(data).errors, "unknown owner 'ZZZ'")

	data = SaveGame.serialize(_new_session())
	data["date"] = "1900-01-01"
	assert_error_contains(SaveGame.deserialize(data).errors, "outside the campaign")


func test_scenario_id_cannot_escape_data_directory() -> void:
	var data: Dictionary = SaveGame.serialize(_new_session())
	data["scenario_id"] = "../../tests/unit"
	assert_error_contains(SaveGame.deserialize(data).errors, "Invalid scenario id")


func test_corrupted_file_is_reported() -> void:
	DirAccess.make_dir_recursive_absolute(TEMP_DIR)
	var path: String = TEMP_DIR.path_join("corrupt.json")
	var file := FileAccess.open(path, FileAccess.WRITE)
	file.store_string("{\"format\": \"aeternum-save\", ")
	file.close()
	var result: GameSession.Result = SaveGame.read(path)
	assert_false(result.ok())
	assert_error_contains(result.errors, "corrupt.json")


func test_missing_file_is_reported() -> void:
	assert_error_contains(SaveGame.read(TEMP_DIR.path_join("nope.json")).errors, "file not found")
