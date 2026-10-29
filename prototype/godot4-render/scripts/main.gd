extends Node3D
## AETERNUM rendering prototype (docs/godot4-evaluation.md).
## Reads what tools/aeternum_export wrote from the C++ simulation and the imported
## map, and draws it: terrain in relief, sea, borders, names, armies, panels.
## Nothing here simulates: the numbers are the game's.

const UI := preload("res://scripts/ui.gd")
const Armies := preload("res://scripts/armies.gd")

const KX := 0.74            # world x per degree of longitude (cos 42°)
const EXAGGERATION := 9.0   # vertical exaggeration of the relief
const METRES_PER_UNIT := 111000.0

var meta: Dictionary
var world: Dictionary
var region: Dictionary
var centre := Vector2.ZERO
var ids_bytes: PackedByteArray
var ids_w := 0
var ids_h := 0
var heights: PackedFloat32Array
var hgrid: Dictionary
var provinces: Array = []          # by exported index - 1
var nations := {}                  # tag -> dictionary
var owner_index := {}              # tag -> 1..n
var theme_rules: Dictionary = {}
var terrain_mat: ShaderMaterial
var detail_mat: ShaderMaterial
var detail: MeshInstance3D
var border_mat: ShaderMaterial
var owner_img: Image
var owner_tex: ImageTexture
var water_mat: ShaderMaterial
var palette_img: Image
var palette_tex: ImageTexture
var mode_vp: SubViewport
var mode_tex: ImageTexture
var id_texture: ImageTexture
var mode := "politica"
var selected := 0
var hover := 0

# Camera: a target on the map, a distance; the pitch follows the distance.
var camera: Camera3D
var target := Vector3.ZERO
var distance := 26.0
var want_distance := 26.0
var want_target := Vector3.ZERO
var dragging := false

var ui: UI
var armies: Armies
var sun: DirectionalLight3D
var labels_nation: Array[Label3D] = []
var t_start := 0
var load_ms := 0
var border_segments := 0
var border_meshes := 0
var bench: Dictionary = {}


func _ready() -> void:
	t_start = Time.get_ticks_msec()
	var root_dir := ProjectSettings.globalize_path("res://")
	var data_dir := root_dir.path_join("data")
	meta = JSON.parse_string(FileAccess.get_file_as_string(data_dir.path_join("meta.json")))
	world = JSON.parse_string(FileAccess.get_file_as_string(data_dir.path_join("world.json")))
	var rules_text := FileAccess.get_file_as_string(root_dir.path_join("../../data/rules/map_modes.json"))
	if rules_text != "":
		theme_rules = JSON.parse_string(rules_text)
	region = meta.region
	hgrid = meta.height
	centre = Vector2((region.west + region.east) * 0.5, (region.south + region.north) * 0.5)
	for p in world.provinces:
		provinces.append(p)
	var k := 1
	for n in world.nations:
		nations[n.tag] = n
		owner_index[n.tag] = k
		k += 1

	_build_environment()
	_build_terrain(data_dir)
	_build_water()
	_build_labels(root_dir)
	armies = Armies.new()
	add_child(armies)
	armies.build(self, root_dir.path_join("../../assets/armies/models"))
	camera = Camera3D.new()
	camera.fov = 32.0
	camera.near = 0.01
	camera.far = 200.0
	add_child(camera)
	ui = UI.new()
	add_child(ui)
	ui.build(self, root_dir.path_join("../../assets/fonts"))
	_apply_diagnostics()
	# Compatibility (OpenGL 3.3) does not light in linear space: the colours go to it as written.
	var lin := 0.0 if RenderingServer.get_current_rendering_method() == "gl_compatibility" else 1.0
	for m in [terrain_mat, detail_mat, water_mat, border_mat]:
		m.set_shader_parameter("to_linear", lin)
	set_mode("politica")
	_select_by_tag_capital(world.player)
	_update_camera(1.0)
	load_ms = Time.get_ticks_msec() - t_start
	if "--bench" in OS.get_cmdline_user_args():
		_start_bench()


