shader_type spatial;
render_mode cull_back, diffuse_lambert, specular_disabled;
// The ground. What grows where comes from the splat map written by course/export_godot.py: red is fairway
// and tee, green the putting surface and its fringe, blue sand, alpha how wild the ground is. Each channel
// is a soft distance with its edge at 0.5, so edges stay crisp close up. Colours match the Blender scene.

uniform sampler2D splat : filter_linear, repeat_disable;
uniform sampler2D grain : filter_linear_mipmap, repeat_enable;
uniform vec3 rough0 : source_color = vec3(0.173, 0.416, 0.141);
uniform vec3 rough1 : source_color = vec3(0.251, 0.502, 0.173);
uniform vec3 native0 : source_color = vec3(0.486, 0.549, 0.243);
uniform vec3 native1 : source_color = vec3(0.376, 0.494, 0.204);
uniform vec3 jungle_floor : source_color = vec3(0.173, 0.306, 0.133);
uniform vec3 fair0 : source_color = vec3(0.361, 0.667, 0.227);
uniform vec3 fair1 : source_color = vec3(0.439, 0.753, 0.275);
uniform vec3 fringe : source_color = vec3(0.408, 0.698, 0.259);
uniform vec3 green0 : source_color = vec3(0.518, 0.824, 0.345);
uniform vec3 green1 : source_color = vec3(0.573, 0.871, 0.384);
uniform vec3 sand0 : source_color = vec3(0.941, 0.878, 0.690);
uniform vec3 sand1 : source_color = vec3(0.886, 0.808, 0.604);
uniform vec3 wet_sand : source_color = vec3(0.588, 0.518, 0.376);
uniform vec3 rock0 : source_color = vec3(0.439, 0.416, 0.384);
uniform vec3 rock1 : source_color = vec3(0.612, 0.588, 0.541);

varying vec3 wpos;
varying float up;

void vertex() {
	wpos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	up = NORMAL.y;
}

void fragment() {
	vec2 uv = vec2(wpos.x + 640.625, wpos.z + 639.375) / 1280.0;
	vec4 s = texture(splat, uv);
	float big = texture(grain, wpos.xz * 0.011).r;
	float fine = texture(grain, wpos.xz * 0.23).r;
	vec3 col = mix(rough0, rough1, smoothstep(0.35, 0.65, big));
	col = mix(col, mix(native0, native1, fine), smoothstep(0.26, 0.34, s.a));
	col = mix(col, jungle_floor, smoothstep(0.46, 0.54, s.a));
	vec3 sand = mix(sand0, sand1, fine);
	sand = mix(sand, wet_sand, 0.45 * smoothstep(0.45, 0.0, wpos.y));
	col = mix(col, sand, smoothstep(0.47, 0.53, s.b));
	col = mix(col, mix(rock0, rock1, 0.5 * (big + fine)), smoothstep(0.64, 0.52, up));
	float stripe = smoothstep(-0.25, 0.25, sin((wpos.x - wpos.z) * 0.45));
	col = mix(col, mix(fair0, fair1, stripe), smoothstep(0.47, 0.53, s.r));
	col = mix(col, fringe, smoothstep(0.31, 0.35, s.g));
	float mown = smoothstep(-0.3, 0.3, sin((wpos.x + wpos.z) * 1.6));
	col = mix(col, mix(green0, green1, mown), smoothstep(0.485, 0.515, s.g));
	ALBEDO = col * (0.74 + 0.16 * fine);
	ROUGHNESS = 1.0;
}
