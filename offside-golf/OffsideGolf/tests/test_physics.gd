extends SceneTree
## Checks the physics against the real game, without a headset or a window:
##
##     godot --headless --fixed-fps 90 --path . -s tests/test_physics.gd
##
## 1. A tour-average swing with every club: ball speed, launch and spin against TrackMan's PGA Tour
##    averages, then the carry the engine's physics actually produces.
## 2. Greens: a ball rolled at Stimpmeter speed should run about ten feet.
## 3. The cup: a putt at holing pace drops, one that is too fast runs over, one that is wide misses.
## 4. The island: the collider agrees with the height data, every tee and pin is where it should be, and a
##    drive from the first tee comes to rest somewhere sensible.

const YARD := 0.9144

var failures := 0


class Flat:
	## A stand-in course: level ground, with the surface chosen by lane (x).
	var lanes := {}
	func surface_at(p: Vector3) -> int:
		return lanes.get(roundi(p.x / 30.0), Ball.FAIRWAY)
	func water_level(_p: Vector3) -> float:
		return -100.0
	func ground_height(_p: Vector3) -> float:
		return 0.0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
	print("  %s  %s" % ["ok  " if ok else "FAIL", what])


func _initialize() -> void:
	_run()


func wait_all(balls: Array, limit := 60.0) -> void:
	var t := 0.0
	while t < limit:
		await physics_frame
		t += 1.0 / Engine.physics_ticks_per_second
		var busy := false
		for b in balls:
			if b.in_play:
				busy = true
		if not busy:
			return


func new_ball(world: Node3D, course) -> Ball:
	var b := Ball.new()
	b.course = course
	world.add_child(b)
	return b