# Diagnostic switches of the measurement (README): one part off at a time.
var diag_off: Array = []
func _apply_diagnostics() -> void:
	var args := OS.get_cmdline_user_args()
	for a in args:
		if a.begins_with("--off="):
			diag_off = a.substr(6).split(",")
	for child in get_children():
		if child is WorldEnvironment and "fog" in diag_off:
			child.environment.fog_enabled = false
		if child is MeshInstance3D and child.mesh is ArrayMesh and "borders" in diag_off:
			child.visible = false
		if child is MeshInstance3D and child.mesh is PlaneMesh and (child.mesh as PlaneMesh).subdivide_width == 8 and "water" in diag_off:
			child.visible = false
		if child is Label3D and "labels" in diag_off:
			child.visible = false
	if "detail" in diag_off:
		detail.visible = false
	if "armies" in diag_off:
		armies.visible = false
	if "terrain" in diag_off:
		for child in get_children():
			if child is MeshInstance3D and child.mesh is PlaneMesh and (child.mesh as PlaneMesh).subdivide_width != 8:
				child.visible = false
	if "ui" in diag_off:
		ui.visible = false

# --- world ---------------------------------------------------------------------------------

func to_world(lon: float, lat: float) -> Vector3:
	return Vector3((lon - centre.x) * KX, height_units(lon, lat), centre.y - lat)

func lonlat_of(p: Vector3) -> Vector2:
	return Vector2(p.x / KX + centre.x, centre.y - p.z)

func height_m(lon: float, lat: float) -> float:
	var x := int((lon - hgrid.west) / hgrid.cell)
	var y := int((hgrid.north - lat) / hgrid.cell)
	x = clampi(x, 0, int(hgrid.width) - 1)
	y = clampi(y, 0, int(hgrid.height) - 1)
	return heights[y * int(hgrid.width) + x]

func height_units(lon: float, lat: float) -> float:
	var h := height_m(lon, lat)
	return max(h, 0.0) * EXAGGERATION / METRES_PER_UNIT + 0.0012

func province_at(lon: float, lat: float) -> int:
	var x := int((lon - region.west) * meta.grid.ppd)
	var y := int((region.north - lat) * meta.grid.ppd)
	if x < 0 or y < 0 or x >= ids_w or y >= ids_h:
		return 0
	var i := (y * ids_w + x) * 3
	return ids_bytes[i] | (ids_bytes[i + 1] << 8)


func _build_environment() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	var sky_mat := ProceduralSkyMaterial.new()
	sky_mat.sky_top_color = Color(0.36, 0.45, 0.52)
	sky_mat.sky_horizon_color = Color(0.70, 0.70, 0.66)
	sky_mat.ground_horizon_color = Color(0.55, 0.53, 0.48)
	sky_mat.ground_bottom_color = Color(0.20, 0.20, 0.20)
	sky.sky_material = sky_mat
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.ambient_light_energy = 0.5
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	env.tonemap_exposure = 1.1
	env.glow_enabled = false
	env.fog_enabled = true
	env.fog_light_color = Color(0.68, 0.68, 0.64)
	env.fog_density = 0.0018
	env.fog_sky_affect = 0.0
	if RenderingServer.get_current_rendering_method() == "forward_plus" and "--ssao" in OS.get_cmdline_user_args():
		env.ssao_enabled = true
		env.ssao_radius = 0.6
		env.ssao_intensity = 1.4
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	# Low sun from the north-west, as on old engraved maps (and as the Natural Earth shading).
	sun = DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-38.0, -135.0, 0.0)
	sun.light_energy = 1.35
	sun.light_color = Color(1.0, 0.96, 0.88)
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 40.0
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	sun.shadow_blur = 1.2
	add_child(sun)


func _image_from(path: String, w: int, h: int, format: int) -> Image:
	var bytes := FileAccess.get_file_as_bytes(path)
	return Image.create_from_data(w, h, false, format, bytes)


