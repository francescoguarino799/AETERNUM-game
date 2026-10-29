class_name GameSession
extends RefCounted
## One playthrough: the scenario it came from, the simulation and the player.

var scenario_id: String
var scenario_name: String
var scenario_description: String
var map_size: Vector2
var start_date: GameDate
var player_tag: String
var simulation: Simulation


class Result:
	extends RefCounted
	var session: GameSession = null
	var errors := PackedStringArray()

	func ok() -> bool:
		return errors.is_empty() and session != null


## Loads rules and a scenario. `player_tag` may be empty (observer / pre-selection).
static func create(scenario_id: String, player_tag: String = "", rules_dir: String = GameRules.DEFAULT_DIR) -> Result:
	var result := Result.new()
	# The id may come from a save file: never let it build an arbitrary path.
	if not Province.is_valid_id(scenario_id):
		result.errors.append("Invalid scenario id '%s' (expected lowercase snake_case)." % scenario_id)
		return result
	var rules: GameRules = GameRules.load_from_dir(rules_dir, result.errors)
	var loaded: ScenarioLoader.Result = ScenarioLoader.load_scenario(ScenarioLoader.scenario_dir(scenario_id))
	result.errors.append_array(loaded.errors)
	if not result.errors.is_empty():
		return result
	if loaded.scenario_id != scenario_id:
		result.errors.append("Scenario directory '%s' declares id '%s'." % [scenario_id, loaded.scenario_id])
		return result
	if not loaded.start_date.is_before(rules.campaign_end_date):
		result.errors.append("Scenario starts after the campaign end date.")
		return result
	if not player_tag.is_empty() and loaded.world.get_nation(player_tag) == null:
		result.errors.append("Unknown player nation '%s'." % player_tag)
		return result
	var session := GameSession.new()
	session.scenario_id = scenario_id
	session.scenario_name = loaded.scenario_name
	session.scenario_description = loaded.description
	session.map_size = loaded.map_size
	session.start_date = loaded.start_date
	session.player_tag = player_tag
	session.simulation = Simulation.new(loaded.world, rules, loaded.start_date)
	result.session = session
	return result


func world() -> WorldState:
	return simulation.world


func player_nation() -> Nation:
	return simulation.world.get_nation(player_tag)
