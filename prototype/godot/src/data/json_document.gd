class_name JsonDocument
extends RefCounted
## Result of reading one JSON file: either `data` or a readable `error`.

var path: String
var data: Variant = null
var error: String = ""


func ok() -> bool:
	return error.is_empty()


static func read(p_path: String) -> JsonDocument:
	var doc := JsonDocument.new()
	doc.path = p_path
	if not FileAccess.file_exists(p_path):
		doc.error = "%s: file not found." % p_path
		return doc
	var text: String = FileAccess.get_file_as_string(p_path)
	if text.is_empty() and FileAccess.get_open_error() != OK:
		doc.error = "%s: cannot read (%s)." % [p_path, error_string(FileAccess.get_open_error())]
		return doc
	var parser := JSON.new()
	if parser.parse(text) != OK:
		doc.error = "%s:%d: %s" % [p_path, parser.get_error_line(), parser.get_error_message()]
		return doc
	doc.data = parser.data
	return doc


## Typed accessors that report a readable error instead of crashing on bad data.
static func get_number(source: Dictionary, key: String, context: String, errors: PackedStringArray) -> float:
	var value: Variant = source.get(key)
	if typeof(value) != TYPE_FLOAT and typeof(value) != TYPE_INT:
		errors.append("%s: '%s' must be a number." % [context, key])
		return 0.0
	return float(value)


static func get_int(source: Dictionary, key: String, context: String, errors: PackedStringArray) -> int:
	var value: float = get_number(source, key, context, errors)
	if value != floorf(value):
		errors.append("%s: '%s' must be a whole number." % [context, key])
	return int(value)


static func get_string(source: Dictionary, key: String, context: String, errors: PackedStringArray, required: bool = true) -> String:
	var value: Variant = source.get(key)
	if value == null and not required:
		return ""
	if typeof(value) != TYPE_STRING:
		errors.append("%s: '%s' must be a string." % [context, key])
		return ""
	return value as String


static func get_vector2(source: Dictionary, key: String, context: String, errors: PackedStringArray) -> Vector2:
	var value: Variant = source.get(key)
	if typeof(value) != TYPE_ARRAY or (value as Array).size() != 2:
		errors.append("%s: '%s' must be [x, y]." % [context, key])
		return Vector2.ZERO
	var pair: Array = value
	for component: Variant in pair:
		if typeof(component) != TYPE_FLOAT and typeof(component) != TYPE_INT:
			errors.append("%s: '%s' must contain numbers." % [context, key])
			return Vector2.ZERO
	return Vector2(float(pair[0]), float(pair[1]))