func _build_terrain(data_dir: String) -> void:
	ids_w = int(meta.grid.width)
	ids_h = int(meta.grid.height)
	ids_bytes = FileAccess.get_file_as_bytes(data_dir.path_join("ids.rgb8"))
	var hw := int(hgrid.width)
	var hh := int(hgrid.height)
	var hbytes := FileAccess.get_file_as_bytes(data_dir.path_join("height.f32"))
	heights = hbytes.to_float32_array()
	# Half floats on the GPU: half the memory and bandwidth; the slopes get mipmaps for the far views.
	var himg := Image.create_from_data(hw, hh, false, Image.FORMAT_RF, hbytes)
	himg.convert(Image.FORMAT_RH)
	var height_tex := ImageTexture.create_from_image(himg)
	var id_tex := ImageTexture.create_from_image(Image.create_from_data(ids_w, ids_h, false, Image.FORMAT_RGB8, ids_bytes))
	var simg := Image.create_from_data(hw, hh, false, Image.FORMAT_RGF, FileAccess.get_file_as_bytes(data_dir.path_join("slope.f32")))
	simg.convert(Image.FORMAT_RGH)
	simg.generate_mipmaps()
	var slope_tex := ImageTexture.create_from_image(simg)
	var land_tex := ImageTexture.create_from_image(_image_from(data_dir.path_join("land.u8"), ids_w, ids_h, Image.FORMAT_R8))
	var river_img := _image_from(data_dir.path_join("rivers.u8"), ids_w, ids_h, Image.FORMAT_R8)
	river_img.generate_mipmaps()
	var river_tex := ImageTexture.create_from_image(river_img)
	palette_img = Image.create(1024, 1, false, Image.FORMAT_RGBA8)
	palette_tex = ImageTexture.create_from_image(palette_img)
	id_texture = id_tex
	# The mode's colour map: drawn by the GPU into a viewport of the raster's size when the mode changes.
	mode_vp = SubViewport.new()
	mode_vp.size = Vector2i(ids_w, ids_h)
	mode_vp.transparent_bg = true
	mode_vp.render_target_update_mode = SubViewport.UPDATE_DISABLED
	var rect := ColorRect.new()
	rect.size = Vector2(ids_w, ids_h)
	var mm := ShaderMaterial.new()
	mm.shader = load("res://shaders/mode_map.gdshader") as Shader
	mm.set_shader_parameter("id_tex", id_tex)
	mm.set_shader_parameter("palette_tex", palette_tex)
	mm.set_shader_parameter("ids_size", Vector2(ids_w, ids_h))
	rect.material = mm
	mode_vp.add_child(rect)
	add_child(mode_vp)
	var blank := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	mode_tex = ImageTexture.create_from_image(blank)

	var width_deg: float = region.east - region.west
	var height_deg: float = region.north - region.south
	var plane := PlaneMesh.new()
	plane.size = Vector2(width_deg * KX, height_deg)
	plane.subdivide_width = 640
	plane.subdivide_depth = 352
	var shader := load("res://shaders/terrain.gdshader") as Shader
	terrain_mat = ShaderMaterial.new()
	terrain_mat.shader = shader
	var hg := Vector4(hgrid.west, hgrid.north, hw * hgrid.cell, hh * hgrid.cell)
	var reg := Vector4(region.west, region.south, region.east, region.north)
	for pair in [["height_tex", height_tex], ["id_tex", id_tex], ["land_tex", land_tex], ["river_tex", river_tex], ["grain_tex", _grain()],
			["slope_tex", slope_tex], ["region", reg], ["height_grid", hg], ["centre", centre], ["kx", KX], ["exaggeration", EXAGGERATION],
			["mode_tex", mode_tex]]:
		terrain_mat.set_shader_parameter(pair[0], pair[1])
	plane.material = terrain_mat
	var mi := MeshInstance3D.new()
	mi.mesh = plane
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	mi.extra_cull_margin = 2.0
	add_child(mi)
	# The fine grid: about 4 vertices per elevation cell under the camera, moved with it (_update_detail).
	detail_mat = terrain_mat.duplicate() as ShaderMaterial
	var fine := PlaneMesh.new()
	fine.size = Vector2(1, 1)
	fine.subdivide_width = 320
	fine.subdivide_depth = 320
	fine.material = detail_mat
	detail = MeshInstance3D.new()
	detail.mesh = fine
	detail.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	detail.extra_cull_margin = 2.0
	add_child(detail)
	# Owners by province, for the borders: a change of owner is one texel.
	owner_img = Image.create(1024, 1, false, Image.FORMAT_RG8)
	for p in provinces:
		var oi: int = owner_index.get(p.owner, 0)
		owner_img.set_pixel(int(p.i), 0, Color8(oi & 255, oi >> 8, 0))
	owner_tex = ImageTexture.create_from_image(owner_img)
	_build_borders(data_dir, height_tex, hg)
	water_mat = ShaderMaterial.new()
	water_mat.shader = load("res://shaders/water.gdshader") as Shader
	for pair in [["height_tex", height_tex], ["land_tex", land_tex], ["region", reg], ["height_grid", hg], ["centre", centre], ["kx", KX]]:
		water_mat.set_shader_parameter(pair[0], pair[1])


