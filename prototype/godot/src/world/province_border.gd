class_name ProvinceBorder
extends RefCounted
## Land border shared by two adjacent provinces.

var a_id: String
var b_id: String
## Flat list of segment endpoints: [p0, p1, p2, p3, ...] = segments (p0,p1), (p2,p3).
var segments: PackedVector2Array = PackedVector2Array()


func _init(p_a_id: String = "", p_b_id: String = "") -> void:
	a_id = p_a_id
	b_id = p_b_id


func other(id: String) -> String:
	return b_id if id == a_id else a_id