func _run() -> void:
	await physics_frame
	print("physics: %s at %d Hz" % [ProjectSettings.get_setting("physics/3d/physics_engine"),
			Engine.physics_ticks_per_second])
	var world := Node3D.new()
	root.add_child(world)
	var ground := StaticBody3D.new()
	var plane := CollisionShape3D.new()
	plane.shape = WorldBoundaryShape3D.new()
	ground.add_child(plane)
	ground.collision_layer = Ball.LAYER_GROUND
	var gm := PhysicsMaterial.new()
	gm.friction = 1.0
	gm.bounce = 0.0
	ground.physics_material_override = gm
	world.add_child(ground)
	var flat := Flat.new()

	# ---- 1. every club, a tour-average swing
	print("\n1. Tour-average swings (TrackMan PGA Tour averages in brackets)")
	var balls: Array = []
	var carries := {}
	for i in Clubs.PUTTER:
		var c: Clubs.Club = Clubs.list[i]
		var row: Array = Clubs.TABLE[i]
		var out := Clubs.swing(c, Vector3.FORWARD, 1.0)
		var v: Vector3 = out.velocity
		var speed := v.length() / Clubs.MPH
		var launch := rad_to_deg(asin(v.y / v.length()))
		var spin: float = out.spin.length() / Clubs.RPM
		check(absf(speed - row[7]) < 0.5 and absf(launch - row[8]) < 0.2 and absf(spin - row[9]) < 30.0,
				"%-15s loft %4.1f  ball %5.1f mph (%.0f)  launch %4.1f (%.1f)  spin %5.0f rpm (%.0f)" % [
				c.name, rad_to_deg(c.loft), speed, row[7], launch, row[8], spin, row[9]])
		var b := new_ball(world, flat)
		b.place(Vector3(i * 30.0, 0, 0), 0.03 if i == 0 else 0.0)
		b.launch(v, out.spin)
		b.landed.connect(func(p: Vector3): carries[i] = -p.z)
		balls.append(b)
	await wait_all(balls)
	print("   carry, as flown by the engine:")
	for i in Clubs.PUTTER:
		var row: Array = Clubs.TABLE[i]
		var b: Ball = balls[i]
		var carry: float = carries.get(i, 0.0)
		var total := -b.global_position.z
		check(absf(carry - row[10]) / row[10] < 0.06, "%-15s carry %5.1f m / %3.0f yd (%3.0f yd)  apex %4.1f m  runs %4.1f m on fairway" % [
				Clubs.list[i].name, carry, carry / YARD, row[10] / YARD, b.apex, total - carry])
		if i == 0:
			check(total - carry > 10.0 and total - carry < 45.0, "a drive runs on 10 to 45 m after it lands")
		b.queue_free()
	# the same three shots again, landing on a green
	flat.lanes = {0: Ball.GREEN, 1: Ball.GREEN, 2: Ball.GREEN}
	var picks := [0, 6, 11]
	var onto := []
	for k in 3:
		var out := Clubs.swing(Clubs.list[picks[k]], Vector3.FORWARD, 1.0)
		var b := new_ball(world, flat)
		b.place(Vector3(k * 30.0, 0, 0))
		b.launch(out.velocity, out.spin)
		var entry := [b, 0.0]
		b.landed.connect(func(p: Vector3): entry[1] = -p.z)
		onto.append(entry)
	await wait_all([onto[0][0], onto[1][0], onto[2][0]])
	var runs := []
	for k in 3:
		var b: Ball = onto[k][0]
		var first: float = onto[k][1]
		runs.append(-b.global_position.z - first)
		b.queue_free()
	print("   landing on a green instead, the run after the first bounce: driver %.1f m, 7 iron %.1f m, sand wedge %.1f m" % runs)
	check(runs[1] < 12.0 and runs[2] < 5.0 and runs[2] > -6.0, "an iron holds a green; a wedge stops within a few metres")

	# ---- 2. greens
	print("\n2. Rolling")
	flat.lanes = {0: Ball.GREEN, 1: Ball.FAIRWAY, 2: Ball.ROUGH, 3: Ball.BUNKER}
	balls = []
	for i in 4:
		var b := new_ball(world, flat)
		b.place(Vector3(i * 30.0, 0, 0))
		b.launch(Vector3(0, 0, -1.83), Vector3(-1.83 / Ball.RADIUS, 0, 0))
		balls.append(b)
	await wait_all(balls)
	var roll: float = -balls[0].global_position.z
	check(absf(roll - 3.05) < 0.35, "green: a ball rolled at 1.83 m/s runs %.2f m (a Stimpmeter reading of %.1f ft)" % [
			roll, roll / 0.3048])
	print("        the same roll on fairway %.2f m, rough %.2f m, sand %.2f m" % [
			-balls[1].global_position.z, -balls[2].global_position.z, -balls[3].global_position.z])
	check(-balls[1].global_position.z < roll and -balls[2].global_position.z < -balls[1].global_position.z,
			"longer grass holds the ball back more")
	for b in balls:
		b.queue_free()
	var drop := new_ball(world, flat)
	drop.global_position = Vector3(30, 1.0 + Ball.RADIUS, 0)
	drop.launch(Vector3.ZERO, Vector3.ZERO)
	var best := 0.0
	var fell := false
	for f in 220:
		await physics_frame
		if drop.linear_velocity.y > 0.0:
			fell = true
		if fell:
			best = maxf(best, drop.global_position.y - Ball.RADIUS)
	check(best > 0.05 and best < 0.3, "a ball dropped from 1 m onto fairway bounces to %.2f m" % best)
	drop.queue_free()

	# ---- 3. the cup
	print("\n3. The cup")
	flat.lanes = {0: Ball.GREEN, 1: Ball.GREEN, 2: Ball.GREEN, 3: Ball.GREEN}
	var cup_shape: ConcavePolygonShape3D = Course.new()._cup_shape()
	var cases := [[1.6, 0.0, true, "holing pace, dead centre"], [3.3, 0.0, false, "far too fast, dead centre"],
			[1.6, 0.03, true, "holing pace, 3 cm off line"], [1.6, 0.075, false, "holing pace, 7.5 cm wide"]]
	balls = []
	for i in cases.size():
		var pin := Vector3(i * 30.0, 0, -2.0)
		var cup := StaticBody3D.new()
		cup.collision_layer = Ball.LAYER_CUP
		var cs := CollisionShape3D.new()
		cs.shape = cup_shape
		cup.add_child(cs)
		world.add_child(cup)
		cup.global_position = pin
		var b := new_ball(world, flat)
		b.pin = pin
		b.place(Vector3(i * 30.0 + cases[i][1], 0, 0))
		var sp: float = cases[i][0]
		b.launch(Vector3(0, 0, -sp), Vector3(-sp / Ball.RADIUS, 0, 0))
		var idx := i
		b.stopped.connect(func(r: String): cases[idx].append(r))
		balls.append(b)
	await wait_all(balls)
	await physics_frame
	for i in cases.size():
		var got: String = cases[i][4] if cases[i].size() > 4 else "none"
		check((got == "holed") == cases[i][2], "%s: %s (ball ends %.2f m past the hole)" % [cases[i][3], got,
				-balls[i].global_position.z - 2.0])
		balls[i].queue_free()
	world.queue_free()
	await physics_frame

	# ---- 4. the island
	print("\n4. The island")
	var course := Course.new()
	root.add_child(course)
	course.load_data()
	course.build_collision()
	await physics_frame
	await physics_frame
	var space := course.get_world_3d().direct_space_state
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var worst := 0.0
	var hits := 0
	for n in 400:
		var h: Dictionary = course.holes[rng.randi() % 18]
		var p: Array = h.path[rng.randi() % h.path.size()]
		var at := Vector3(p[0] + rng.randf_range(-25, 25), 0, p[2] + rng.randf_range(-25, 25))
		var q := PhysicsRayQueryParameters3D.create(at + Vector3(0, 300, 0), at - Vector3(0, 50, 0), Ball.LAYER_GROUND)
		var r := space.intersect_ray(q)
		if r:
			hits += 1
			worst = maxf(worst, absf(r.position.y - course.ground_height(at)))
	check(hits == 400 and worst < 0.004, "collider and height data agree at %d points (worst %.1f mm)" % [hits, worst * 1000.0])
	var good := 0
	for h in course.holes:
		var tee := Course.v3(h.tee)
		var pin := Course.v3(h.pin)
		if course.surface_at(tee) == Ball.TEE and course.surface_at(pin) == Ball.GREEN \
				and absf(course.ground_height(pin) - pin.y) < 0.01 and not course.is_wet(tee):
			good += 1
	check(good == 18, "%d of 18 holes have a tee on a tee and a pin on a green" % good)
	print("   course: par %d, %d m (%d yd)" % [int(course.info.par), int(course.info.length),
			int(course.info.length / YARD)])

	# drives from the 1st tee and a tee shot at the 9th, over the lagoon
	balls = []
	var results := []
	for spec in [[0, 0, 1.0], [8, 5, 1.0], [8, 5, 0.6]]:
		var h: Dictionary = course.holes[spec[0]]
		var tee := Course.v3(h.tee)
		var pin := Course.v3(h.pin)
		var aim := Vector3(h.tee_dir[0], 0, h.tee_dir[1]) if spec[0] == 0 else Vector3(pin.x - tee.x, 0, pin.z - tee.z).normalized()
		var b := new_ball(course, course)
		b.pin = pin
		b.place(tee, 0.03)
		var out := Clubs.swing(Clubs.list[spec[1]], aim, spec[2])
		b.launch(out.velocity, out.spin)
		var entry := [spec, tee, pin, b, "none"]
		b.stopped.connect(func(r: String): entry[4] = r)
		results.append(entry)
		balls.append(b)
	await wait_all(balls)
	await physics_frame
	for e in results:
		var b: Ball = e[3]
		var from: Vector3 = e[1]
		var pin_at: Vector3 = e[2]
		var d := Vector2(b.global_position.x - from.x, b.global_position.z - from.z).length()
		var to_pin := Vector2(b.global_position.x - pin_at.x, b.global_position.z - pin_at.z).length()
		print("   hole %d, %s at %d%%: %s after %.0f m, in %s, %.0f m from the pin" % [e[0][0] + 1,
				Clubs.list[e[0][1]].name, int(e[0][2] * 100), e[4], d, Ball.SURFACE_NAMES[b.surface], to_pin])
	check(results[0][4] == "rest", "a drive down the 1st stays on dry land")
	check(results[1][4] == "rest" and results[1][3].surface in [Ball.GREEN, Ball.FRINGE, Ball.ROUGH, Ball.BUNKER, Ball.FAIRWAY],
			"a full 6 iron at the 9th carries the lagoon")
	check(results[2][4] == "water", "a weak one finds the water")

	print("\n%s" % ("ALL CHECKS PASSED" if failures == 0 else "%d CHECK(S) FAILED" % failures))
	quit(1 if failures > 0 else 0)