# Borders: every shared province edge as a ribbon of four vertices widened on screen
# (border.gdshader), in tiles so the camera culls those out of view, and in two
# kinds: state borders always, province borders only near the ground.
const BORDER_TILES := Vector2i(10, 6)

func _build_borders(data_dir: String, height_tex: Texture2D, hg: Vector4) -> void:
	var raw := FileAccess.get_file_as_bytes(data_dir.path_join("borders.f32")).to_float32_array()
	var n := raw.size() / 6
	border_mat = ShaderMaterial.new()
	border_mat.shader = load("res://shaders/border.gdshader") as Shader
	for pair in [["height_tex", height_tex], ["owner_tex", owner_tex], ["height_grid", hg], ["centre", centre], ["kx", KX], ["exaggeration", EXAGGERATION]]:
		border_mat.set_shader_parameter(pair[0], pair[1])
	var buckets := {}  # Vector3i(kind, tx, ty) -> Array of segment indices
	var w: float = region.east - region.west
	var h: float = region.north - region.south
	for k in n:
		var l := int(raw[k * 6 + 4])
		var r := int(raw[k * 6 + 5])
		var kind := 1 if province(l).get("owner", "") != province(r).get("owner", "") else 0
		var mx := (raw[k * 6] + raw[k * 6 + 2]) * 0.5
		var my := (raw[k * 6 + 1] + raw[k * 6 + 3]) * 0.5
		var tx := clampi(int((mx - region.west) / w * BORDER_TILES.x), 0, BORDER_TILES.x - 1)
		var ty := clampi(int((region.north - my) / h * BORDER_TILES.y), 0, BORDER_TILES.y - 1)
		var key := Vector3i(kind, tx, ty)
		if not buckets.has(key):
			buckets[key] = PackedInt32Array()
		buckets[key].append(k)
	for key in buckets:
		var list: PackedInt32Array = buckets[key]
		var m := list.size()
		var verts := PackedVector3Array()
		var c0 := PackedFloat32Array()
		var c1 := PackedFloat32Array()
		var idx := PackedInt32Array()
		verts.resize(m * 4)
		c0.resize(m * 16)
		c1.resize(m * 16)
		idx.resize(m * 6)
		var lo := Vector3(INF, -0.05, INF)
		var hi := Vector3(-INF, 0.6, -INF)
		for q in m:
			var k := list[q]
			var pa := to_world_flat(raw[k * 6], raw[k * 6 + 1])
			var pb := to_world_flat(raw[k * 6 + 2], raw[k * 6 + 3])
			lo = Vector3(min(lo.x, pa.x, pb.x), lo.y, min(lo.z, pa.z, pb.z))
			hi = Vector3(max(hi.x, pa.x, pb.x), hi.y, max(hi.z, pa.z, pb.z))
			# v0, v1 at a (left, right of a->b); v2, v3 at b (the same geometric sides, seen from b).
			var ends := [[pa, pb, 1.0, 1.0], [pa, pb, -1.0, -1.0], [pb, pa, -1.0, 1.0], [pb, pa, 1.0, -1.0]]
			for j in 4:
				var e: Array = ends[j]
				var v := q * 4 + j
				verts[v] = e[0]
				c0[v * 4] = e[1].x
				c0[v * 4 + 1] = e[1].z
				c0[v * 4 + 2] = e[2]
				c0[v * 4 + 3] = -1.0
				c1[v * 4] = raw[k * 6 + 4]
				c1[v * 4 + 1] = raw[k * 6 + 5]
				c1[v * 4 + 2] = e[3]
				c1[v * 4 + 3] = 0.0
			var base := q * 4
			idx[q * 6] = base
			idx[q * 6 + 1] = base + 1
			idx[q * 6 + 2] = base + 2
			idx[q * 6 + 3] = base + 1
			idx[q * 6 + 4] = base + 3
			idx[q * 6 + 5] = base + 2
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = verts
		arrays[Mesh.ARRAY_CUSTOM0] = c0
		arrays[Mesh.ARRAY_CUSTOM1] = c1
		arrays[Mesh.ARRAY_INDEX] = idx
		var fmt := (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT) | (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM1_SHIFT)
		var mesh := ArrayMesh.new()
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, [], {}, fmt)
		mesh.surface_set_material(0, border_mat)
		var mi := MeshInstance3D.new()
		mi.mesh = mesh
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		mi.custom_aabb = AABB(lo - Vector3(0.2, 0, 0.2), hi - lo + Vector3(0.4, 0, 0.4))
		if key.x == 0:  # province borders: only near the ground, fading out
			mi.visibility_range_end = 10.0
			mi.visibility_range_end_margin = 2.0
			mi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
		add_child(mi)
		border_meshes += 1
	border_segments = n

