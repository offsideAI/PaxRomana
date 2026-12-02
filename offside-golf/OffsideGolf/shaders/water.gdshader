shader_type spatial;
render_mode cull_disabled, diffuse_lambert;
// Sea, lagoon, pond and stream. The mesh carries what the shader needs in its vertex colours:
// red is depth (0 at the shore, 1 deep), green is foam, blue says the water flows (the stream).

uniform sampler2D grain : filter_linear_mipmap, repeat_enable;
uniform vec3 shallow : source_color = vec3(0.230, 0.760, 0.730);
uniform vec3 mid : source_color = vec3(0.078, 0.588, 0.737);
uniform vec3 deep : source_color = vec3(0.039, 0.329, 0.588);
uniform vec3 foam_colour : source_color = vec3(0.961, 0.988, 0.980);

varying vec3 wpos;

void vertex() {
	wpos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	float depth = COLOR.r;
	float flow = COLOR.b;
	vec3 col = mix(shallow, mid, smoothstep(0.0, 0.45, depth)) * (0.92 + 0.16 * texture(grain, wpos.xz * 0.02).r);
	col = mix(col, deep, smoothstep(0.35, 1.0, depth));
	vec2 drift = vec2(TIME * 0.02, TIME * 0.013);
	float n1 = texture(grain, wpos.xz * 0.06 + drift).r;
	float n2 = texture(grain, wpos.xz * 0.19 - drift * 1.7).r;
	float streak = texture(grain, UV * vec2(1.5, 0.5) + vec2(0.0, -TIME * 0.25)).r;
	float lace = mix(0.5 * (n1 + n2), streak, flow);
	float edge = smoothstep(0.55, 0.75, COLOR.g + (lace - 0.5) * 0.9 + 0.06 * sin(TIME * 1.3 + wpos.x * 0.2));
	col = mix(col, foam_colour, edge);
	col += smoothstep(0.80, 0.92, n1 * n2 * 2.3) * (1.0 - flow) * 0.12;
	ALBEDO = col;
	ROUGHNESS = 0.15;
	SPECULAR = 0.6;
}
