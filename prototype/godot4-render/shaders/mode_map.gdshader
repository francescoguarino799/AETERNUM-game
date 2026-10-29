// The map mode's colour map: one pixel per pixel of the province raster, the
// palette's colour of that province premultiplied by how much it covers the
// ground. Drawn once into a SubViewport when the mode changes; the terrain then
// reads it with one filtered sample instead of looking up provinces per pixel.
shader_type canvas_item;

uniform sampler2D id_tex : filter_nearest, repeat_disable;
uniform sampler2D palette_tex : filter_nearest, repeat_disable;
uniform vec2 ids_size;

void fragment() {
	ivec2 q = clamp(ivec2(UV * ids_size), ivec2(0), ivec2(ids_size) - 1);
	vec3 c = texelFetch(id_tex, q, 0).rgb;
	int id = int(round(c.r * 255.0)) + int(round(c.g * 255.0)) * 256;
	vec4 pal = id > 0 ? texelFetch(palette_tex, ivec2(id, 0), 0) : vec4(0.0);
	COLOR = vec4(pal.rgb * pal.a, pal.a);
}