func to_world_flat(lon: float, lat: float) -> Vector3:
	return Vector3((lon - centre.x) * KX, 0.0, centre.y - lat)

# The fine grid covers about three times the camera's distance around the target, snapped to its own spacing.
func _update_detail() -> void:
	# Far away the coarse grid is fine enough: the detail is only for the regional zoom.
	detail.visible = distance < 8.0 and not ("detail" in diag_off)
	if not detail.visible:
		terrain_mat.set_shader_parameter("cut", Vector4(1, 1, -1, -1))
		border_mat.set_shader_parameter("province_alpha", clamp(1.25 - distance / 10.0, 0.0, 0.55))
		border_mat.set_shader_parameter("lift", 0.0015 + distance * 0.0025)
		return
	var size: float = clamp(distance * 3.2, 1.2, 14.0)
	var step := size / 320.0
	var c := Vector3(snappedf(target.x, step), 0, snappedf(target.z, step))
	detail.scale = Vector3(size, 1, size)
	detail.position = c
	var h := size * 0.5 - step * 2.0
	terrain_mat.set_shader_parameter("cut", Vector4(c.x - h, c.z - h, c.x + h, c.z + h))
	border_mat.set_shader_parameter("province_alpha", clamp(1.25 - distance / 10.0, 0.0, 0.55))
	border_mat.set_shader_parameter("lift", 0.0015 + distance * 0.0025)

func _build_water() -> void:
	var plane := PlaneMesh.new()
	plane.size = Vector2((region.east - region.west) * KX, region.north - region.south)
	plane.subdivide_width = 8
	plane.subdivide_depth = 8
	plane.material = water_mat
	var mi := MeshInstance3D.new()
	mi.mesh = plane
	mi.position.y = 0.0004
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(mi)


func _build_labels(root_dir: String) -> void:
	var font := FontFile.new()
	font.load_dynamic_font(root_dir.path_join("../../assets/fonts/IMFeENsc28P.ttf"))
	var small := FontFile.new()
	small.load_dynamic_font(root_dir.path_join("../../assets/fonts/IMFeENrm28P.ttf"))
	# A state's name at the area-weighted centre of its provinces, flat on the map, sized by its extent.
	var sums := {}
	for p in provinces:
		if p.owner == "":
			continue
		var a: float = p.area_km2
		var s: Array = sums.get(p.owner, [0.0, 0.0, 0.0])
		s[0] += p.label[0] * a
		s[1] += p.label[1] * a
		s[2] += a
		sums[p.owner] = s
	for tag in sums:
		var s: Array = sums[tag]
		if s[2] < 6000.0:
			continue
		var minor: bool = s[2] < 30000.0  # small states: the name only from closer
		var lon: float = s[0] / s[2]
		var lat: float = s[1] / s[2]
		var l := Label3D.new()
		l.text = String(nations[tag].name).to_upper() if nations.has(tag) else tag
		l.font = font
		l.font_size = 64
		l.pixel_size = clamp(sqrt(s[2]) / 9.0e4, 0.0024, 0.008)
		l.modulate = Color(0.16, 0.10, 0.07, 0.85)
		l.outline_modulate = Color(0.93, 0.88, 0.74, 0.55)
		l.outline_size = 10
		l.rotation_degrees = Vector3(-90, 0, 0)
		l.position = to_world(lon, lat) + Vector3(0, 0.05, 0)
		l.no_depth_test = true  # the relief would cut a flat name
		l.shaded = false
		l.double_sided = false
		l.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
		l.width = 1200
		# A name stays readable, not huge: it gives way below a distance that grows with its size,
		# and a small state shows its name only from closer.
		l.visibility_range_end = 11.0 if minor else 30.0
		l.visibility_range_end_margin = 2.0
		l.visibility_range_begin = clamp(l.pixel_size * 1100.0, 2.5, 9.0)
		l.visibility_range_begin_margin = 1.0
		l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		add_child(l)
		labels_nation.append(l)
	# Province names only near the ground.
	for p in provinces:
		var l := Label3D.new()
		l.text = p.name
		l.font = small
		l.font_size = 40
		l.pixel_size = 0.0008
		l.modulate = Color(0.12, 0.08, 0.05, 0.8)
		l.outline_modulate = Color(0.95, 0.9, 0.78, 0.5)
		l.outline_size = 8
		l.rotation_degrees = Vector3(-90, 0, 0)
		l.position = to_world(p.label[0], p.label[1]) + Vector3(0, 0.03, 0)
		l.no_depth_test = true
		l.visibility_range_end = 3.2
		l.visibility_range_end_margin = 0.8
		l.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
		add_child(l)


