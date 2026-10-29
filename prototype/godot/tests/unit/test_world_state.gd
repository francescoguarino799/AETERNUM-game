extends TestCase

var world: WorldState


func before_each() -> void:
	world = WorldState.new()
	for tag: String in ["AAA", "BBB"]:
		var nation := Nation.new()
		nation.tag = tag
		nation.name = "Nation " + tag
		nation.capital_id = tag.to_lower()
		world.add_nation(nation)
	for pair: Array in [["aaa", "AAA"], ["bbb", "BBB"], ["ccc", "AAA"]]:
		var province := Province.new()
		province.id = pair[0]
		province.name = pair[0].capitalize()
		province.owner_tag = pair[1]
		world.add_province(province)


func test_fixture_is_valid() -> void:
	assert_no_errors(world.validate())


func test_duplicates_are_refused() -> void:
	var nation := Nation.new()
	nation.tag = "AAA"
	assert_false(world.add_nation(nation))
	var province := Province.new()
	province.id = "aaa"
	assert_false(world.add_province(province))


func test_provinces_of_and_development() -> void:
	var owned: Array[Province] = world.provinces_of("AAA")
	assert_eq(owned.size(), 2)
	assert_eq(owned[0].id, "aaa", "insertion order is preserved")
	assert_eq(world.total_development("AAA"), 6)


func test_transfer_province() -> void:
	assert_true(world.transfer_province("ccc", "BBB"))
	assert_eq(world.get_province("ccc").owner_tag, "BBB")
	assert_false(world.transfer_province("ccc", "ZZZ"), "unknown nation")
	assert_false(world.transfer_province("zzz", "AAA"), "unknown province")
	assert_eq(world.get_province("ccc").owner_tag, "BBB")


func test_lost_capital_is_valid_during_play_but_not_at_start() -> void:
	world.transfer_province("bbb", "AAA")
	assert_no_errors(world.validate(), "occupied capitals are a normal game state")
	var start_errors: PackedStringArray = world.validate_start()
	assert_error_contains(start_errors, "capital 'bbb' is owned by 'AAA' at start")
	assert_error_contains(start_errors, "'BBB' starts without provinces")


func test_missing_capital_is_always_invalid() -> void:
	world.get_nation("AAA").capital_id = "nowhere"
	assert_error_contains(world.validate(), "capital 'nowhere' does not exist")


func test_unknown_owner_is_reported() -> void:
	world.get_province("aaa").owner_tag = "ZZZ"
	assert_error_contains(world.validate(), "unknown owner 'ZZZ'")


func test_lookup_of_missing_entries_returns_null() -> void:
	assert_null(world.get_province("nope"))
	assert_null(world.get_nation("NOP"))
