class_name MapView
extends Node2D
## Draws the province map for a GameSession. Read-only: never mutates the world.
##
## Everything is drawn in one _draw() pass; with ~50 provinces this costs well
## under a millisecond. Larger maps will need cached meshes (docs/architecture.md).

enum Mode { POLITICAL, DEVELOPMENT }

## Nation labels are shown while zoomed out, province labels once zoomed in.
const PROVINCE_LABEL_ZOOM: float = 1.2
const MIN_NATION_LABEL_PX: int = 13
const MAX_NATION_LABEL_PX: int = 24

var mode: Mode = Mode.POLITICAL:
	set(value):
		mode = value
		queue_redraw()
var selected_id: String = "":
	set(value):
		selected_id = value
		queue_redraw()
var hovered_id: String = "":
	set(value):
		if hovered_id != value:
			hovered_id = value
			queue_redraw()
## When set, every other nation is muted (used by the nation picker).
var focus_tag: String = "":
	set(value):
		if focus_tag != value:
			focus_tag = value
			queue_redraw()
var zoom_level: float = 1.0:
	set(value):
		zoom_level = value
		queue_redraw()

var _session: GameSession
var _dev_min: int = 0
var _dev_max: int = 1
## [{text: String, position: Vector2, world_size: float}]
var _nation_labels: Array[Dictionary] = []


func set_session(session: GameSession) -> void:
	_session = session
	refresh()


## Call after anything that changes ownership or development.
func refresh() -> void:
	if _session == null:
		return
	var world: WorldState = _session.world()
	_dev_min = 1 << 30
	_dev_max = 0
	for province: Province in world.provinces.values():
		_dev_min = mini(_dev_min, province.development())
		_dev_max = maxi(_dev_max, province.development())
	_nation_labels = _compute_nation_labels(world)
	queue_redraw()


func development_range() -> Vector2i:
	return Vector2i(_dev_min, _dev_max)


func province_at(world_point: Vector2) -> Province:
	return _session.world().province_at(world_point) if _session != null else null


func fill_color(province: Province) -> Color:
	var color: Color
	if mode == Mode.DEVELOPMENT:
		var span: float = maxf(1.0, float(_dev_max - _dev_min))
		color = UiTheme.DEV_LOW.lerp(UiTheme.DEV_HIGH, (province.development() - _dev_min) / span)
	else:
		var owner_nation: Nation = _session.world().get_nation(province.owner_tag)
		color = owner_nation.color if owner_nation != null else UiTheme.LAND_MUTED
	if not focus_tag.is_empty() and province.owner_tag != focus_tag:
		color = color.lerp(UiTheme.LAND_MUTED, 0.72)
	if province.id == selected_id:
		color = color.lightened(0.22)
	elif province.id == hovered_id:
		color = color.lightened(0.12)
	return color


func _draw() -> void:
	if _session == null:
		return
	var world: WorldState = _session.world()
	var px: float = 1.0 / zoom_level

	draw_rect(Rect2(-4000, -4000, 10000, 10000), UiTheme.SEA)
	# Shallow-water bands give the coast a cartographic edge.
	for landmass: PackedVector2Array in world.landmasses:
		var ring: PackedVector2Array = _closed(landmass)
		draw_polyline(ring, UiTheme.SEA_SHALLOW, 22.0, true)
		draw_polyline(ring, UiTheme.SEA_SHALLOWER, 9.0, true)

	for province: Province in world.provinces.values():
		var color: Color = fill_color(province)
		for polygon: PackedVector2Array in province.polygons:
			draw_colored_polygon(polygon, color)

	for border: ProvinceBorder in world.borders:
		var a: Province = world.get_province(border.a_id)
		var b: Province = world.get_province(border.b_id)
		if a.owner_tag == b.owner_tag:
			draw_multiline(border.segments, Color(UiTheme.MAP_INK, 0.22), 1.0 * px, true)
		else:
			draw_multiline(border.segments, Color(UiTheme.MAP_INK, 0.78), 2.2 * px, true)

	for landmass: PackedVector2Array in world.landmasses:
		draw_polyline(_closed(landmass), UiTheme.COAST, 1.6 * px, true)

	var hovered: Province = world.get_province(hovered_id)
	if hovered != null and hovered_id != selected_id:
		_outline(hovered, Color(UiTheme.PAPER, 0.7), 1.6 * px)
	var selected: Province = world.get_province(selected_id)
	if selected != null:
		_outline(selected, UiTheme.MAP_INK, 4.5 * px)
		_outline(selected, UiTheme.PAPER, 2.0 * px)

	if zoom_level >= PROVINCE_LABEL_ZOOM:
		for province: Province in world.provinces.values():
			var dark_fill: bool = fill_color(province).get_luminance() < 0.42
			var ink: Color = UiTheme.PAPER if dark_fill else Color(UiTheme.MAP_INK, 0.9)
			_draw_label(province.name, province.site, 13, UiTheme.serif(), ink, true, dark_fill)
	elif mode == Mode.POLITICAL:
		# Nation names describe ownership, so they only belong on the political map.
		for entry: Dictionary in _nation_labels:
			var screen_px: int = roundi(float(entry["world_size"]) * zoom_level)
			if screen_px >= MIN_NATION_LABEL_PX:
				_draw_label(entry["text"], entry["position"], mini(screen_px, MAX_NATION_LABEL_PX), UiTheme.serif(), Color(UiTheme.MAP_INK, 0.5), false)


