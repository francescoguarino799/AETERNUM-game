class_name TestCase
extends RefCounted
## Base class for unit tests. Methods named test_* are run by tests/run_tests.gd.
##
## Assertions record failures and let the test continue, so one run reports
## every broken expectation in a method rather than only the first.

var failures: PackedStringArray = PackedStringArray()
var assertion_count: int = 0


func before_each() -> void:
	pass


func after_each() -> void:
	pass


func fail(message: String) -> void:
	failures.append(message)


func assert_true(condition: bool, message: String = "") -> void:
	assertion_count += 1
	if not condition:
		fail("expected true. " + message)


func assert_false(condition: bool, message: String = "") -> void:
	assertion_count += 1
	if condition:
		fail("expected false. " + message)


func assert_eq(actual: Variant, expected: Variant, message: String = "") -> void:
	assertion_count += 1
	if not _same_kind(actual, expected) or actual != expected:
		fail("expected <%s> but got <%s>. %s" % [expected, actual, message])


func assert_ne(actual: Variant, unexpected: Variant, message: String = "") -> void:
	assertion_count += 1
	if _same_kind(actual, unexpected) and actual == unexpected:
		fail("did not expect <%s>. %s" % [unexpected, message])


func assert_almost_eq(actual: float, expected: float, tolerance: float = 0.0001, message: String = "") -> void:
	assertion_count += 1
	if absf(actual - expected) > tolerance:
		fail("expected %.6f +/- %.6f but got %.6f. %s" % [expected, tolerance, actual, message])


func assert_null(value: Variant, message: String = "") -> void:
	assertion_count += 1
	if value != null:
		fail("expected null but got <%s>. %s" % [value, message])


func assert_not_null(value: Variant, message: String = "") -> void:
	assertion_count += 1
	if value == null:
		fail("expected a value but got null. " + message)


## Passes when no error message is present; prints them otherwise.
func assert_no_errors(errors: PackedStringArray, message: String = "") -> void:
	assertion_count += 1
	if not errors.is_empty():
		fail("unexpected errors: %s. %s" % ["; ".join(errors), message])


## Passes when at least one error contains `fragment`.
func assert_error_contains(errors: PackedStringArray, fragment: String) -> void:
	assertion_count += 1
	for error: String in errors:
		if error.contains(fragment):
			return
	fail("no error contains '%s' (got: %s)." % [fragment, "; ".join(errors)])


static func _same_kind(a: Variant, b: Variant) -> bool:
	var ta: int = typeof(a)
	var tb: int = typeof(b)
	if ta == tb:
		return true
	var numeric: Array[int] = [TYPE_INT, TYPE_FLOAT]
	return numeric.has(ta) and numeric.has(tb)
