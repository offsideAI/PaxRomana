shader_type sky;
// A tropical afternoon: deep blue overhead, pale at the horizon, fair-weather clouds drifting.

uniform sampler2D grain : filter_linear_mipmap, repeat_enable;
uniform vec3 zenith : source_color = vec3(0.16, 0.42, 0.86);
uniform vec3 horizon : source_color = vec3(0.66, 0.84, 0.97);
uniform vec3 below : source_color = vec3(0.10, 0.36, 0.60);

void sky() {
	vec3 d = EYEDIR;
	float h = max(d.y, 0.0);
	vec3 col = mix(horizon, zenith, pow(h, 0.5));
	if (d.y < 0.0) {
		col = mix(horizon, below, min(-d.y * 5.0, 1.0));
	}
	vec2 p = d.xz / (h + 0.12);
	float c = texture(grain, p * 0.07 + TIME * 0.0012).r * 0.65 + texture(grain, p * 0.19 + TIME * 0.002).r * 0.35;
	float cover = smoothstep(0.54, 0.70, c) * smoothstep(0.03, 0.22, d.y);
	float body = smoothstep(0.56, 0.85, c);
	col = mix(col, mix(vec3(0.80, 0.84, 0.90), vec3(1.0), body), cover * 0.94);
	if (LIGHT0_ENABLED) {
		col += smoothstep(0.9993, 0.9998, dot(d, LIGHT0_DIRECTION)) * LIGHT0_COLOR * 2.0;
	}
	COLOR = col;
}
