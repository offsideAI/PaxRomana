class_name Course
extends Node3D
## Offside Island: loads the course written by course/export_godot.py, answers questions about it (how high
## is the ground here, what is it made of), and builds what the ball collides with and what the player sees.
##
## Axes: x east, y up, z south. The island sits in a 1280 m square centred on the origin.

const N := 1025                 # height samples per side
const CELL := 1.25              # metres between them
const HALF := 640.0
const MASK_N := 2048            # surface-type samples per side
const DIR := "res://course/"

var info: Dictionary
var holes: Array = []
var heights: PackedFloat32Array
var water: PackedFloat32Array
var surface: PackedByteArray
var grain: NoiseTexture2D
var sun: DirectionalLight3D
var _instances: PackedFloat32Array
var _flags: Array[Node3D] = []


static func v3(a: Array) -> Vector3:
	return Vector3(a[0], a[1], a[2])


func load_data() -> void:
	info = JSON.parse_string(FileAccess.get_file_as_string(DIR + "course.json"))
	holes = info.holes
	heights = FileAccess.get_file_as_bytes(DIR + "height.bin").to_float32_array()
	water = FileAccess.get_file_as_bytes(DIR + "water.bin").to_float32_array()
	surface = FileAccess.get_file_as_bytes(DIR + "surface.bin")
	_instances = FileAccess.get_file_as_bytes(DIR + "instances.bin").to_float32_array()
	assert(heights.size() == N * N and surface.size() == MASK_N * MASK_N)


# ---------------------------------------------------------------- questions

## Height of the ground under `p`, on the same triangles the collider and the terrain mesh use.
func ground_height(p: Vector3) -> float:
	var u := clampf((p.x + HALF) / CELL, 0.0, N - 1.001)
	var v := clampf((p.z + HALF) / CELL, 0.0, N - 1.001)
	var i := int(u)
	var j := int(v)
	var fu := u - i
	var fv := v - j
	var k := j * N + i
	var h00 := heights[k]
	var h10 := heights[k + 1]
	var h01 := heights[k + N]
	var h11 := heights[k + N + 1]
	if fu + fv <= 1.0:
		return h00 + (h10 - h00) * fu + (h01 - h00) * fv
	return h11 + (h01 - h11) * (1.0 - fu) + (h10 - h11) * (1.0 - fv)


func on_ground(p: Vector3) -> Vector3:
	return Vector3(p.x, ground_height(p), p.z)


func ground_normal(p: Vector3) -> Vector3:
	var e := 0.6
	var dx := ground_height(p + Vector3(e, 0, 0)) - ground_height(p - Vector3(e, 0, 0))
	var dz := ground_height(p + Vector3(0, 0, e)) - ground_height(p - Vector3(0, 0, e))
	return Vector3(-dx, 2.0 * e, -dz).normalized()


func surface_at(p: Vector3) -> int:
	var i := clampi(int((p.x + HALF) / (2.0 * HALF) * MASK_N), 0, MASK_N - 1)
	var j := clampi(int((p.z + HALF) / (2.0 * HALF) * MASK_N), 0, MASK_N - 1)
	return surface[j * MASK_N + i]


## Height of the water surface over `p` (the sea is 0; land with no water over it also answers 0, which is
## always below the ground there).
func water_level(p: Vector3) -> float:
	var i := clampi(roundi((p.x + HALF) / CELL), 0, N - 1)
	var j := clampi(roundi((p.z + HALF) / CELL), 0, N - 1)
	return water[j * N + i]


func is_wet(p: Vector3) -> bool:
	return ground_height(p) < water_level(p) - 0.02


## The nearest point to `from`, looking back towards `towards`, where a ball may be dropped: mown or
## unmown grass, not water, sand, rock or jungle.
func drop_point(from: Vector3, towards: Vector3) -> Vector3:
	var flat := Vector3(towards.x - from.x, 0, towards.z - from.z)
	var dist := flat.length()
	var dir := flat / maxf(dist, 0.001)
	var d := 0.0
	while d <= dist:
		var q := from + dir * d
		var s := surface_at(q)
		if s == Ball.ROUGH or s == Ball.FAIRWAY or s == Ball.NATIVE or s == Ball.FRINGE or s == Ball.TEE:
			# two more metres in, to be clear of the edge
			var q2 := from + dir * minf(d + 2.0, dist)
			return on_ground(q2 if not is_wet(q2) else q)
		d += 0.5
	return on_ground(towards)


