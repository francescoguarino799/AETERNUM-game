// Sea of the prototype: a plane at sea level. Its colour follows the real depth
// of ETOPO 2022 (shallow shelves lighter, basins deep), with a band of lighter
// water against the coast from the Natural Earth land mask and slow ripples.
shader_type spatial;
render_mode cull_disabled, specular_schlick_ggx;

uniform sampler2D height_tex : filter_linear, repeat_disable;
uniform sampler2D land_tex : filter_linear, repeat_disable;
uniform vec4 region;
uniform vec4 height_grid;
uniform vec2 centre;
uniform float kx = 0.74;
uniform float to_linear = 1.0;

vec2 lonlat_of(vec2 xz) { return vec2(xz.x / kx + centre.x, centre.y - xz.y); }

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vnoise(vec2 p) {
	vec2 i = floor(p), f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1, 0)), u.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), u.x), u.y);
}

varying vec2 v_lonlat;
void vertex() { v_lonlat = lonlat_of((MODEL_MATRIX * vec4(VERTEX, 1.0)).xz); }

void fragment() {
	vec2 ll = v_lonlat;
	vec2 uvh = vec2((ll.x - height_grid.x) / height_grid.z, (height_grid.y - ll.y) / height_grid.w);
	vec2 uvi = vec2((ll.x - region.x) / (region.z - region.x), (region.w - ll.y) / (region.w - region.y));
	float land = texture(land_tex, uvi).r;
	float h = texture(height_tex, uvh).r;
	if (land > 0.5 || (h > 0.0 && land > 0.4)) discard;  // opaque: the coast is cut, not blended
	float depth = clamp(-h, 0.0, 4000.0);
	float t = sqrt(depth / 4000.0);
	vec3 shallow = vec3(0.24, 0.43, 0.45), mid = vec3(0.11, 0.25, 0.32), deep = vec3(0.05, 0.12, 0.19);
	vec3 col = mix(shallow, mid, smoothstep(0.0, 0.35, t));
	col = mix(col, deep, smoothstep(0.35, 0.95, t));
	float coast = smoothstep(0.05, 0.5, land);
	col = mix(col, vec3(0.42, 0.58, 0.56), coast * 0.45);
	// Ripples: two slow drifting noise fields bend the normal a little.
	float tt = TIME * 0.03;
	vec2 p = ll * 40.0;
	float e = 0.15;
	float n0 = vnoise(p + vec2(tt, tt * 0.7)) + vnoise(p * 1.9 - vec2(tt * 1.3, 0.0)) * 0.5;
	float nx = vnoise(p + vec2(e, 0) + vec2(tt, tt * 0.7)) + vnoise((p + vec2(e, 0)) * 1.9 - vec2(tt * 1.3, 0.0)) * 0.5;
	float nz = vnoise(p + vec2(0, e) + vec2(tt, tt * 0.7)) + vnoise((p + vec2(0, e)) * 1.9 - vec2(tt * 1.3, 0.0)) * 0.5;
	vec3 n = normalize(vec3((n0 - nx) * 0.18, 1.0, (n0 - nz) * 0.18));
	ALBEDO = mix(col, pow(col, vec3(2.2)), to_linear);  // authored in sRGB
	ROUGHNESS = 0.42;
	SPECULAR = 0.35;
	METALLIC = 0.0;
	NORMAL = normalize((VIEW_MATRIX * vec4(n, 0.0)).xyz);
}
