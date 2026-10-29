class_name TimeController
extends RefCounted
## Converts real elapsed time into simulation days.
##
## Holds no reference to the scene tree: the UI feeds it frame deltas and
## advances the simulation by the number of days returned by consume().

## Days simulated per real second for each speed level (index 0 = speed 1).
const DAYS_PER_SECOND: PackedFloat32Array = [1.0, 3.0, 8.0, 20.0, 50.0]
const MIN_SPEED: int = 1
const MAX_SPEED: int = 5
## Upper bound of days produced by a single frame, so a long hitch
## (window drag, breakpoint) never triggers an avalanche of ticks.
const MAX_DAYS_PER_FRAME: int = 10

var paused: bool = true
var speed: int = 1:
	set(value):
		speed = clampi(value, MIN_SPEED, MAX_SPEED)

var _accumulator: float = 0.0


func toggle_pause() -> void:
	paused = not paused
	_accumulator = 0.0


func speed_up() -> void:
	speed += 1


func slow_down() -> void:
	speed -= 1


func days_per_second() -> float:
	return DAYS_PER_SECOND[speed - 1]


## Returns how many whole days to simulate after `delta` seconds.
func consume(delta: float) -> int:
	if paused or delta <= 0.0:
		return 0
	_accumulator += delta * days_per_second()
	var days: int = floori(_accumulator)
	_accumulator -= days
	if days > MAX_DAYS_PER_FRAME:
		days = MAX_DAYS_PER_FRAME
		_accumulator = 0.0
	return days
