// Terrain of the prototype: a grid displaced by the ETOPO 2022 elevation, lit by
// Godot. Two grids share this shader: a coarse one over the whole region and a
// fine one that follows the camera; under the fine one the coarse grid sinks
// a little and the depth test keeps the fine surface (no discard: it would cost
// the early depth test of the whole terrain).
// Colours come from the elevation and slope (the physical look) and from the
// map mode's colour map (mode_map.gdshader), drawn once per change of mode and
// read here with one filtered sample, so province edges are soft. The borders
// themselves are vector ribbons (border.gdshader).
shader_type spatial;
render_mode cull_back, diffuse_burley, specular_schlick_ggx;

uniform sampler2D height_tex : filter_linear, repeat_disable;         // metres
uniform sampler2D slope_tex : filter_linear_mipmap, repeat_disable;   // land slope, metres per degree east and north
uniform sampler2D id_tex : filter_nearest, repeat_disable;            // R, G province index + 1, B owner number
uniform sampler2D land_tex : filter_linear, repeat_disable;           // 1 land, 0 sea or lake
uniform sampler2D river_tex : filter_linear_mipmap, repeat_disable;
uniform sampler2D mode_tex : filter_linear_mipmap, repeat_disable;    // the mode's colours, premultiplied by how much
uniform sampler2D grain_tex : filter_linear_mipmap, repeat_enable;    // a small tile of value noise

uniform vec4 region;        // west, south, east, north (degrees)
uniform vec4 height_grid;   // west edge, north edge, width in degrees, height in degrees
uniform vec2 centre;        // lon, lat of the world origin
uniform float kx = 0.74;    // world x per degree of longitude
uniform float exaggeration = 9.0;
uniform int selected_id = 0;
uniform int hover_id = 0;
uniform float to_linear = 1.0;  // 1 where the renderer lights in linear space (Forward+, Mobile), 0 in Compatibility
uniform vec4 cut = vec4(1.0, 1.0, -1.0, -1.0);  // world x0, z0, x1, z1 where this grid sinks (empty: x0 > x1)

varying vec2 v_lonlat;
varying float v_height_m;

const float METRES_PER_UNIT = 111000.0;

vec2 lonlat_of(vec2 xz) { return vec2(xz.x / kx + centre.x, centre.y - xz.y); }
vec2 uv_ids(vec2 ll) { return vec2((ll.x - region.x) / (region.z - region.x), (region.w - ll.y) / (region.w - region.y)); }
vec2 uv_height(vec2 ll) { return vec2((ll.x - height_grid.x) / height_grid.z, (height_grid.y - ll.y) / height_grid.w); }

void vertex() {
	vec3 wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec2 ll = lonlat_of(wp.xz);
	float h = texture(height_tex, uv_height(ll)).r;
	float land = texture(land_tex, uv_ids(ll)).r;
	v_lonlat = ll;
	v_height_m = h;
	// Land never sinks under the water plane; the sea floor stays shallow under it (the water shows depth itself).
	float y = h > 0.0 ? h * exaggeration / METRES_PER_UNIT : max(h, -400.0) * 2.0 / METRES_PER_UNIT;
	if (land > 0.5) y = max(y, 0.0012);
	if (wp.x > cut.x && wp.x < cut.z && wp.z > cut.y && wp.z < cut.w) y -= 0.02;
	VERTEX.y = y;
}

void fragment() {
	vec2 ll = v_lonlat;
	vec2 uvi = uv_ids(ll);
	vec2 g = texture(slope_tex, uv_height(ll)).rg;
	float s = exaggeration / METRES_PER_UNIT;
	vec3 n = normalize(vec3(-g.x * s / kx, 1.0, g.y * s));
	float slope = 1.0 - n.y;
	float h = v_height_m;
	float land = texture(land_tex, uvi).r;

	// Physical colours: lowland, dry upland, rock, high rock and snow; drier towards the south.
	float grain = texture(grain_tex, ll * 0.9).r * 0.6 + texture(grain_tex, ll * 3.1).r * 0.4;
	vec3 low = mix(vec3(0.43, 0.49, 0.31), vec3(0.62, 0.57, 0.40), smoothstep(44.0, 37.0, ll.y));
	vec3 col = mix(low, vec3(0.56, 0.52, 0.37), smoothstep(250.0, 1000.0, h));
	col = mix(col, vec3(0.47, 0.43, 0.38), clamp(smoothstep(1300.0, 2300.0, h) + smoothstep(0.30, 0.6, slope) * 0.5, 0.0, 1.0));
	col = mix(col, vec3(0.80, 0.81, 0.82), smoothstep(2700.0, 3400.0, h) * (1.0 - smoothstep(0.30, 0.55, slope)) * 0.85);
	col *= 0.92 + 0.16 * grain;
	col = mix(col, vec3(dot(col, vec3(0.3, 0.59, 0.11))), 0.12) * vec3(1.03, 1.0, 0.94);  // less saturated, warmer

	// The mode's colour (premultiplied), with a little of the ground's grain.
	vec4 m = texture(mode_tex, uvi);
	col = col * (1.0 - m.a) + m.rgb * (0.88 + 0.12 * grain);
	vec3 c = texture(id_tex, uvi).rgb;
	int here = int(round(c.r * 255.0)) + int(round(c.g * 255.0)) * 256;
	if (here > 0 && here == hover_id) col *= 1.07;
	if (here > 0 && here == selected_id) col = col * 1.10 + vec3(0.03, 0.025, 0.0);

	// Lakes (water inside the land) and rivers.
	vec3 water = vec3(0.21, 0.36, 0.42);
	if (land < 0.5 && h > 0.0) col = mix(col, water, smoothstep(0.5, 0.2, land));
	col = mix(col, water * 0.95, texture(river_tex, uvi).r * 0.85 * step(0.5, land));
	if (land < 0.5 && h <= 0.0) col = vec3(0.08, 0.14, 0.18);  // the sea floor, under the water plane

	ALBEDO = mix(col, pow(clamp(col, 0.0, 1.0), vec3(2.2)), to_linear);  // the colours above are written in sRGB; Godot lights in linear space
	ROUGHNESS = 0.92 - 0.2 * smoothstep(2700.0, 3400.0, h);
	SPECULAR = 0.25;
	NORMAL = normalize((VIEW_MATRIX * vec4(n, 0.0)).xyz);
}