# --- map modes -------------------------------------------------------------------------------

func _rules_color(arr) -> Color:
	return Color8(int(arr[0]), int(arr[1]), int(arr[2]))

# A seamless tile of value noise for the grain of the ground.
func _grain() -> Texture2D:
	var t := NoiseTexture2D.new()
	t.width = 256
	t.height = 256
	t.seamless = true
	t.generate_mipmaps = true
	var n := FastNoiseLite.new()
	n.noise_type = FastNoiseLite.TYPE_VALUE_CUBIC
	n.frequency = 0.04
	n.fractal_octaves = 3
	t.noise = n
	return t

# Draws the colour map once, copies it with mipmaps (sharp near, no shimmer far) and hands it to the terrain.
var _mode_pending := false
func _render_mode_map() -> void:
	if _mode_pending:
		return
	_mode_pending = true
	mode_vp.render_target_update_mode = SubViewport.UPDATE_ONCE
	await RenderingServer.frame_post_draw
	var img := mode_vp.get_texture().get_image()
	img.generate_mipmaps()
	mode_tex = ImageTexture.create_from_image(img)
	terrain_mat.set_shader_parameter("mode_tex", mode_tex)
	detail_mat.set_shader_parameter("mode_tex", mode_tex)
	_mode_pending = false

func set_mode(m: String) -> void:
	mode = m
	palette_img.fill(Color(0, 0, 0, 0))
	var bounds: Array = theme_rules.get("economy", {}).get("upper_bounds", [4, 6, 9, 13])
	var eco_cols: Array = theme_rules.get("economy", {}).get("colors", [])
	var rel_cols: Dictionary = theme_rules.get("religion", {}).get("colors", {})
	for p in provinces:
		var c := Color(0, 0, 0, 0)
		var n = nations.get(p.owner)
		match mode:
			"politica":
				if n:
					var nc := Color8(int(n.color[0]), int(n.color[1]), int(n.color[2]))
					c = nc.lerp(Color(0.55, 0.50, 0.42), 0.10).darkened(0.06)
					c.a = 0.7
			"economia":
				if int(p.development) >= 0 and eco_cols.size() > 0:
					var k := 0
					while k < bounds.size() and int(p.development) > int(bounds[k]):
						k += 1
					c = _rules_color(eco_cols[min(k, eco_cols.size() - 1)])
					c.a = 0.8
			"religione":
				if n and n.religion != "" and rel_cols.has(n.religion):
					c = _rules_color(rel_cols[n.religion])
					c.a = 0.75
			_:
				c = Color(0, 0, 0, 0)
		palette_img.set_pixel(int(p.i), 0, c)
	palette_tex.update(palette_img)
	_render_mode_map()
	if ui:
		ui.on_mode(mode)


# --- camera and input ------------------------------------------------------------------------

func _update_camera(blend: float) -> void:
	distance = lerp(distance, want_distance, blend)
	target = target.lerp(want_target, blend)
	# Far: nearly vertical, an atlas; near: tilted, a landscape.
	var t: float = clamp((distance - 0.6) / 25.0, 0.0, 1.0)
	var pitch: float = lerp(48.0, 74.0, sqrt(t))
	var dir := Vector3(0, sin(deg_to_rad(pitch)), cos(deg_to_rad(pitch)))
	camera.position = target + dir * distance
	camera.look_at(target, Vector3.UP)
	# Shadows only where they show: the miniatures near the ground (the relief shades through its normals).
	sun.shadow_enabled = distance < 6.0 and not ("shadows" in diag_off)
	sun.directional_shadow_max_distance = clamp(distance * 2.2, 2.0, 14.0)
	if detail:
		_update_detail()

