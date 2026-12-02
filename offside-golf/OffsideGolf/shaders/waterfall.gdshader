shader_type spatial;
render_mode unshaded, cull_disabled;
// The waterfall: streaks of white running down a sheet.

uniform sampler2D grain : filter_linear_mipmap, repeat_enable;
uniform vec3 water : source_color = vec3(0.471, 0.784, 0.863);

void fragment() {
	float s1 = texture(grain, UV * vec2(2.5, 0.35) + vec2(0.0, -TIME * 0.55)).r;
	float s2 = texture(grain, UV * vec2(5.0, 0.6) + vec2(0.3, -TIME * 0.8)).r;
	float white = smoothstep(0.5, 0.95, 0.6 * (s1 + s2) + COLOR.g * 0.45);
	ALBEDO = mix(water, vec3(1.0), white);
}