# ---------------------------------------------------------------- what the ball hits

func build_collision() -> void:
	var ground := StaticBody3D.new()
	ground.name = "Ground"
	ground.collision_layer = Ball.LAYER_GROUND
	ground.collision_mask = 0
	var gm := PhysicsMaterial.new()
	gm.friction = 1.0
	gm.bounce = 0.0
	ground.physics_material_override = gm
	var shape := HeightMapShape3D.new()
	shape.map_width = N
	shape.map_depth = N
	var scaled := PackedFloat32Array()
	scaled.resize(N * N)
	for k in N * N:
		scaled[k] = heights[k] / CELL
	shape.map_data = scaled
	var cs := CollisionShape3D.new()
	cs.shape = shape
	cs.scale = Vector3(CELL, CELL, CELL)       # the shape has one sample a metre; this spreads it to 1.25
	ground.add_child(cs)
	add_child(ground)

	# a cup in every green: a ring of wall and a floor, felt only by a ball that is inside the rim
	var cup_shape := _cup_shape()
	for h in holes:
		var cup := StaticBody3D.new()
		cup.name = "Cup%d" % int(h.n)
		cup.collision_layer = Ball.LAYER_CUP
		cup.collision_mask = 0
		cup.physics_material_override = gm
		var c := CollisionShape3D.new()
		c.shape = cup_shape
		cup.add_child(c)
		add_child(cup)
		cup.global_position = v3(h.pin)

	# trunks of the palms and trees near play
	var trunks := StaticBody3D.new()
	trunks.name = "Trunks"
	trunks.collision_layer = Ball.LAYER_PROPS
	trunks.collision_mask = 0
	var tm := PhysicsMaterial.new()
	tm.friction = 0.6
	tm.bounce = 0.35
	trunks.physics_material_override = tm
	add_child(trunks)
	var span: Array = info.instances.trunks
	var start := int(span[0])
	for n in int(span[1]):
		var o := start + n * 5
		var cyl := CylinderShape3D.new()
		cyl.radius = _instances[o + 3]
		cyl.height = _instances[o + 4]
		var c := CollisionShape3D.new()
		c.shape = cyl
		trunks.add_child(c)
		c.position = Vector3(_instances[o], _instances[o + 1] + cyl.height * 0.5, _instances[o + 2])


func _cup_shape() -> ConcavePolygonShape3D:
	var faces := PackedVector3Array()
	var segs := 24
	var r := Ball.CUP_RADIUS
	var d := -Ball.CUP_DEPTH
	for s in segs:
		var a0 := TAU * s / segs
		var a1 := TAU * (s + 1) / segs
		var p0 := Vector3(cos(a0) * r, 0, sin(a0) * r)
		var p1 := Vector3(cos(a1) * r, 0, sin(a1) * r)
		var q0 := p0 + Vector3(0, d, 0)
		var q1 := p1 + Vector3(0, d, 0)
		faces.append_array([p0, q0, p1, p1, q0, q1, Vector3(0, d, 0), q1, q0])
	var shape := ConcavePolygonShape3D.new()
	shape.backface_collision = true
	shape.set_faces(faces)
	return shape


# ---------------------------------------------------------------- what the player sees

