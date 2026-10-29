extends TestCase


func test_conversion() -> void:
	assert_eq(Money.from_ducats(120.0), 120000)
	assert_eq(Money.from_ducats(0.0005), 1, "rounds half away from zero")
	assert_eq(Money.from_ducats(-1.25), -1250)
	assert_almost_eq(Money.to_ducats(2500), 2.5)


func test_italian_formatting() -> void:
	assert_eq(Money.format(120000), "120,0")
	assert_eq(Money.format(1234500), "1.234,5")
	assert_eq(Money.format(1234567890, 0), "1.234.568")
	assert_eq(Money.format(-2500), "-2,5")
	assert_eq(Money.format_signed(3250), "+3,25")
	assert_eq(Money.format_signed(-750), "-0,75")
