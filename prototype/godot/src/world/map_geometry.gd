class_name MapGeometry
extends RefCounted
## Derives province shapes, adjacency and borders from province sites.
##
## Each province is the Voronoi cell of its site, computed only against the
## sites on the same landmass, then intersected with that landmass outline.
## Map authors therefore edit one point per province instead of drawing
## polygons, and adjacency can never disagree with the drawn shapes.
## Cost is O(n^2) per landmass, fine for the demo map; a spatial index is
## planned before large maps (docs/architecture.md).

## Distance under which two vertices are considered on the same border.
const EDGE_EPSILON: float = 0.75
## Pieces smaller than this (map units^2) are clipping noise and are dropped.
const MIN_PIECE_AREA: float = 4.0


## Fills polygons, bounds, neighbors and world.borders. Returns errors.
static func build(world: WorldState) -> PackedStringArray:
	var errors := PackedStringArray()
	world.borders.clear()
	var groups: Array[Array] = []
	for landmass: PackedVector2Array in world.landmasses:
		groups.append([])
	for province: Province in world.provinces.values():
		province.polygons.clear()
		province.neighbors.clear()
		var index: int = _landmass_index(world.landmasses, province.site)
		if index < 0:
			errors.append("Province '%s': site %s lies outside every landmass." % [province.id, province.site])
			continue
		groups[index].append(province)

	for index: int in groups.size():
		var group: Array = groups[index]
		var landmass: PackedVector2Array = world.landmasses[index]
		for province: Province in group:
			_build_cell(province, group, landmass)
			if province.polygons.is_empty():
				errors.append("Province '%s' has no area after clipping." % province.id)
		_build_borders(world, group)
	return errors


static func _landmass_index(landmasses: Array[PackedVector2Array], point: Vector2) -> int:
	for i: int in landmasses.size():
		if Geometry2D.is_point_in_polygon(point, landmasses[i]):
			return i
	return -1


static func _build_cell(province: Province, group: Array, landmass: PackedVector2Array) -> void:
	var box: Rect2 = _polygon_bounds(landmass).grow(10.0)
	var cell := PackedVector2Array([
		box.position,
		Vector2(box.end.x, box.position.y),
		box.end,
		Vector2(box.position.x, box.end.y),
	])
	for other: Province in group:
		if other == province or other.site == province.site:
			continue
		cell = _clip_half_plane(cell, province.site, other.site)
		if cell.size() < 3:
			return
	var bounds := Rect2()
	var first: bool = true
	for piece: PackedVector2Array in Geometry2D.intersect_polygons(cell, landmass):
		# Intersecting two simple polygons yields no holes, only outer pieces.
		if absf(_signed_area(piece)) < MIN_PIECE_AREA:
			continue
		province.polygons.append(piece)
		var piece_bounds: Rect2 = _polygon_bounds(piece)
		bounds = piece_bounds if first else bounds.merge(piece_bounds)
		first = false
	province.bounds = bounds


## Keeps the part of a convex polygon closer to `keep` than to `other`
## (Sutherland-Hodgman against the perpendicular bisector).
static func _clip_half_plane(polygon: PackedVector2Array, keep: Vector2, other: Vector2) -> PackedVector2Array:
	var midpoint: Vector2 = (keep + other) * 0.5
	var normal: Vector2 = keep - other
	var result := PackedVector2Array()
	var count: int = polygon.size()
	for i: int in count:
		var current: Vector2 = polygon[i]
		var previous: Vector2 = polygon[(i + count - 1) % count]
		var current_side: float = (current - midpoint).dot(normal)
		var previous_side: float = (previous - midpoint).dot(normal)
		if current_side >= 0.0:
			if previous_side < 0.0:
				result.append(_intersect(previous, current, previous_side, current_side))
			result.append(current)
		elif previous_side >= 0.0:
			result.append(_intersect(previous, current, previous_side, current_side))
	return result


static func _intersect(a: Vector2, b: Vector2, side_a: float, side_b: float) -> Vector2:
	return a.lerp(b, side_a / (side_a - side_b))


static func _build_borders(world: WorldState, group: Array) -> void:
	for i: int in group.size():
		var a: Province = group[i]
		for j: int in range(i + 1, group.size()):
			var b: Province = group[j]
			if not a.bounds.grow(EDGE_EPSILON).intersects(b.bounds.grow(EDGE_EPSILON)):
				continue
			var segments: PackedVector2Array = _shared_segments(a, b)
			if segments.is_empty():
				continue
			var border := ProvinceBorder.new(a.id, b.id)
			border.segments = segments
			world.borders.append(border)
			a.neighbors.append(b.id)
			b.neighbors.append(a.id)


## Edges of `a` whose endpoints both lie on the outline of `b`.
static func _shared_segments(a: Province, b: Province) -> PackedVector2Array:
	var segments := PackedVector2Array()
	for piece: PackedVector2Array in a.polygons:
		var count: int = piece.size()
		for i: int in count:
			var p0: Vector2 = piece[i]
			var p1: Vector2 = piece[(i + 1) % count]
			if p0.distance_to(p1) < EDGE_EPSILON:
				continue
			if _on_outline(p0, b) and _on_outline(p1, b) and _on_outline((p0 + p1) * 0.5, b):
				segments.append(p0)
				segments.append(p1)
	return segments


static func _on_outline(point: Vector2, province: Province) -> bool:
	for piece: PackedVector2Array in province.polygons:
		var count: int = piece.size()
		for i: int in count:
			var closest: Vector2 = Geometry2D.get_closest_point_to_segment(point, piece[i], piece[(i + 1) % count])
			if closest.distance_to(point) <= EDGE_EPSILON:
				return true
	return false


static func _polygon_bounds(polygon: PackedVector2Array) -> Rect2:
	var rect := Rect2(polygon[0], Vector2.ZERO)
	for point: Vector2 in polygon:
		rect = rect.expand(point)
	return rect


static func _signed_area(polygon: PackedVector2Array) -> float:
	var area: float = 0.0
	var count: int = polygon.size()
	for i: int in count:
		area += polygon[i].cross(polygon[(i + 1) % count])
	return area * 0.5
