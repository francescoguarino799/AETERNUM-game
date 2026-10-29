extends TestCase


func _square_world(sites: Array[Vector2]) -> WorldState:
	var world := WorldState.new()
	world.landmasses.append(PackedVector2Array([Vector2(0, 0), Vector2(100, 0), Vector2(100, 100), Vector2(0, 100)]))
	for i: int in sites.size():
		var province := Province.new()
		province.id = "p%d" % i
		province.name = "P%d" % i
		province.owner_tag = "AAA"
		province.site = sites[i]
		world.add_province(province)
	return world


static func _area(polygon: PackedVector2Array) -> float:
	var area: float = 0.0
	for i: int in polygon.size():
		area += polygon[i].cross(polygon[(i + 1) % polygon.size()])
	return absf(area) * 0.5


static func _province_area(province: Province) -> float:
	var total: float = 0.0
	for polygon: PackedVector2Array in province.polygons:
		total += _area(polygon)
	return total


func test_two_sites_split_square_in_half() -> void:
	var world := _square_world([Vector2(25, 50), Vector2(75, 50)])
	assert_no_errors(MapGeometry.build(world))
	var left: Province = world.get_province("p0")
	var right: Province = world.get_province("p1")
	assert_almost_eq(_province_area(left), 5000.0, 1.0)
	assert_almost_eq(_province_area(right), 5000.0, 1.0)
	assert_true(left.contains_point(Vector2(49, 10)))
	assert_true(right.contains_point(Vector2(51, 90)))
	assert_eq(left.neighbors, PackedStringArray(["p1"]))
	assert_eq(right.neighbors, PackedStringArray(["p0"]))
	assert_eq(world.borders.size(), 1)
	var border: ProvinceBorder = world.borders[0]
	assert_eq(border.segments.size(), 2, "one straight segment")
	for point: Vector2 in border.segments:
		assert_almost_eq(point.x, 50.0, 0.01, "border lies on the bisector")


func test_non_touching_cells_are_not_neighbors() -> void:
	var world := _square_world([Vector2(10, 50), Vector2(50, 50), Vector2(90, 50)])
	assert_no_errors(MapGeometry.build(world))
	assert_false(world.get_province("p0").is_adjacent_to("p2"))
	assert_true(world.get_province("p0").is_adjacent_to("p1"))
	assert_true(world.get_province("p1").is_adjacent_to("p2"))


func test_site_outside_land_is_an_error() -> void:
	var world := _square_world([Vector2(50, 50), Vector2(150, 50)])
	assert_error_contains(MapGeometry.build(world), "p1")


func test_province_at_returns_null_over_sea() -> void:
	var world := _square_world([Vector2(25, 50), Vector2(75, 50)])
	MapGeometry.build(world)
	assert_eq(world.province_at(Vector2(20, 20)).id, "p0")
	assert_null(world.province_at(Vector2(-5, 50)))


func test_demo_map_is_consistent() -> void:
	var loaded: ScenarioLoader.Result = ScenarioLoader.load_scenario(ScenarioLoader.scenario_dir("demo_1444"))
	assert_no_errors(loaded.errors)
	if not loaded.ok():
		return
	var world: WorldState = loaded.world
	var land_area: float = 0.0
	var provinces_per_landmass: Array[int] = []
	for landmass: PackedVector2Array in world.landmasses:
		land_area += _area(landmass)
		var count: int = 0
		for province: Province in world.provinces.values():
			if Geometry2D.is_point_in_polygon(province.site, landmass):
				count += 1
		provinces_per_landmass.append(count)
	var province_area: float = 0.0
	for province: Province in world.provinces.values():
		assert_false(province.polygons.is_empty(), province.id + " has a shape")
		assert_eq(world.province_at(province.site), province, province.id + " is picked at its own site")
		var alone: bool = false
		for i: int in world.landmasses.size():
			if Geometry2D.is_point_in_polygon(province.site, world.landmasses[i]):
				alone = provinces_per_landmass[i] == 1
		assert_eq(province.neighbors.is_empty(), alone, province.id + " has land neighbors unless alone on its island")
		for neighbor_id: String in province.neighbors:
			assert_true(world.get_province(neighbor_id).is_adjacent_to(province.id), "adjacency %s-%s is symmetric" % [province.id, neighbor_id])
		province_area += _province_area(province)
	assert_almost_eq(province_area, land_area, land_area * 0.001, "provinces tile the land without gaps or overlaps")


func test_demo_map_known_adjacencies() -> void:
	var loaded: ScenarioLoader.Result = ScenarioLoader.load_scenario(ScenarioLoader.scenario_dir("demo_1444"))
	if not loaded.ok():
		fail("demo scenario failed to load")
		return
	var world: WorldState = loaded.world
	assert_true(world.get_province("venezia").is_adjacent_to("padova"))
	assert_true(world.get_province("milano").is_adjacent_to("como"))
	assert_true(world.get_province("napoli").is_adjacent_to("terra_di_lavoro"))
	assert_false(world.get_province("milano").is_adjacent_to("napoli"))
	assert_false(world.get_province("val_demone").is_adjacent_to("calabria_ultra"), "islands have no land border")