func _outline(province: Province, color: Color, width: float) -> void:
	for polygon: PackedVector2Array in province.polygons:
		draw_polyline(_closed(polygon), color, width, true)


## Draws text at a constant on-screen size, centered on `world_position`.
## Scaling the canvas by 1/zoom keeps glyphs rasterized at their real pixel size.
func _draw_label(text: String, world_position: Vector2, screen_px: int, font: Font, color: Color, halo: bool, dark_halo: bool = false) -> void:
	var size: Vector2 = font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, screen_px)
	draw_set_transform(world_position, 0.0, Vector2.ONE / zoom_level)
	var origin := Vector2(-size.x * 0.5, font.get_ascent(screen_px) * 0.5 - 1.0)
	if halo:
		var halo_color: Color = Color(UiTheme.MAP_INK, 0.35) if dark_halo else Color(UiTheme.PAPER, 0.4)
		draw_string_outline(font, origin, text, HORIZONTAL_ALIGNMENT_LEFT, -1, screen_px, 3, halo_color)
	draw_string(font, origin, text, HORIZONTAL_ALIGNMENT_LEFT, -1, screen_px, color)
	draw_set_transform(Vector2.ZERO)


static func _closed(polygon: PackedVector2Array) -> PackedVector2Array:
	var ring: PackedVector2Array = polygon.duplicate()
	ring.append(polygon[0])
	return ring


## One label per connected block of same-owner provinces, sized to fit its
## width; tiny detached blocks are skipped so labels never crowd the map.
static func _compute_nation_labels(world: WorldState) -> Array[Dictionary]:
	var labels: Array[Dictionary] = []
	var visited: Dictionary[String, bool] = {}
	var font: Font = UiTheme.serif()
	for nation: Nation in world.nations.values():
		var blocks: Array[Array] = []
		for province: Province in world.provinces_of(nation.tag):
			if visited.has(province.id):
				continue
			var block: Array[Province] = []
			var queue: Array[Province] = [province]
			visited[province.id] = true
			while not queue.is_empty():
				var current: Province = queue.pop_back()
				block.append(current)
				for neighbor_id: String in current.neighbors:
					var neighbor: Province = world.get_province(neighbor_id)
					if neighbor.owner_tag == nation.tag and not visited.has(neighbor_id):
						visited[neighbor_id] = true
						queue.append(neighbor)
			blocks.append(block)
		var largest: float = 0.0
		var measured: Array[Dictionary] = []
		for block: Array in blocks:
			var bounds: Rect2 = (block[0] as Province).bounds
			var center := Vector2.ZERO
			for member: Province in block:
				bounds = bounds.merge(member.bounds)
				center += member.site
			center /= block.size()
			measured.append({"bounds": bounds, "center": center, "count": block.size()})
			largest = maxf(largest, bounds.get_area())
		var text: String = nation.display_short_name().to_upper()
		var width_at_one: float = font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, 100).x / 100.0
		for entry: Dictionary in measured:
			var bounds: Rect2 = entry["bounds"]
			if bounds.get_area() < largest * 0.35:
				continue
			# Voronoi blocks are irregular: their bounding box overstates the room
			# available, so labels take well under its width.
			var fit: float = bounds.size.x * 0.6 / width_at_one
			labels.append({
				"text": text,
				"position": entry["center"],
				"world_size": minf(fit, bounds.size.y * 0.3),
			})
	return labels
