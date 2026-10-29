extends TestCase


func _province(id: String = "test", tax: int = 3, production: int = 2, manpower: int = 1) -> Province:
	var province := Province.new()
	province.id = id
	province.name = "Test"
	province.owner_tag = "AAA"
	province.base_tax = tax
	province.base_production = production
	province.base_manpower = manpower
	return province


func test_development_is_sum_of_bases() -> void:
	assert_eq(_province("a", 3, 2, 1).development(), 6)


func test_valid_province_has_no_errors() -> void:
	assert_no_errors(_province().validate())


func test_development_out_of_range_is_rejected() -> void:
	assert_error_contains(_province("a", 0, 2, 1).validate(), "base_tax=0")
	assert_error_contains(_province("a", 3, 31, 1).validate(), "base_production=31")


func test_id_format() -> void:
	assert_true(Province.is_valid_id("terra_di_lavoro"))
	assert_true(Province.is_valid_id("p42"))
	assert_false(Province.is_valid_id("Roma"))
	assert_false(Province.is_valid_id("san marino"))
	assert_false(Province.is_valid_id(""))
	assert_error_contains(_province("Bad Id").validate(), "snake_case")


func test_missing_owner_and_name_are_rejected() -> void:
	var province := _province()
	province.owner_tag = ""
	province.name = "  "
	var errors: PackedStringArray = province.validate()
	assert_error_contains(errors, "no owner")
	assert_error_contains(errors, "no name")


func test_contains_point_uses_all_pieces() -> void:
	var province := _province()
	province.polygons.append(PackedVector2Array([Vector2(0, 0), Vector2(10, 0), Vector2(10, 10), Vector2(0, 10)]))
	province.polygons.append(PackedVector2Array([Vector2(20, 0), Vector2(30, 0), Vector2(30, 10), Vector2(20, 10)]))
	province.bounds = Rect2(0, 0, 30, 10)
	assert_true(province.contains_point(Vector2(5, 5)))
	assert_true(province.contains_point(Vector2(25, 5)))
	assert_false(province.contains_point(Vector2(15, 5)), "gap between pieces")
	assert_false(province.contains_point(Vector2(50, 5)), "outside bounds")


func test_nation_tag_format() -> void:
	assert_true(Nation.is_valid_tag("VEN"))
	assert_false(Nation.is_valid_tag("VE"))
	assert_false(Nation.is_valid_tag("ven"))
	assert_false(Nation.is_valid_tag("VEN1"))


func test_nation_balance() -> void:
	var nation := Nation.new()
	nation.last_month_income = 4500
	nation.last_month_expenses = 1250
	assert_eq(nation.last_month_balance(), 3250)
