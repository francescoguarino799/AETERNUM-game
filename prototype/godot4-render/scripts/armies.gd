extends Node3D
## Armies of the export as small 3D formations: the game's own GLB models
## (assets/armies/models, made by aeternum_models), read at run time with
## GLTFDocument, the tunic tinted with the owner's colour. Three distances:
## fine model near, light model in between, a standard with the strength far
## away, each fading into the next (visibility ranges).

const FIGURE_SCALE := 0.024   # metres of the model -> world units: a man is ~0.043 units tall
const SPACING := 0.95         # metres between figures in a rank
const NEAR_END := 2.6         # camera distance where the fine model gives way
const MID_END := 7.0          # where the figures give way to the standard

var _models := {}
var _count := 0

func count() -> int:
	return _count

func _load(dir: String, name: String) -> Node3D:
	var doc := GLTFDocument.new()
	var state := GLTFState.new()
	if doc.append_from_file(dir.path_join(name + ".glb"), state) != OK:
		push_warning("model not read: " + name)
		return null
	return doc.generate_scene(state) as Node3D

func build(main: Node, models_dir: String) -> void:
	for name in ["infantry", "cavalry", "standard_bearer"]:
		var m := _load(models_dir, name)
		if m:
			_models[name] = m
	if not _models.has("infantry") or not _models.has("standard_bearer"):
		push_warning("army models missing: no armies drawn")
		return
	var by_id := {}
	for p in main.provinces:
		by_id[p.id] = p
	var per_province := {}
	for a in main.world.armies:
		var p = by_id.get(a.province)
		if p == null:
			continue
		var k: int = per_province.get(a.province, 0)
		per_province[a.province] = k + 1
		var n = main.nations.get(a.owner)
		var colour := Color8(int(n.color[0]), int(n.color[1]), int(n.color[2])) if n else Color(0.5, 0.5, 0.5)
		var root := Node3D.new()
		# Several armies in one province: side by side, a fixed offset of the drawing only.
		root.position = main.to_world(p.label[0], p.label[1]) + Vector3(k * 0.09, 0, k * 0.03)
		add_child(root)
		_formation(root, a, colour)
		_standard(root, a, colour, n.name if n else a.owner)
		_count += 1

func _formation(root: Node3D, a: Dictionary, colour: Color) -> void:
	var kinds: Array = []
	var regiments: Dictionary = a.regiments
	for kind in regiments:
		for i in min(int(regiments[kind]), 3):
			kinds.append(kind)
	if kinds.is_empty():
		kinds.append("infantry")
	# The bearer in front of the centre, then ranks of three: infantry in front, horse behind.
	kinds.sort_custom(func(x, y): return x == "infantry" and y != "infantry")
	var slots: Array = [["standard_bearer", Vector3(0, 0, -0.8)]]
	var figures: int = min(6, max(2, kinds.size() * 2))
	for i in figures:
		var kind: String = kinds[i % kinds.size()]
		var row := i / 3
		var col := i % 3 - 1
		slots.append([kind, Vector3(col * SPACING, 0, row * (2.6 if kind == "cavalry" else 1.1))])
	var group := Node3D.new()
	group.scale = Vector3.ONE * FIGURE_SCALE
	group.rotation_degrees.y = 20.0
	root.add_child(group)
	for s in slots:
		var model: Node3D = _models.get(s[0], _models["infantry"])
		var fig := model.duplicate() as Node3D
		fig.position = s[1]
		group.add_child(fig)
		_prepare(fig, colour)
		if s[0] == "standard_bearer":
			var flag := MeshInstance3D.new()
			var q := QuadMesh.new()
			q.size = Vector2(0.75, 0.5)
			flag.mesh = q
			flag.position = Vector3(0.42, 2.55, 0)
			var fm := StandardMaterial3D.new()
			fm.albedo_color = colour
			fm.cull_mode = BaseMaterial3D.CULL_DISABLED
			fm.roughness = 0.85
			flag.material_override = fm
			flag.visibility_range_end = MID_END
			flag.visibility_range_end_margin = 1.0
			flag.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
			fig.add_child(flag)

# The tunic in the owner's colour; the fine mesh near, the light one in between.
func _prepare(node: Node, colour: Color) -> void:
	for child in node.get_children():
		_prepare(child, colour)
	if node is MeshInstance3D:
		var mi := node as MeshInstance3D
		var fine := mi.name.begins_with("lod0") or mi.get_parent().name.begins_with("lod0")
		mi.visibility_range_begin = 0.0 if fine else NEAR_END
		mi.visibility_range_begin_margin = 0.0 if fine else 0.4
		mi.visibility_range_end = NEAR_END if fine else MID_END
		mi.visibility_range_end_margin = 0.4 if fine else 1.0
		mi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON
		for i in mi.mesh.get_surface_count():
			var m := mi.mesh.surface_get_material(i)
			if m and m.resource_name.begins_with("tunica") and m is StandardMaterial3D:
				var t := (m as StandardMaterial3D).duplicate() as StandardMaterial3D
				t.albedo_color = colour
				mi.set_surface_override_material(i, t)

# Far away: a small standard and the strength, facing the camera.
func _standard(root: Node3D, a: Dictionary, colour: Color, owner_name: String) -> void:
	var pole := MeshInstance3D.new()
	var c := CylinderMesh.new()
	c.top_radius = 0.006
	c.bottom_radius = 0.006
	c.height = 0.22
	pole.mesh = c
	pole.position = Vector3(0, 0.11, 0)
	var pm := StandardMaterial3D.new()
	pm.albedo_color = Color(0.22, 0.16, 0.10)
	pole.material_override = pm
	var flag := MeshInstance3D.new()
	var q := QuadMesh.new()
	q.size = Vector2(0.13, 0.085)
	flag.mesh = q
	flag.position = Vector3(0.07, 0.18, 0)
	var fm := StandardMaterial3D.new()
	fm.albedo_color = colour
	fm.billboard_mode = BaseMaterial3D.BILLBOARD_FIXED_Y
	fm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	fm.cull_mode = BaseMaterial3D.CULL_DISABLED
	flag.material_override = fm
	var label := Label3D.new()
	var men: int = a.men
	label.text = ("%.1fk" % (men / 1000.0)).replace(".", ",") if men >= 1000 else str(men)
	label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	label.pixel_size = 0.0016
	label.font_size = 40
	label.modulate = Color(0.96, 0.92, 0.82)
	label.outline_modulate = Color(0.10, 0.07, 0.05, 0.9)
	label.outline_size = 10
	label.position = Vector3(0.0, 0.3, 0)
	for node in [pole, flag, label]:
		node.visibility_range_begin = MID_END - 1.0
		node.visibility_range_begin_margin = 1.0
		node.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
		root.add_child(node)
	# Near: the strength over the formation, smaller.
	var plate := Label3D.new()
	plate.text = label.text
	plate.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	plate.pixel_size = 0.00042
	plate.font_size = 40
	plate.modulate = label.modulate
	plate.outline_modulate = label.outline_modulate
	plate.outline_size = 10
	plate.position = Vector3(0, 0.085, 0)
	plate.visibility_range_end = MID_END
	plate.visibility_range_end_margin = 1.0
	plate.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
	root.add_child(plate)

# The models read once are templates outside the tree: freed with the node.
func _exit_tree() -> void:
	for m in _models.values():
		m.free()
	_models.clear()
