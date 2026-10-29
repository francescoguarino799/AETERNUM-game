class_name SaveGame
extends RefCounted
## JSON save files (format described in docs/save-format.md).
##
## A save stores only mutable state. Static data (names, map, colors) is
## reloaded from the scenario, so saves stay small and data fixes apply to
## old saves. The scenario must therefore still exist when loading.

const FORMAT: String = "aeternum-save"
## Bump on any incompatible change and add a migration in _migrate().
const VERSION: int = 1
const SAVE_DIR: String = "user://saves"
const QUICKSAVE_NAME: String = "partita_rapida"


static func quicksave_path() -> String:
	return SAVE_DIR.path_join(QUICKSAVE_NAME + ".json")


static func serialize(session: GameSession) -> Dictionary:
	var world: WorldState = session.world()
	var nations := {}
	for nation: Nation in world.nations.values():
		nations[nation.tag] = {
			"treasury_millis": nation.treasury,
			"last_month_income_millis": nation.last_month_income,
			"last_month_expenses_millis": nation.last_month_expenses,
		}
	var provinces := {}
	for province: Province in world.provinces.values():
		provinces[province.id] = {
			"owner": province.owner_tag,
			"base_tax": province.base_tax,
			"base_production": province.base_production,
			"base_manpower": province.base_manpower,
		}
	return {
		"format": FORMAT,
		"version": VERSION,
		"game_version": str(ProjectSettings.get_setting("application/config/version", "")),
		"scenario_id": session.scenario_id,
		"date": session.simulation.date.to_iso(),
		"player_tag": session.player_tag,
		"nations": nations,
		"provinces": provinces,
	}


## Returns an empty string on success, otherwise the error message.
static func write(session: GameSession, path: String) -> String:
	var dir: String = path.get_base_dir()
	var mkdir_error: Error = DirAccess.make_dir_recursive_absolute(dir)
	if mkdir_error != OK:
		return "Cannot create %s (%s)." % [dir, error_string(mkdir_error)]
	# Write next to the target and rename, so a crash never leaves half a save.
	var temp_path: String = path + ".tmp"
	var file := FileAccess.open(temp_path, FileAccess.WRITE)
	if file == null:
		return "Cannot write %s (%s)." % [temp_path, error_string(FileAccess.get_open_error())]
	file.store_string(JSON.stringify(serialize(session), "\t"))
	file.close()
	if FileAccess.file_exists(path):
		DirAccess.remove_absolute(path)
	var rename_error: Error = DirAccess.rename_absolute(temp_path, path)
	if rename_error != OK:
		return "Cannot finalize %s (%s)." % [path, error_string(rename_error)]
	return ""


static func read(path: String) -> GameSession.Result:
	var doc := JsonDocument.read(path)
	if not doc.ok():
		var failed := GameSession.Result.new()
		failed.errors.append(doc.error)
		return failed
	return deserialize(doc.data)


static func deserialize(data: Variant) -> GameSession.Result:
	var result := GameSession.Result.new()
	var errors: PackedStringArray = result.errors
	if typeof(data) != TYPE_DICTIONARY or (data as Dictionary).get("format") != FORMAT:
		errors.append("Not an AETERNUM save file.")
		return result
	var save: Dictionary = _migrate(data, errors)
	if not errors.is_empty():
		return result

	var scenario_id: String = JsonDocument.get_string(save, "scenario_id", "save", errors)
	var player_tag: String = JsonDocument.get_string(save, "player_tag", "save", errors)
	var date: GameDate = GameDate.from_iso(JsonDocument.get_string(save, "date", "save", errors))
	if date == null:
		errors.append("save: 'date' is not a valid date.")
	if not errors.is_empty():
		return result

	var created: GameSession.Result = GameSession.create(scenario_id, player_tag)
	if not created.ok():
		errors.append_array(created.errors)
		return result
	var session: GameSession = created.session
	var world: WorldState = session.world()
	if date.is_before(session.start_date) or session.simulation.rules.campaign_end_date.is_before(date):
		errors.append("save: date %s is outside the campaign." % date.to_iso())
		return result

	_apply_nations(save.get("nations"), world, errors)
	_apply_provinces(save.get("provinces"), world, errors)
	if not errors.is_empty():
		return result
	errors.append_array(world.validate())
	if not errors.is_empty():
		return result
	session.simulation.date = date
	result.session = session
	return result


static func _migrate(data: Dictionary, errors: PackedStringArray) -> Dictionary:
	var version: Variant = data.get("version")
	if typeof(version) != TYPE_FLOAT and typeof(version) != TYPE_INT:
		errors.append("save: missing version.")
		return data
	if int(version) > VERSION:
		errors.append("save: version %d is newer than this build supports (%d)." % [int(version), VERSION])
	elif int(version) < 1:
		errors.append("save: unknown version %d." % int(version))
	# Version 1 is current: nothing to migrate yet.
	return data


static func _apply_nations(entries: Variant, world: WorldState, errors: PackedStringArray) -> void:
	if typeof(entries) != TYPE_DICTIONARY:
		errors.append("save: 'nations' must be an object.")
		return
	for tag: Variant in entries:
		var nation: Nation = world.get_nation(str(tag))
		var entry: Variant = (entries as Dictionary)[tag]
		if nation == null or typeof(entry) != TYPE_DICTIONARY:
			errors.append("save: unknown or malformed nation '%s'." % tag)
			continue
		var ctx: String = "save/nations/%s" % tag
		nation.treasury = JsonDocument.get_int(entry, "treasury_millis", ctx, errors)
		nation.last_month_income = JsonDocument.get_int(entry, "last_month_income_millis", ctx, errors)
		nation.last_month_expenses = JsonDocument.get_int(entry, "last_month_expenses_millis", ctx, errors)


static func _apply_provinces(entries: Variant, world: WorldState, errors: PackedStringArray) -> void:
	if typeof(entries) != TYPE_DICTIONARY:
		errors.append("save: 'provinces' must be an object.")
		return
	for id: Variant in entries:
		var province: Province = world.get_province(str(id))
		var entry: Variant = (entries as Dictionary)[id]
		if province == null or typeof(entry) != TYPE_DICTIONARY:
			errors.append("save: unknown or malformed province '%s'." % id)
			continue
		var ctx: String = "save/provinces/%s" % id
		province.owner_tag = JsonDocument.get_string(entry, "owner", ctx, errors)
		province.base_tax = JsonDocument.get_int(entry, "base_tax", ctx, errors)
		province.base_production = JsonDocument.get_int(entry, "base_production", ctx, errors)
		province.base_manpower = JsonDocument.get_int(entry, "base_manpower", ctx, errors)
