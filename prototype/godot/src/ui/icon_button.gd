class_name IconButton
extends Button
## Square button whose glyph is drawn as geometry, so it never depends on
## which symbols the system font happens to contain.

enum Glyph { PLAY, PAUSE, MINUS, PLUS, CLOSE }

var glyph: Glyph = Glyph.PLAY:
	set(value):
		glyph = value
		queue_redraw()


func _init(p_glyph: Glyph = Glyph.PLAY, tooltip: String = "") -> void:
	glyph = p_glyph
	tooltip_text = tooltip
	custom_minimum_size = Vector2(30, 30)
	focus_mode = Control.FOCUS_NONE


func _draw() -> void:
	var color: Color = UiTheme.PAPER_FAINT if disabled else (UiTheme.ACCENT if button_pressed else UiTheme.PAPER)
	var c: Vector2 = size * 0.5
	match glyph:
		Glyph.PLAY:
			draw_colored_polygon(PackedVector2Array([c + Vector2(-4, -6), c + Vector2(6, 0), c + Vector2(-4, 6)]), color)
		Glyph.PAUSE:
			draw_rect(Rect2(c + Vector2(-5, -6), Vector2(3.5, 12)), color)
			draw_rect(Rect2(c + Vector2(1.5, -6), Vector2(3.5, 12)), color)
		Glyph.MINUS:
			draw_rect(Rect2(c + Vector2(-5, -0.75), Vector2(10, 1.5)), color)
		Glyph.PLUS:
			draw_rect(Rect2(c + Vector2(-5, -0.75), Vector2(10, 1.5)), color)
			draw_rect(Rect2(c + Vector2(-0.75, -5), Vector2(1.5, 10)), color)
		Glyph.CLOSE:
			draw_line(c + Vector2(-5, -5), c + Vector2(5, 5), color, 1.5, true)
			draw_line(c + Vector2(5, -5), c + Vector2(-5, 5), color, 1.5, true)