func build_visuals() -> void:
	var noise := FastNoiseLite.new()
	noise.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	noise.frequency = 0.02
	noise.fractal_octaves = 4
	grain = NoiseTexture2D.new()
	grain.width = 256
	grain.height = 256
	grain.seamless = true
	grain.generate_mipmaps = true
	grain.noise = noise

	var splat_img := Image.create_from_data(1024, 1024, false, Image.FORMAT_RGBA8,
			FileAccess.get_file_as_bytes(DIR + "splat.bin"))
	var terrain_mat := _material("res://shaders/terrain.gdshader")
	terrain_mat.set_shader_parameter("splat", ImageTexture.create_from_image(splat_img))
	var water_mat := _material("res://shaders/water.gdshader")
	var fall_mat := _material("res://shaders/waterfall.gdshader")
	var leaf_mat := _material("res://shaders/foliage.gdshader")
	var still_mat := _material("res://shaders/foliage.gdshader")
	still_mat.set_shader_parameter("sway", 0.0)

	# the ground, in 80 m chunks: full detail close by, a coarse copy beyond
	var has_fine := {}
	for c in info.chunks:
		has_fine[c.name] = c.has_lod0
	var terrain: Node3D = load(DIR + "terrain.glb").instantiate()
	terrain.name = "Terrain"
	add_child(terrain)
	for mi in terrain.get_children():
		if mi is MeshInstance3D:
			mi.material_override = terrain_mat
			mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			if String(mi.name).ends_with("lod0"):
				mi.visibility_range_end = 160.0
			elif has_fine.get(String(mi.name), false):
				mi.visibility_range_begin = 160.0

	var waters: Node3D = load(DIR + "water.glb").instantiate()
	waters.name = "Water"
	add_child(waters)
	for mi in waters.get_children():
		if mi is MeshInstance3D:
			mi.material_override = fall_mat if String(mi.name) == "waterfall" else water_mat
			mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF

	var props: Node3D = load(DIR + "props.glb").instantiate()
	var meshes := {}
	for mi in props.get_children():
		if mi is MeshInstance3D:
			meshes[String(mi.name)] = mi.mesh
	props.free()

	var scenery := Node3D.new()
	scenery.name = "Scenery"
	add_child(scenery)
	for key in meshes:
		if String(key).begins_with("canopy"):
			var mi := MeshInstance3D.new()
			mi.mesh = meshes[key]
			mi.material_override = still_mat
			scenery.add_child(mi)
	# name, how far the detailed model is drawn, and whether a simpler one takes over beyond that
	for spec in [["palm", 170.0, true], ["tree", 170.0, true], ["bush", 150.0, false], ["fern", 90.0, false],
			["rock", 180.0, false]]:
		_scatter(scenery, spec[0], meshes, leaf_mat if spec[0] != "rock" else still_mat, spec[1], spec[2])

	var house := MeshInstance3D.new()
	house.mesh = meshes["clubhouse"]
	house.material_override = still_mat
	scenery.add_child(house)
	house.position = v3(info.clubhouse) - Vector3(0, 0.1, 0)
	var bridge := MeshInstance3D.new()
	bridge.mesh = meshes["bridge"]
	bridge.material_override = still_mat
	scenery.add_child(bridge)
	bridge.position = v3(info.bridge.pos)
	bridge.rotation.y = info.bridge.yaw

	var cup_mesh := CylinderMesh.new()
	cup_mesh.top_radius = Ball.CUP_RADIUS
	cup_mesh.bottom_radius = Ball.CUP_RADIUS
	cup_mesh.height = Ball.CUP_DEPTH
	cup_mesh.radial_segments = 20
	cup_mesh.cap_top = false
	cup_mesh.flip_faces = true
	var dark := StandardMaterial3D.new()
	dark.albedo_color = Color(0.03, 0.03, 0.03)
	dark.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	dark.cull_mode = BaseMaterial3D.CULL_DISABLED
	for h in holes:
		var pin := v3(h.pin)
		var flag := MeshInstance3D.new()
		flag.mesh = meshes["flag"]
		flag.material_override = still_mat
		scenery.add_child(flag)
		flag.position = pin
		flag.rotation.y = 0.6 * h.n
		_flags.append(flag)
		var cup := MeshInstance3D.new()
		cup.mesh = cup_mesh
		cup.material_override = dark
		scenery.add_child(cup)
		cup.position = pin + Vector3(0, -Ball.CUP_DEPTH * 0.5 + 0.004, 0)
		var tee := v3(h.tee)
		var along := Vector3(h.tee_dir[0], 0, h.tee_dir[1])
		var side := along.cross(Vector3.UP)
		for sgn in [-1.0, 1.0]:
			var m := MeshInstance3D.new()
			m.mesh = meshes["tee_marker"]
			m.material_override = still_mat
			scenery.add_child(m)
			m.position = on_ground(tee + along * 1.2 + side * 2.6 * sgn)
	_build_sky()


