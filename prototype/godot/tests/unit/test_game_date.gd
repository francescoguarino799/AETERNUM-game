extends TestCase


func test_leap_year_rules() -> void:
	assert_true(GameDate.is_leap_year(1444), "1444 is divisible by 4")
	assert_false(GameDate.is_leap_year(1500), "century not divisible by 400")
	assert_true(GameDate.is_leap_year(1600), "divisible by 400")
	assert_false(GameDate.is_leap_year(1700))
	assert_false(GameDate.is_leap_year(1821))


func test_days_in_month() -> void:
	assert_eq(GameDate.days_in_month(1444, 2), 29)
	assert_eq(GameDate.days_in_month(1445, 2), 28)
	assert_eq(GameDate.days_in_month(1445, 4), 30)
	assert_eq(GameDate.days_in_month(1445, 12), 31)


func test_next_day_rolls_month_and_year() -> void:
	assert_eq(GameDate.new(1444, 1, 31).next_day().to_iso(), "1444-02-01")
	assert_eq(GameDate.new(1444, 2, 28).next_day().to_iso(), "1444-02-29")
	assert_eq(GameDate.new(1444, 2, 29).next_day().to_iso(), "1444-03-01")
	assert_eq(GameDate.new(1445, 2, 28).next_day().to_iso(), "1445-03-01")
	assert_eq(GameDate.new(1444, 12, 31).next_day().to_iso(), "1445-01-01")


func test_add_days_matches_calendar_length() -> void:
	assert_eq(GameDate.new(1444, 1, 1).add_days(366).to_iso(), "1445-01-01", "1444 has 366 days")
	assert_eq(GameDate.new(1445, 1, 1).add_days(365).to_iso(), "1446-01-01")


func test_iso_parsing() -> void:
	var parsed: GameDate = GameDate.from_iso("1492-10-12")
	assert_not_null(parsed)
	if parsed != null:
		assert_eq(parsed.year, 1492)
		assert_eq(parsed.month, 10)
		assert_eq(parsed.day, 12)
	assert_null(GameDate.from_iso("1445-02-29"), "not a leap year")
	assert_null(GameDate.from_iso("1444-13-01"))
	assert_null(GameDate.from_iso("1444-1"))
	assert_null(GameDate.from_iso("abc-01-01"))
	assert_null(GameDate.from_iso(""))


func test_ordinal_is_continuous_over_whole_campaign() -> void:
	var date := GameDate.new(1444, 1, 1)
	var end := GameDate.new(1821, 12, 31)
	var ordinal: int = date.to_ordinal()
	var broken: int = 0
	while date.is_before(end):
		date = date.next_day()
		ordinal += 1
		if date.to_ordinal() != ordinal:
			broken += 1
	assert_eq(broken, 0, "ordinal must grow by exactly one per day")
	assert_eq(date.to_iso(), "1821-12-31")


func test_comparison() -> void:
	var a := GameDate.new(1444, 5, 1)
	var b := GameDate.new(1444, 5, 2)
	assert_true(a.is_before(b))
	assert_false(b.is_before(a))
	assert_eq(a.compare(b), -1)
	assert_eq(b.compare(a), 1)
	assert_true(a.equals(GameDate.new(1444, 5, 1)))


func test_italian_long_format() -> void:
	assert_eq(GameDate.new(1444, 1, 1).to_long_string_it(), "1 gennaio 1444")
	assert_eq(GameDate.new(1821, 12, 31).to_long_string_it(), "31 dicembre 1821")