func _process(delta: float) -> void:
	var pan := Vector3.ZERO
	if Input.is_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP): pan.z -= 1
	if Input.is_key_pressed(KEY_S) or Input.is_key_pressed(KEY_DOWN): pan.z += 1
	if Input.is_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT): pan.x -= 1
	if Input.is_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT): pan.x += 1
	if pan != Vector3.ZERO:
		want_target += pan.normalized() * distance * 0.8 * delta
	_clamp_target()
	_update_camera(1.0 - exp(-delta * 9.0))
	var h := _pick(get_viewport().get_mouse_position())
	if h != hover:
		hover = h
		terrain_mat.set_shader_parameter("hover_id", hover)
		detail_mat.set_shader_parameter("hover_id", hover)
		ui.on_hover(hover)
	if not bench.is_empty():
		_bench_step(delta)

func _clamp_target() -> void:
	var hx: float = (region.east - region.west) * KX * 0.5
	var hz: float = (region.north - region.south) * 0.5
	want_target.x = clamp(want_target.x, -hx, hx)
	want_target.z = clamp(want_target.z, -hz, hz)
	want_target.y = 0.0

func _ray_ground(screen: Vector2) -> Variant:
	var from := camera.project_ray_origin(screen)
	var dir := camera.project_ray_normal(screen)
	if abs(dir.y) < 1e-5:
		return null
	var y := 0.0
	var p := Vector3.ZERO
	for i in 4:  # the plane at the height found under the last hit: converges on the relief
		var t := (y - from.y) / dir.y
		if t < 0:
			return null
		p = from + dir * t
		var ll := lonlat_of(p)
		y = height_units(ll.x, ll.y)
	return p

func _pick(screen: Vector2) -> int:
	if ui and ui.blocks(screen):
		return 0
	var p = _ray_ground(screen)
	if p == null:
		return 0
	var ll := lonlat_of(p)
	return province_at(ll.x, ll.y)

func _unhandled_input(event: InputEvent) -> void:
	if not bench.is_empty():
		return  # the measured flight ignores the mouse: the window opens under the real cursor
	if event is InputEventMouseButton:
		var mb := event as InputEventMouseButton
		if mb.pressed and (mb.button_index == MOUSE_BUTTON_WHEEL_UP or mb.button_index == MOUSE_BUTTON_WHEEL_DOWN):
			var f := 0.82 if mb.button_index == MOUSE_BUTTON_WHEEL_UP else 1.0 / 0.82
			var before = _ray_ground(mb.position)
			want_distance = clamp(want_distance * f, 0.55, 30.0)
			if before != null and f < 1.0:  # zoom towards the cursor
				want_target = want_target.lerp(Vector3(before.x, 0, before.z), 0.18)
		elif mb.button_index == MOUSE_BUTTON_LEFT and mb.pressed:
			var id := _pick(mb.position)
			select(id)
		elif mb.button_index == MOUSE_BUTTON_RIGHT or mb.button_index == MOUSE_BUTTON_MIDDLE:
			dragging = mb.pressed
	elif event is InputEventMouseMotion and dragging:
		var mm := event as InputEventMouseMotion
		var scale := distance / float(get_viewport().get_visible_rect().size.y) * 0.9
		want_target -= Vector3(mm.relative.x, 0, mm.relative.y) * scale
	elif event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_1: set_mode("politica")
			KEY_2: set_mode("rilievo")
			KEY_3: set_mode("economia")
			KEY_4: set_mode("religione")
			KEY_ESCAPE: select(0)

func select(id: int) -> void:
	selected = id
	terrain_mat.set_shader_parameter("selected_id", id)
	detail_mat.set_shader_parameter("selected_id", id)
	border_mat.set_shader_parameter("selected_id", id)
	ui.on_select(id)

func _select_by_tag_capital(tag: String) -> void:
	var n = nations.get(tag)
	if n == null:
		return
	for p in provinces:
		if p.id == n.capital:
			select(int(p.i))
			var w := to_world(p.label[0], p.label[1])
			want_target = Vector3(w.x, 0, w.z)
			target = want_target
			return

func province(id: int) -> Dictionary:
	return provinces[id - 1] if id > 0 and id <= provinces.size() else {}


# --- measurement (--bench): a fixed flight, frame times, memory, screenshots ----------------

