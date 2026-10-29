class_name WorldState
extends RefCounted
## Container for every province and nation in a running game.
##
## Insertion order is preserved so iteration (and therefore simulation
## results) is deterministic across runs and platforms.

var provinces: Dictionary[String, Province] = {}
var nations: Dictionary[String, Nation] = {}
## Land outlines from the map definition, used for coastlines and site checks.
var landmasses: Array[PackedVector2Array] = []
## Derived by MapGeometry; never saved.
var borders: Array[ProvinceBorder] = []


func add_nation(nation: Nation) -> bool:
	if nations.has(nation.tag):
		return false
	nations[nation.tag] = nation
	return true


func add_province(province: Province) -> bool:
	if provinces.has(province.id):
		return false
	provinces[province.id] = province
	return true


func get_province(id: String) -> Province:
	return provinces.get(id) as Province


func get_nation(tag: String) -> Nation:
	return nations.get(tag) as Nation


func provinces_of(tag: String) -> Array[Province]:
	var result: Array[Province] = []
	for province: Province in provinces.values():
		if province.owner_tag == tag:
			result.append(province)
	return result


func total_development(tag: String) -> int:
	var total: int = 0
	for province: Province in provinces_of(tag):
		total += province.development()
	return total


## Changes ownership. Refuses unknown provinces or nations.
func transfer_province(province_id: String, new_owner_tag: String) -> bool:
	var province: Province = get_province(province_id)
	if province == null or not nations.has(new_owner_tag):
		return false
	province.owner_tag = new_owner_tag
	return true


## Picks the province under a map-space point, or null for sea.
func province_at(point: Vector2) -> Province:
	for province: Province in provinces.values():
		if province.contains_point(point):
			return province
	return null


## Invariants that must hold at any moment of a game (also after loading a save).
## A capital may legitimately be occupied by another nation during play.
func validate() -> PackedStringArray:
	var errors := PackedStringArray()
	for nation: Nation in nations.values():
		errors.append_array(nation.validate())
		if get_province(nation.capital_id) == null:
			errors.append("Nation '%s': capital '%s' does not exist." % [nation.tag, nation.capital_id])
	for province: Province in provinces.values():
		errors.append_array(province.validate())
		if not province.owner_tag.is_empty() and not nations.has(province.owner_tag):
			errors.append("Province '%s': unknown owner '%s'." % [province.id, province.owner_tag])
	return errors


## Extra checks for a scenario's starting situation.
func validate_start() -> PackedStringArray:
	var errors := PackedStringArray()
	for nation: Nation in nations.values():
		var capital: Province = get_province(nation.capital_id)
		if capital != null and capital.owner_tag != nation.tag:
			errors.append("Nation '%s': capital '%s' is owned by '%s' at start." % [nation.tag, nation.capital_id, capital.owner_tag])
		if provinces_of(nation.tag).is_empty():
			errors.append("Nation '%s' starts without provinces." % nation.tag)
	return errors
