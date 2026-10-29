class_name Province
extends RefCounted
## A land province: static identity, mutable ownership and development.

const MIN_DEVELOPMENT: int = 1
const MAX_DEVELOPMENT: int = 30

## Stable key used by data files, saves and mods (lowercase, snake_case).
var id: String
var name: String
var owner_tag: String
## Map-space anchor point; the province shape is derived from it (MapGeometry).
var site: Vector2
var base_tax: int = 1
var base_production: int = 1
var base_manpower: int = 1
## Descriptive only in milestone 1: no rule reads these yet.
var terrain: String = ""
var culture: String = ""
var religion: String = ""

## Filled by MapGeometry. A province may consist of several disjoint pieces.
var polygons: Array[PackedVector2Array] = []
var bounds: Rect2 = Rect2()
var neighbors: PackedStringArray = PackedStringArray()


func development() -> int:
	return base_tax + base_production + base_manpower


func contains_point(point: Vector2) -> bool:
	if not bounds.has_point(point):
		return false
	for polygon: PackedVector2Array in polygons:
		if Geometry2D.is_point_in_polygon(point, polygon):
			return true
	return false


func is_adjacent_to(other_id: String) -> bool:
	return neighbors.has(other_id)


## Returns human-readable problems; empty when the province is consistent.
func validate() -> PackedStringArray:
	var errors := PackedStringArray()
	if not is_valid_id(id):
		errors.append("Province id '%s' must be lowercase snake_case." % id)
	if name.strip_edges().is_empty():
		errors.append("Province '%s' has no name." % id)
	if owner_tag.is_empty():
		errors.append("Province '%s' has no owner." % id)
	for pair: Array in [["base_tax", base_tax], ["base_production", base_production], ["base_manpower", base_manpower]]:
		var value: int = pair[1]
		if value < MIN_DEVELOPMENT or value > MAX_DEVELOPMENT:
			errors.append("Province '%s': %s=%d outside %d..%d." % [id, pair[0], value, MIN_DEVELOPMENT, MAX_DEVELOPMENT])
	return errors


static func is_valid_id(value: String) -> bool:
	if value.is_empty():
		return false
	for i: int in value.length():
		var c: String = value[i]
		if not (c == "_" or (c >= "a" and c <= "z") or (c >= "0" and c <= "9")):
			return false
	return true