func _start_bench() -> void:
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	var args := OS.get_cmdline_user_args()
	var out := ProjectSettings.globalize_path("res://../../artifacts/godot4-render")
	var i := args.find("--out")
	if i >= 0 and i + 1 < args.size():
		out = args[i + 1]
	DirAccess.make_dir_recursive_absolute(out)
	var italy := to_world(12.5, 42.5)
	var alps := to_world(9.5, 46.2)
	var venice := to_world(12.3, 45.4)
	var strongest = null
	for a in world.armies:
		if strongest == null or int(a.men) > int(strongest.men):
			strongest = a
	if strongest != null:
		for p in provinces:
			if p.id == strongest.province:
				venice = to_world(p.label[0], p.label[1])
	bench = {"out": out, "t": 0.0, "stage": 0, "frames": [], "shots": [], "samples": [],
		"stages": [
			{"name": "continente", "target": Vector3(0, 0, 0), "distance": 26.0, "mode": "politica", "secs": 5.0},
			{"name": "italia", "target": Vector3(italy.x, 0, italy.z), "distance": 7.0, "mode": "politica", "secs": 5.0},
			{"name": "alpi_rilievo", "target": Vector3(alps.x, 0, alps.z), "distance": 2.2, "mode": "rilievo", "secs": 5.0},
			{"name": "esercito", "target": Vector3(venice.x, 0, venice.z), "distance": 0.75, "mode": "politica", "secs": 5.0},
			{"name": "economia", "target": Vector3(italy.x, 0, italy.z), "distance": 9.0, "mode": "economia", "secs": 4.0},
			{"name": "religione", "target": Vector3(0, 0, 0), "distance": 22.0, "mode": "religione", "secs": 4.0},
		],
		"renderer": RenderingServer.get_current_rendering_method(),
		"adapter": RenderingServer.get_video_adapter_name(), "load_ms": load_ms}
	_bench_enter(0)

func _bench_enter(k: int) -> void:
	var s: Dictionary = bench.stages[k]
	want_target = s.target
	want_distance = s.distance
	target = s.target
	distance = s.distance
	set_mode(s.mode)
	bench.stage = k
	bench.t = 0.0
	bench.stage_frames = []

func _bench_step(delta: float) -> void:
	bench.t += delta
	var s: Dictionary = bench.stages[bench.stage]
	# A slow drift during the stage, so the frames are not of a still picture.
	want_target = s.target + Vector3(sin(bench.t * 0.6), 0, cos(bench.t * 0.4)) * s.distance * 0.05
	if bench.t > 1.0:  # the first second warms up shaders and caches
		bench.stage_frames.append(delta * 1000.0)
	if bench.t > s.secs:
		var frames: Array = bench.stage_frames.duplicate()
		frames.sort()
		var sum := 0.0
		for f in frames:
			sum += f
		var n := frames.size()
		var img := get_viewport().get_texture().get_image()
		var shot := String(bench.out).path_join("%s_%s.png" % [bench.renderer, s.name])
		img.save_png(shot)
		bench.samples.append({"stage": s.name, "frames": n, "ms_mean": sum / max(n, 1), "ms_p50": frames[n / 2] if n > 0 else 0.0,
			"ms_p95": frames[int(n * 0.95)] if n > 0 else 0.0, "ms_max": frames[n - 1] if n > 0 else 0.0,
			"fps_mean": 1000.0 / max(sum / max(n, 1), 0.001),
			"draw_calls": Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME),
			"primitives": Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME),
			"video_mem_mb": Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED) / 1048576.0,
			"static_mem_mb": Performance.get_monitor(Performance.MEMORY_STATIC) / 1048576.0,
			"camera_distance": distance, "camera_height": camera.position.y, "screenshot": shot})
		if bench.stage + 1 < bench.stages.size():
			_bench_enter(bench.stage + 1)
		else:
			var report := {"off": diag_off, "renderer": bench.renderer, "adapter": bench.adapter, "load_ms": bench.load_ms, "window": get_viewport().get_visible_rect().size,
				"vsync": "off", "provinces": provinces.size(), "armies": armies.count(), "border_segments": border_segments, "border_meshes": border_meshes, "elevation_cells": int(hgrid.width) * int(hgrid.height), "stages": bench.samples}
			var f := FileAccess.open(String(bench.out).path_join("bench_%s.json" % bench.renderer), FileAccess.WRITE)
			f.store_string(JSON.stringify(report, "  "))
			f.close()
			print("bench written: ", String(bench.out))
			get_tree().quit()
