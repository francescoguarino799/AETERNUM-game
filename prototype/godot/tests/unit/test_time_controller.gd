extends TestCase


func test_starts_paused_and_produces_no_days() -> void:
	var time := TimeController.new()
	assert_true(time.paused)
	assert_eq(time.consume(5.0), 0)


func test_speed_is_clamped() -> void:
	var time := TimeController.new()
	time.slow_down()
	assert_eq(time.speed, TimeController.MIN_SPEED)
	for i: int in 10:
		time.speed_up()
	assert_eq(time.speed, TimeController.MAX_SPEED)


func test_fractional_time_accumulates() -> void:
	var time := TimeController.new()
	time.toggle_pause()
	time.speed = 1
	assert_eq(time.consume(0.4), 0)
	assert_eq(time.consume(0.4), 0)
	assert_eq(time.consume(0.4), 1, "1.2 s at 1 day/s yields one day")


func test_faster_speed_produces_more_days() -> void:
	var time := TimeController.new()
	time.toggle_pause()
	time.speed = 3
	assert_eq(time.consume(0.5), 4, "8 days/s * 0.5 s")


func test_long_frame_is_capped() -> void:
	var time := TimeController.new()
	time.toggle_pause()
	time.speed = TimeController.MAX_SPEED
	assert_eq(time.consume(10.0), TimeController.MAX_DAYS_PER_FRAME)
	assert_eq(time.consume(0.0), 0, "the backlog is discarded, not replayed")


func test_pausing_discards_partial_day() -> void:
	var time := TimeController.new()
	time.toggle_pause()
	time.consume(0.9)
	time.toggle_pause()
	time.toggle_pause()
	assert_eq(time.consume(0.2), 0)
