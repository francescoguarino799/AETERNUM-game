// Placeholder of a court portrait: a bust in shadow against a varnished ground,
// the garment in the state's colour. No face is drawn or imitated: there is no
// portrait asset yet (docs/godot4-evaluation.md).
shader_type canvas_item;

uniform vec4 garment : source_color = vec4(0.45, 0.30, 0.25, 1.0);
uniform float female = 0.0;

float ellipse(vec2 p, vec2 c, vec2 r) { vec2 d = (p - c) / r; return 1.0 - smoothstep(0.92, 1.0, dot(d, d)); }

void fragment() {
	vec2 p = UV;
	// Varnished ground: warm brown, darker at the edges, light from the upper left.
	float vign = smoothstep(1.05, 0.25, length((p - vec2(0.42, 0.38)) * vec2(1.0, 0.85)));
	vec3 col = mix(vec3(0.07, 0.05, 0.035), vec3(0.30, 0.22, 0.13), vign);
	// Bust: shoulders, neck, head; a cap or a veil.
	float shoulders = ellipse(p, vec2(0.5, 1.02), vec2(0.46, 0.30));
	float neck = ellipse(p, vec2(0.5, 0.68), vec2(0.07, 0.10));
	float head = ellipse(p, vec2(0.5, 0.45), vec2(0.15, 0.19));
	float cap = female > 0.5 ? ellipse(p, vec2(0.5, 0.42), vec2(0.21, 0.26)) * step(p.y, 0.62) : ellipse(p, vec2(0.5, 0.30), vec2(0.18, 0.09));
	float light = clamp(1.15 - p.x * 0.9, 0.35, 1.0);
	vec3 skin = vec3(0.22, 0.16, 0.12) * light;  // in shadow: a silhouette, not a face
	vec3 cloth = garment.rgb * (0.45 + 0.4 * light);
	col = mix(col, cloth, shoulders);
	col = mix(col, skin, max(neck, head) * (1.0 - shoulders));
	col = mix(col, cloth * 0.7, cap * (1.0 - shoulders));
	// A fine craquelure-like grain.
	float g = fract(sin(dot(floor(p * 180.0), vec2(12.9898, 78.233))) * 43758.5453);
	col *= 0.96 + 0.06 * g;
	COLOR = vec4(col, 1.0);
}