func _material(path: String) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = load(path)
	m.set_shader_parameter("grain", grain)
	return m


## Draws every plant of one kind with MultiMeshes, one per 160 m square so those out of view are skipped.
func _scatter(parent: Node3D, kind: String, meshes: Dictionary, mat: Material, near: float, has_far: bool) -> void:
	var span: Array = info.instances[kind]
	var start := int(span[0])
	var cells := {}
	for n in int(span[1]):
		var o := start + n * 6
		var key := Vector2i(int(floor(_instances[o] / 160.0)), int(floor(_instances[o + 2] / 160.0)))
		if not cells.has(key):
			cells[key] = []
		cells[key].append(o)
	for key in cells:
		var offs: Array = cells[key]
		var mm := MultiMesh.new()
		mm.transform_format = MultiMesh.TRANSFORM_3D
		mm.use_colors = true
		mm.mesh = meshes[kind]
		mm.instance_count = offs.size()
		for k in offs.size():
			var o: int = offs[k]
			var s := _instances[o + 4]
			var basis := Basis(Vector3.UP, _instances[o + 3]).scaled(Vector3(s, s, s))
			mm.set_instance_transform(k, Transform3D(basis, Vector3(_instances[o], _instances[o + 1], _instances[o + 2])))
			var t := 0.74 + 0.26 * _instances[o + 5]
			mm.set_instance_color(k, Color(t, t, t))
		var mmi := MultiMeshInstance3D.new()
		mmi.multimesh = mm
		mmi.material_override = mat
		mmi.visibility_range_end = near
		mmi.cast_shadow = (GeometryInstance3D.SHADOW_CASTING_SETTING_ON if kind in ["palm", "tree"]
				else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF)
		parent.add_child(mmi)
		if has_far:
			var far := MultiMesh.new()
			far.transform_format = MultiMesh.TRANSFORM_3D
			far.use_colors = true
			far.mesh = meshes[kind + "_far"]
			far.instance_count = offs.size()
			for k in offs.size():
				far.set_instance_transform(k, mm.get_instance_transform(k))
				far.set_instance_color(k, mm.get_instance_color(k))
			var fi := MultiMeshInstance3D.new()
			fi.multimesh = far
			fi.material_override = mat
			fi.visibility_range_begin = near
			fi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			parent.add_child(fi)


func _build_sky() -> void:
	sun = DirectionalLight3D.new()
	sun.name = "Sun"
	add_child(sun)
	# the sun stands in the south-east, 50 degrees up (the same as in the Blender scene)
	var az := deg_to_rad(-58.0)
	var el := deg_to_rad(50.0)
	var to_sun := Vector3(cos(el) * cos(az), sin(el), -cos(el) * sin(az))
	sun.look_at_from_position(to_sun * 100.0, Vector3.ZERO)
	sun.light_color = Color(1.0, 0.96, 0.88)
	sun.light_energy = 0.86
	sun.shadow_enabled = true
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	sun.directional_shadow_max_distance = 110.0
	sun.shadow_bias = 0.06

	var sky_mat := ShaderMaterial.new()
	sky_mat.shader = load("res://shaders/sky.gdshader")
	sky_mat.set_shader_parameter("grain", grain)
	var sky := Sky.new()
	sky.sky_material = sky_mat
	sky.radiance_size = Sky.RADIANCE_SIZE_32
	sky.process_mode = Sky.PROCESS_MODE_REALTIME
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.62, 0.76, 0.92)
	env.ambient_light_energy = 0.44
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.fog_enabled = true
	env.fog_light_color = Color(0.62, 0.80, 0.95)
	env.fog_density = 0.0002
	env.fog_sky_affect = 0.0
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)


## Shows the flag of hole `n` only (1 to 18; 0 shows them all).
func show_flag(n: int) -> void:
	for k in _flags.size():
		_flags[k].visible = n == 0 or k == n - 1
