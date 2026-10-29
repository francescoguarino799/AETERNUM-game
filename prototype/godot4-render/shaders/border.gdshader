// Province and state borders as ribbons over the terrain: each segment of the
// map's shared province edges, widened in screen space so its width stays the
// same number of pixels at every zoom. The vertices sit on the relief (the same
// elevation texture as the terrain) and the kind comes from the owners of the
// two sides, read from a palette so a change of owner needs no new mesh.
shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, cull_disabled;

uniform sampler2D height_tex : filter_linear, repeat_disable;
uniform sampler2D owner_tex : filter_nearest, repeat_disable;  // by province index: owner number in r (RG8)
uniform vec4 height_grid;
uniform vec2 centre;
uniform float kx = 0.74;
uniform float exaggeration = 9.0;
uniform float state_px = 2.2;
uniform float province_px = 1.0;
uniform float province_alpha = 0.5;  // fades out when far, set by the camera
uniform float lift = 0.002;
uniform int selected_id = 0;
uniform float to_linear = 1.0;

varying float v_kind;  // 0 province, 1 state, 2 selection
varying float v_across;

const float METRES_PER_UNIT = 111000.0;

float height_at(vec2 xz) {
	vec2 ll = vec2(xz.x / kx + centre.x, centre.y - xz.y);
	vec2 uv = vec2((ll.x - height_grid.x) / height_grid.z, (height_grid.y - ll.y) / height_grid.w);
	return max(texture(height_tex, uv).r, 0.0) * exaggeration / METRES_PER_UNIT + 0.0012;
}
int owner_of(int id) { return int(round(texelFetch(owner_tex, ivec2(id, 0), 0).r * 255.0)); }

void vertex() {
	// VERTEX.xz: this end; CUSTOM0.xy: the other end; CUSTOM0.z: side (-1, 1); CUSTOM0.w: along (-1 start, 1 end).
	// CUSTOM1.xy: the province index on each side.
	vec3 a = vec3(VERTEX.x, height_at(VERTEX.xz) + lift, VERTEX.z);
	vec3 b = vec3(CUSTOM0.x, height_at(CUSTOM0.xy) + lift, CUSTOM0.y);
	int left = int(CUSTOM1.x), right = int(CUSTOM1.y);
	bool state = owner_of(left) != owner_of(right);
	bool sel = selected_id > 0 && (left == selected_id || right == selected_id);
	v_kind = sel ? 2.0 : (state ? 1.0 : 0.0);
	float px = sel ? 3.0 : (state ? state_px : province_px);
	mat4 vp = PROJECTION_MATRIX * VIEW_MATRIX;
	vec4 ca = vp * vec4(a, 1.0), cb = vp * vec4(b, 1.0);
	vec2 sa = ca.xy / ca.w * VIEWPORT_SIZE * 0.5, sb = cb.xy / cb.w * VIEWPORT_SIZE * 0.5;
	vec2 dir = normalize(sb - sa + vec2(1e-6, 0.0));
	vec2 nrm = vec2(-dir.y, dir.x);
	// Half a width out on the side, and half a width past the end so joints close.
	vec2 off = (nrm * CUSTOM0.z + dir * CUSTOM0.w) * px * 0.5;
	POSITION = ca + vec4(off / (VIEWPORT_SIZE * 0.5) * ca.w, 0.0, 0.0);
	v_across = CUSTOM0.z;
}

void fragment() {
	vec3 ink = vec3(0.23, 0.11, 0.07);
	float a = 0.88;
	if (v_kind < 0.5) { ink = vec3(0.28, 0.21, 0.14); a = province_alpha; }
	if (v_kind > 1.5) { ink = vec3(0.96, 0.80, 0.42); a = 1.0; }
	// Soft edge across the ribbon: antialiased without MSAA.
	a *= 1.0 - smoothstep(0.55, 1.0, abs(v_across));
	ALBEDO = mix(ink, pow(ink, vec3(2.2)), to_linear);  // authored in sRGB
	ALPHA = a;
}
