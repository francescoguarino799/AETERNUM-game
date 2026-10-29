class_name MapCamera
extends Camera2D
## Pan and zoom for the map, plus click/hover reporting in world coordinates.
##
## Left click selects; left/right/middle drag pans; wheel zooms toward the
## cursor; WASD or arrow keys pan. Events reach this node only when no UI
## control consumed them (_unhandled_input).

signal clicked(world_position: Vector2)
signal hovered(world_position: Vector2)
signal zoom_changed(zoom_level: float)
## Emitted when the player (not code) pans or zooms.
signal user_navigated

const MIN_ZOOM: float = 0.45
const MAX_ZOOM: float = 5.0
const WHEEL_STEP: float = 1.15
const KEY_PAN_SPEED: float = 700.0
const DRAG_THRESHOLD: float = 6.0

var map_rect: Rect2 = Rect2(0, 0, 1000, 1000)

var _press_position: Vector2
var _pressed: bool = false
var _dragging: bool = false


func fit_to(rect: Rect2, screen_rect: Rect2) -> void:
	map_rect = rect
	var scale_x: float = screen_rect.size.x / rect.size.x
	var scale_y: float = screen_rect.size.y / rect.size.y
	_set_zoom(minf(scale_x, scale_y) * 0.94)
	# Center the map inside the free screen area, not the whole viewport.
	var viewport_center: Vector2 = get_viewport_rect().size * 0.5
	position = rect.get_center() - (screen_rect.get_center() - viewport_center) / zoom.x
	_clamp_position()


func screen_to_world(screen_position: Vector2) -> Vector2:
	return position + (screen_position - get_viewport_rect().size * 0.5) / zoom.x


func _unhandled_input(event: InputEvent) -> void:
	var button := event as InputEventMouseButton
	if button != null:
		match button.button_index:
			MOUSE_BUTTON_WHEEL_UP:
				if button.pressed:
					_zoom_at(button.position, WHEEL_STEP)
					user_navigated.emit()
			MOUSE_BUTTON_WHEEL_DOWN:
				if button.pressed:
					_zoom_at(button.position, 1.0 / WHEEL_STEP)
					user_navigated.emit()
			MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE:
				if button.pressed:
					_pressed = true
					_dragging = button.button_index != MOUSE_BUTTON_LEFT
					_press_position = button.position
				else:
					if button.button_index == MOUSE_BUTTON_LEFT and _pressed and not _dragging:
						clicked.emit(screen_to_world(button.position))
					_pressed = false
					_dragging = false
		get_viewport().set_input_as_handled()
		return

	var motion := event as InputEventMouseMotion
	if motion != null:
		if _pressed and not _dragging and motion.position.distance_to(_press_position) > DRAG_THRESHOLD:
			_dragging = true
		if _dragging:
			position -= motion.relative / zoom.x
			_clamp_position()
			user_navigated.emit()
		else:
			hovered.emit(screen_to_world(motion.position))
		return

	var magnify := event as InputEventMagnifyGesture
	if magnify != null:
		_zoom_at(magnify.position, magnify.factor)
		return
	var pan := event as InputEventPanGesture
	if pan != null:
		position += pan.delta * 12.0 / zoom.x
		_clamp_position()


func _process(delta: float) -> void:
	var direction := Vector2.ZERO
	if Input.is_physical_key_pressed(KEY_A) or Input.is_physical_key_pressed(KEY_LEFT):
		direction.x -= 1.0
	if Input.is_physical_key_pressed(KEY_D) or Input.is_physical_key_pressed(KEY_RIGHT):
		direction.x += 1.0
	if Input.is_physical_key_pressed(KEY_W) or Input.is_physical_key_pressed(KEY_UP):
		direction.y -= 1.0
	if Input.is_physical_key_pressed(KEY_S) or Input.is_physical_key_pressed(KEY_DOWN):
		direction.y += 1.0
	if direction != Vector2.ZERO and get_viewport().gui_get_focus_owner() == null:
		position += direction.normalized() * KEY_PAN_SPEED * delta / zoom.x
		_clamp_position()
		user_navigated.emit()


func _zoom_at(screen_position: Vector2, factor: float) -> void:
	var anchor: Vector2 = screen_to_world(screen_position)
	_set_zoom(zoom.x * factor)
	# Keep the point under the cursor fixed while zooming.
	position = anchor - (screen_position - get_viewport_rect().size * 0.5) / zoom.x
	_clamp_position()


func _set_zoom(value: float) -> void:
	var clamped: float = clampf(value, MIN_ZOOM, MAX_ZOOM)
	zoom = Vector2(clamped, clamped)
	zoom_changed.emit(clamped)


func _clamp_position() -> void:
	position = position.clamp(map_rect.position, map_rect.end)
