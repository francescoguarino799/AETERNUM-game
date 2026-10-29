class_name ScenarioLoader
extends RefCounted
## Builds a fresh WorldState from a scenario directory (see docs/data-format.md).

const SCENARIOS_DIR: String = "res://data/scenarios"
const MAPS_DIR: String = "res://data/maps"


class Result:
	extends RefCounted
	var scenario_id: String = ""
	var scenario_name: String = ""
	var description: String = ""
	var start_date: GameDate = null
	var map_size: Vector2 = Vector2.ZERO
	var world: WorldState = null
	var errors := PackedStringArray()

	func ok() -> bool:
		return errors.is_empty() and world != null


static func scenario_dir(scenario_id: String) -> String:
	return SCENARIOS_DIR.path_join(scenario_id)


static func load_scenario(dir: String) -> Result:
	var result := Result.new()
	var errors: PackedStringArray = result.errors

	var header := JsonDocument.read(dir.path_join("scenario.json"))
	if not header.ok() or typeof(header.data) != TYPE_DICTIONARY:
		errors.append(header.error if not header.ok() else "scenario.json must be an object.")
		return result
	var h: Dictionary = header.data
	result.scenario_id = JsonDocument.get_string(h, "id", "scenario.json", errors)
	result.scenario_name = JsonDocument.get_string(h, "name", "scenario.json", errors)
	result.description = JsonDocument.get_string(h, "description", "scenario.json", errors, false)
	result.start_date = GameDate.from_iso(JsonDocument.get_string(h, "start_date", "scenario.json", errors))
	if result.start_date == null:
		errors.append("scenario.json: 'start_date' must be a valid YYYY-MM-DD date.")
	var map_id: String = JsonDocument.get_string(h, "map", "scenario.json", errors)
	if not map_id.is_empty() and not Province.is_valid_id(map_id):
		errors.append("scenario.json: 'map' must be a lowercase snake_case id.")
	if not errors.is_empty():
		return result

	var world := WorldState.new()
	_load_map(MAPS_DIR.path_join(map_id).path_join("map.json"), world, result)
	_load_nations(dir.path_join("nations.json"), world, errors)
	_load_provinces(dir.path_join("provinces.json"), world, errors)
	if not errors.is_empty():
		return result

	errors.append_array(world.validate())
	errors.append_array(world.validate_start())
	errors.append_array(MapGeometry.build(world))
	if errors.is_empty():
		result.world = world
	return result


static func _load_map(path: String, world: WorldState, result: Result) -> void:
	var errors: PackedStringArray = result.errors
	var doc := JsonDocument.read(path)
	if not doc.ok() or typeof(doc.data) != TYPE_DICTIONARY:
		errors.append(doc.error if not doc.ok() else "%s must be an object." % path)
		return
	var data: Dictionary = doc.data
	result.map_size = JsonDocument.get_vector2(data, "size", path, errors)
	var landmasses: Variant = data.get("landmasses")
	if typeof(landmasses) != TYPE_ARRAY or (landmasses as Array).is_empty():
		errors.append("%s: 'landmasses' must be a non-empty array." % path)
		return
	for entry: Variant in landmasses:
		if typeof(entry) != TYPE_DICTIONARY:
			errors.append("%s: every landmass must be an object." % path)
			continue
		var outline: Variant = (entry as Dictionary).get("outline")
		if typeof(outline) != TYPE_ARRAY or (outline as Array).size() < 3:
			errors.append("%s: landmass outline needs at least 3 points." % path)
			continue
		var polygon := PackedVector2Array()
		for point: Variant in outline:
			polygon.append(JsonDocument.get_vector2({"p": point}, "p", path, errors))
		world.landmasses.append(polygon)


static func _load_nations(path: String, world: WorldState, errors: PackedStringArray) -> void:
	var entries: Array = _read_list(path, "nations", errors)
	for entry: Variant in entries:
		if typeof(entry) != TYPE_DICTIONARY:
			errors.append("%s: every nation must be an object." % path)
			continue
		var e: Dictionary = entry
		var nation := Nation.new()
		var ctx: String = "%s/%s" % [path.get_file(), e.get("tag", "?")]
		nation.tag = JsonDocument.get_string(e, "tag", ctx, errors)
		nation.name = JsonDocument.get_string(e, "name", ctx, errors)
		nation.short_name = JsonDocument.get_string(e, "short_name", ctx, errors, false)
		nation.government = JsonDocument.get_string(e, "government", ctx, errors)
		nation.capital_id = JsonDocument.get_string(e, "capital", ctx, errors)
		nation.treasury = Money.from_ducats(JsonDocument.get_number(e, "treasury", ctx, errors))
		var color_text: String = JsonDocument.get_string(e, "color", ctx, errors)
		if not Color.html_is_valid(color_text):
			errors.append("%s: 'color' must be an HTML color like #a1b2c3." % ctx)
		else:
			nation.color = Color.html(color_text)
		if not world.add_nation(nation):
			errors.append("%s: duplicate nation tag '%s'." % [path.get_file(), nation.tag])


static func _load_provinces(path: String, world: WorldState, errors: PackedStringArray) -> void:
	var entries: Array = _read_list(path, "provinces", errors)
	for entry: Variant in entries:
		if typeof(entry) != TYPE_DICTIONARY:
			errors.append("%s: every province must be an object." % path)
			continue
		var e: Dictionary = entry
		var province := Province.new()
		var ctx: String = "%s/%s" % [path.get_file(), e.get("id", "?")]
		province.id = JsonDocument.get_string(e, "id", ctx, errors)
		province.name = JsonDocument.get_string(e, "name", ctx, errors)
		province.owner_tag = JsonDocument.get_string(e, "owner", ctx, errors)
		province.site = JsonDocument.get_vector2(e, "site", ctx, errors)
		province.base_tax = JsonDocument.get_int(e, "base_tax", ctx, errors)
		province.base_production = JsonDocument.get_int(e, "base_production", ctx, errors)
		province.base_manpower = JsonDocument.get_int(e, "base_manpower", ctx, errors)
		province.terrain = JsonDocument.get_string(e, "terrain", ctx, errors, false)
		province.culture = JsonDocument.get_string(e, "culture", ctx, errors, false)
		province.religion = JsonDocument.get_string(e, "religion", ctx, errors, false)
		if not world.add_province(province):
			errors.append("%s: duplicate province id '%s'." % [path.get_file(), province.id])


static func _read_list(path: String, key: String, errors: PackedStringArray) -> Array:
	var doc := JsonDocument.read(path)
	if not doc.ok():
		errors.append(doc.error)
		return []
	if typeof(doc.data) != TYPE_DICTIONARY or typeof((doc.data as Dictionary).get(key)) != TYPE_ARRAY:
		errors.append("%s: expected an object with a '%s' array." % [path, key])
		return []
	return (doc.data as Dictionary)[key]
