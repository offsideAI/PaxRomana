shader_type spatial;
render_mode cull_disabled, diffuse_lambert_wrap, specular_disabled;
// Palms, trees, bushes, the jungle canopy, and the small wooden things: colour comes from the mesh's
// vertices (painted in course/meshes.py), times a tint for each instance. Tops sway a little in the wind.

uniform float sway = 1.0;

void vertex() {
	float h = max(VERTEX.y - 1.5, 0.0);
	vec3 w = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	VERTEX.x += sway * h * 0.012 * sin(TIME * 1.1 + w.x * 0.13 + w.z * 0.11);
	VERTEX.z += sway * h * 0.009 * sin(TIME * 0.9 + w.x * 0.07 - w.z * 0.15);
}

void fragment() {
	ALBEDO = pow(COLOR.rgb, vec3(2.2)) * 1.55;
	ROUGHNESS = 1.0;
	EMISSION = ALBEDO * 0.1;      // leaves let some light through
	if (!FRONT_FACING) {
		NORMAL = -NORMAL;
	}
}
