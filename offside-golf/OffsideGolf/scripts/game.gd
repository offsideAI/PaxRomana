class_name Game
extends Node3D
## A round of golf: the player, the club in their hand, the rules, the score.
##
## In a headset the club is the controller: hold the trigger and swing, and the club head's speed, path and
## face at the moment it meets the ball decide the shot (Clubs.impact). In easy mode, and without a headset,
## a shot is an aim, a club and a power, turned into the same kind of impact (Clubs.swing).

enum State { MENU, ADDRESS, FLIGHT, RESULT, HOLE_DONE, ROUND_DONE }
enum Mode { REAL, EASY }

const YARD := 0.9144
const SCORE_NAMES := {-3: "Albatross!", -2: "Eagle!", -1: "Birdie!", 0: "Par.", 1: "Bogey.", 2: "Double bogey.",
	3: "Triple bogey."}
## what the lie takes off the shot: ball speed, spin
const LIE_EFFECT := {Ball.ROUGH: [0.93, 0.75], Ball.NATIVE: [0.82, 0.6], Ball.BUNKER: [0.85, 0.8],
	Ball.BEACH: [0.85, 0.8], Ball.ROCK: [0.8, 0.7], Ball.JUNGLE: [0.7, 0.6]}
const MAX_STROKES := 10

var course: Course
var vr := false
var state := State.MENU
var mode := Mode.REAL
var right_handed := true
var yards := false
var assist := true
var start_hole := 1

var hole_i := 0
var hole: Dictionary = {}
var strokes := 0
var scores: Array[int] = []
var club_i := 0
var aim := Vector3.FORWARD          # level, unit length
var lie := Vector3.ZERO             # the point on the ground under the ball
var last_lie := Vector3.ZERO
var on_tee := true
var power := 0.0
var message := ""
var last_shot := ""

var origin: XROrigin3D
var camera: Camera3D
var hands: Array[XRController3D] = []
var ball: Ball
var hud: Hud
var sfx: Sfx

var _ball_look: MeshInstance3D
var _club: Node3D
var _face: Node3D
var _face_normal := Vector3.LEFT    # in the hand's own axes
var _aim_line: MeshInstance3D
var _post: MeshInstance3D
var _tracer: MeshInstance3D
var _trail: PackedVector3Array = []
var _head_track: Array[Vector3] = []
var _charging := false
var _rising := true
var _timer := 0.0
var _menu_at := 0
var _prev := {}
var _hud_clock := 0.0
var _peg: MeshInstance3D
var _room_turn := 0.0
var _track_time: Array[float] = []
var _clock := 0.0


func setup(the_course: Course, in_vr: bool) -> void:
	course = the_course
	vr = in_vr
	if not vr:
		mode = Mode.EASY
	origin = XROrigin3D.new()
	add_child(origin)
	if vr:
		camera = XRCamera3D.new()
		for tracker in [&"left_hand", &"right_hand"]:
			var c := XRController3D.new()
			c.tracker = tracker
			c.pose = &"aim"
			origin.add_child(c)
			hands.append(c)
	else:
		camera = Camera3D.new()
		camera.position = Vector3(0, 1.7, 0)
		camera.fov = 62.0
	camera.near = 0.06
	camera.far = 12000.0
	origin.add_child(camera)
	camera.current = true

	ball = Ball.new()
	ball.course = course
	add_child(ball)
	_ball_look = MeshInstance3D.new()
	var sphere := SphereMesh.new()
	sphere.radius = Ball.RADIUS
	sphere.height = Ball.RADIUS * 2.0
	sphere.radial_segments = 16
	sphere.rings = 8
	_ball_look.mesh = sphere
	var white := StandardMaterial3D.new()
	white.albedo_color = Color(0.97, 0.97, 0.95)
	white.roughness = 0.35
	_ball_look.material_override = white
	ball.add_child(_ball_look)
	ball.stopped.connect(_on_stopped)
	ball.landed.connect(func(_p: Vector3) -> void: sfx.play("bounce", -6.0))

	_peg = MeshInstance3D.new()
	var peg := CylinderMesh.new()
	peg.top_radius = 0.006
	peg.bottom_radius = 0.002
	peg.height = 0.05
	_peg.mesh = peg
	_peg.material_override = _plain(Color(0.92, 0.75, 0.3))
	add_child(_peg)
	_aim_line = MeshInstance3D.new()
	var strip := BoxMesh.new()
	strip.size = Vector3(0.012, 0.002, 3.0)
	_aim_line.mesh = strip
	_aim_line.material_override = _plain(Color(1, 1, 1, 0.75))
	add_child(_aim_line)
	_post = MeshInstance3D.new()
	var pole := CylinderMesh.new()
	pole.top_radius = 0.05
	pole.bottom_radius = 0.05
	pole.height = 1.0
	_post.mesh = pole
	_post.material_override = _plain(Color(1.0, 0.85, 0.2, 0.8))
	add_child(_post)
	_tracer = MeshInstance3D.new()
	_tracer.mesh = ImmediateMesh.new()
	_tracer.material_override = _plain(Color(1, 1, 1, 0.7))
	add_child(_tracer)

	hud = Hud.new()
	add_child(hud)
	hud.setup(vr)
	sfx = Sfx.new()
	add_child(sfx)
	sfx.waterfall_at(self, Course.v3(course.info.waterfall.foot))
	scores.resize(18)
	_enter_menu()


func _plain(colour: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = colour
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	if colour.a < 1.0:
		m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	return m


# ---------------------------------------------------------------- the round

func _enter_menu() -> void:
	state = State.MENU
	_post.visible = false
	_aim_line.visible = false
	_peg.visible = false
	course.show_flag(0)
	# stand on the clubhouse deck, looking up the island at the mountain
	var deck := Course.v3(course.info.clubhouse) + Vector3(0, 0.35, 0)
	ball.place(deck + Vector3(0, -3.0, 0))
	_stand_at(deck, Vector3(-0.35, 0, -1).normalized())
	hud.stand(deck + Vector3(0, 0, 0), deck.y, Vector3(-0.35, 0, -1), 2.4)
	_refresh_hud()


func start_round(first_hole := 1) -> void:
	for k in 18:
		scores[k] = 0
	begin_hole(first_hole - 1)


func begin_hole(index: int) -> void:
	hole_i = index
	hole = course.holes[index]
	strokes = 0
	on_tee = true
	last_shot = ""
	lie = course.on_ground(Course.v3(hole.tee))
	last_lie = lie
	ball.pin = Course.v3(hole.pin)
	course.show_flag(index + 1)
	_take_stance()


## Sets the ball on its lie, picks a club and a line, and stands the player to it.
func _take_stance() -> void:
	var pin := Course.v3(hole.pin)
	var to_pin := Vector2(pin.x - lie.x, pin.z - lie.z).length()
	var here := course.surface_at(lie)
	var putting := here == Ball.GREEN or (here == Ball.FRINGE and to_pin < 12.0)
	club_i = Clubs.suggest(to_pin, putting, on_tee, int(hole.par))
	if not putting and not on_tee:
		if here == Ball.BUNKER or here == Ball.BEACH:
			club_i = maxi(club_i, 6)
		elif here == Ball.ROUGH or here == Ball.NATIVE:
			club_i = maxi(club_i, 3)
	var lift := 0.0
	if on_tee:
		lift = 0.038 if club_i == 0 else 0.012
	ball.place(lie, lift)
	_peg.visible = on_tee
	_peg.global_position = lie + Vector3(0, lift - 0.025, 0)
	aim = _line_to_play()
	power = 0.0
	_charging = false
	_head_track.clear()
	_track_time.clear()
	state = State.ADDRESS
	_build_club()
	_place_player(true)
	_refresh_hud()


## Where a caddie would point: at the pin if this club can reach it, otherwise down the hole.
func _line_to_play() -> Vector3:
	var pin := Course.v3(hole.pin)
	var to_pin := Vector3(pin.x - lie.x, 0, pin.z - lie.z)
	var club: Clubs.Club = Clubs.list[club_i]
	if club.is_putter or to_pin.length() <= club.carry * 1.1:
		return to_pin.normalized()
	var path: Array = hole.path
	var nearest := 0
	var best := 1e9
	for k in path.size():
		var d := Vector2(path[k][0] - lie.x, path[k][2] - lie.z).length()
		if d < best:
			best = d
			nearest = k
	for k in range(nearest + 1, path.size()):
		var p := Vector3(path[k][0] - lie.x, 0, path[k][2] - lie.z)
		if p.length() >= club.carry * 0.98:
			return p.normalized()
	return to_pin.normalized()


func set_club(index: int) -> void:
	index = clampi(index, 0, Clubs.PUTTER)
	if index == club_i:
		return
	club_i = index
	sfx.play("click", -8.0)
	if on_tee:
		var lift := 0.038 if club_i == 0 else 0.012
		ball.place(lie, lift)
		_peg.global_position = lie + Vector3(0, lift - 0.025, 0)
	_build_club()
	_place_player()
	_refresh_hud()


## Turns a finished impact into a shot.
func shoot(out: Dictionary) -> void:
	if state != State.ADDRESS or out.is_empty():
		return
	var club: Clubs.Club = Clubs.list[club_i]
	var velocity: Vector3 = out.velocity
	var spin: Vector3 = out.spin
	var here := course.surface_at(lie)
	if not on_tee and LIE_EFFECT.has(here) and not club.is_putter:
		velocity *= LIE_EFFECT[here][0]
		spin *= LIE_EFFECT[here][1]
	strokes += 1
	last_lie = lie
	_peg.visible = false
	_aim_line.visible = false
	_post.visible = false
	_trail.clear()
	ball.launch(velocity, spin)
	state = State.FLIGHT
	sfx.play("putt" if club.is_putter else ("drive" if club_i < 4 else "iron"))
	_refresh_hud()


## A shot by numbers: `amount` of a full swing (1 is the tour-average swing) along the aim line.
func easy_shot(amount: float) -> void:
	var club: Clubs.Club = Clubs.list[club_i]
	var p := amount
	if club.is_putter:
		p = 2.1 * amount * amount          # the putter's meter is finer at the short end
	shoot(Clubs.swing(club, aim, maxf(p, 0.01), randf_range(-0.6, 0.6), randf_range(-0.6, 0.6)))


func _on_stopped(reason: String) -> void:
	var at := ball.global_position
	var pin := Course.v3(hole.pin)
	var flown := Vector2(ball.carry_point.x - last_lie.x, ball.carry_point.z - last_lie.z).length()
	var total := Vector2(at.x - last_lie.x, at.z - last_lie.z).length()
	on_tee = false
	if reason == "holed":
		scores[hole_i] = strokes
		var diff := strokes - int(hole.par)
		message = "In the hole in %d.  %s" % [strokes, "Hole in one!" if strokes == 1 else SCORE_NAMES.get(diff, "%+d." % diff)]
		sfx.play("cup")
		if diff <= 0:
			sfx.play("cheer", -4.0)
		state = State.HOLE_DONE
		_refresh_hud()
		return
	if reason == "water" or reason == "jungle":
		strokes += 1
		if reason == "water":
			sfx.play("splash")
		lie = course.drop_point(at, last_lie)
		message = "%s  One penalty stroke; your ball is dropped where it went in." % (
				"In the water." if reason == "water" else "Lost in the jungle.")
	else:
		lie = course.on_ground(at)
		var left := Vector2(pin.x - at.x, pin.z - at.z).length()
		var where: String = Ball.SURFACE_NAMES[course.surface_at(at)]
		if Clubs.list[club_i].is_putter:
			message = "%s to go." % fmt(left)
		else:
			message = "Carried %s, %s in all.  In %s, %s from the pin." % [fmt(flown), fmt(total), where, fmt(left)]
	last_shot = message
	if strokes >= MAX_STROKES:
		scores[hole_i] = MAX_STROKES
		message += "\nThat is ten: pick up and move on."
		state = State.HOLE_DONE
	else:
		state = State.RESULT
		_timer = 0.0
	_refresh_hud()


func next_after_result() -> void:
	if state == State.RESULT:
		_take_stance()


func next_hole() -> void:
	if state != State.HOLE_DONE:
		return
	if hole_i >= 17:
		state = State.ROUND_DONE
		_refresh_hud()
		return
	begin_hole(hole_i + 1)


# ---------------------------------------------------------------- the player and the club

## Puts the player's head over `where`, facing `facing`.
## In a headset `fresh` also turns the world to suit the way the player happens to be facing in their room,
## so they never have to turn round to find the ball.
func _stand_at(where: Vector3, facing: Vector3, fresh := true) -> void:
	if not vr:
		origin.global_transform = Transform3D(Basis.looking_at(facing, Vector3.UP), where)
		return
	if fresh:
		var look := -camera.basis.z
		_room_turn = atan2(-look.x, -look.z) if Vector2(look.x, look.z).length() > 0.2 else 0.0
	var basis := Basis(Vector3.UP, atan2(-facing.x, -facing.z) - _room_turn)
	var head := camera.position
	origin.global_transform = Transform3D(basis, where - basis * Vector3(head.x, 0, head.z))


func _place_player(fresh := false) -> void:
	var club: Clubs.Club = Clubs.list[club_i]
	var pin := Course.v3(hole.pin)
	var reach := minf(club.carry if not club.is_putter else 1e6, Vector2(pin.x - lie.x, pin.z - lie.z).length())
	_aim_line.visible = true
	_aim_line.global_transform = Transform3D(Basis.looking_at(aim, Vector3.UP), lie + aim * 1.7 + Vector3(0, 0.012, 0))
	var target := course.on_ground(lie + aim * reach)
	_post.visible = reach > 12.0
	_post.global_position = target + Vector3(0, 3.0, 0)
	_post.scale = Vector3(maxf(1.0, reach / 60.0), 6.0, maxf(1.0, reach / 60.0))
	if vr:
		# a right-hander stands with the target on their left
		var facing := aim.rotated(Vector3.UP, -PI / 2.0 if right_handed else PI / 2.0)
		var away := club.length * cos(club.lie) + 0.28
		# the floor of the room is put at the height of the ball's lie, so the club always reaches it
		var feet := lie - facing * away
		_stand_at(feet, facing, fresh)
		hud.stand(feet, feet.y, aim * 0.8 + facing * 0.6, 2.3)
	else:
		var eye := lie - aim * 3.6
		eye.y = maxf(course.ground_height(eye), lie.y) + 1.9
		origin.global_position = eye - Vector3(0, 1.7, 0)
		camera.look_at(lie + aim * 30.0 + Vector3(0, 1.0, 0), Vector3.UP)
	hud.mark(lie, pin)


## Builds the club in the player's hand: a shaft out along the controller's pointing direction, and a head.
func _build_club() -> void:
	if _club:
		_club.queue_free()
		_club = null
	if not vr:
		return
	var club: Clubs.Club = Clubs.list[club_i]
	var hand := 1.0 if right_handed else -1.0
	_club = Node3D.new()
	hands[1 if right_handed else 0].add_child(_club)
	var shaft := MeshInstance3D.new()
	var cyl := CylinderMesh.new()
	cyl.top_radius = 0.006
	cyl.bottom_radius = 0.0045
	cyl.height = club.length
	cyl.radial_segments = 8
	shaft.mesh = cyl
	shaft.material_override = _metal(Color(0.75, 0.77, 0.8))
	shaft.rotation.x = PI / 2.0
	shaft.position = Vector3(0, 0, -club.length * 0.5)
	_club.add_child(shaft)
	# the head's own axes, in the hand's: towards the target, up when the club is soled, and out to the toe
	var to_target := Vector3(-hand, 0, 0)
	var up := Vector3(0, cos(club.lie), sin(club.lie))
	var toe := Vector3(0, sin(club.lie), -cos(club.lie))
	var size := Vector3(0.022, 0.046, 0.078)
	var colour := Color(0.7, 0.72, 0.75)
	if club_i == 0:
		size = Vector3(0.105, 0.058, 0.115)
		colour = Color(0.08, 0.09, 0.11)
	elif club_i < 4:
		size = Vector3(0.08, 0.042, 0.095)
		colour = Color(0.1, 0.11, 0.14)
	elif club.is_putter:
		size = Vector3(0.028, 0.026, 0.105)
		colour = Color(0.55, 0.57, 0.6)
	var head := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = size
	head.mesh = box
	head.material_override = _metal(colour)
	var end := Vector3(0, 0, -club.length)
	head.transform = Transform3D(Basis(to_target, up, toe), end + toe * (size.z * 0.5 - 0.012) + up * size.y * 0.5
			- to_target * (size.x * 0.5 - 0.011))
	_club.add_child(head)
	_face = Node3D.new()
	_face.position = end + toe * (size.z * 0.5 - 0.012) + up * minf(size.y * 0.5, Ball.RADIUS + 0.004)
	_club.add_child(_face)
	_face_normal = to_target * cos(club.loft) + up * sin(club.loft)


func _metal(colour: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = colour
	m.metallic = 0.6
	m.roughness = 0.35
	return m


## Has the club head passed through the ball since the last frame? If so, play the shot.
## Called once a rendered frame, because that is how often the headset reports where the controller is.
func _watch_swing(delta: float, armed: bool) -> void:
	if _face == null:
		return
	_clock += delta
	var hand := hands[1 if right_handed else 0]
	var p := _face.global_position
	_head_track.append(p)
	_track_time.append(_clock)
	if _head_track.size() > 3:
		_head_track.pop_front()
		_track_time.pop_front()
	if _head_track.size() < 2 or not armed:
		return
	var a := _head_track[_head_track.size() - 2]
	var centre := ball.global_position
	var seg := p - a
	var t := clampf((centre - a).dot(seg) / maxf(seg.length_squared(), 1e-9), 0.0, 1.0)
	if (a + seg * t).distance_to(centre) > Ball.RADIUS + 0.05:
		return
	# The head's velocity: from the headset's own measure of how the controller is moving and turning if
	# it gives one (it is sharper than differencing positions, which lags round the arc of a swing).
	var velocity := seg / maxf(_track_time[_track_time.size() - 1] - _track_time[_track_time.size() - 2], 0.001)
	var pose := hand.get_pose()
	if pose and pose.has_tracking_data and pose.linear_velocity.length() > 0.01:
		var room := origin.global_transform.basis
		velocity = room * pose.linear_velocity + (room * pose.angular_velocity).cross(p - hand.global_position)
	var speed := velocity.length()
	if speed < 0.12:
		return
	var club: Clubs.Club = Clubs.list[club_i]
	var hand_basis := hand.global_transform.basis.orthonormalized()
	var normal := hand_basis * _face_normal
	if assist:
		# The player's swing sets the speed, the direction of the path and how steeply the club comes down.
		# The face follows the path most of the way, and keeps the club's own loft: a controller cannot be
		# soled behind the ball, so its exact twist is a poor guide to where a real face would point.
		var level := Vector3(velocity.x, 0, velocity.z)
		if level.length() < 0.05:
			return
		var path := level.normalized()
		var face := Vector3(normal.x, 0, normal.z)
		face = path if face.length() < 0.2 or face.normalized().dot(path) < 0.3 else face.normalized()
		var steep := clampf(atan2(velocity.y, level.length()), deg_to_rad(-9.0), deg_to_rad(6.0))
		velocity = (path * cos(steep) + Vector3.UP * sin(steep)) * speed
		var points := (path * 0.7 + face * 0.3).normalized()
		normal = points * cos(club.loft) + Vector3.UP * sin(club.loft)
	var out := Clubs.impact(club, velocity, normal)
	if out.is_empty():
		return
	hand.trigger_haptic_pulse(&"haptic", 0.0, clampf(speed / 35.0, 0.25, 1.0), 0.09, 0.0)
	last_shot = "Club head %d mph" % int(speed / Clubs.MPH)
	shoot(out)


# ---------------------------------------------------------------- every tick

func _read_input() -> Dictionary:
	var now := {"turn": 0.0, "up": false, "down": false, "left": false, "right": false, "ok": false,
			"menu": false, "recentre": false, "trigger": 0.0}
	if vr:
		var club_hand := hands[1 if right_handed else 0]
		var other := hands[0 if right_handed else 1]
		var stick: Vector2 = club_hand.get_vector2(&"primary")
		var stick2: Vector2 = other.get_vector2(&"primary")
		if absf(stick2.x) > absf(stick.x):
			stick.x = stick2.x
		if absf(stick2.y) > absf(stick.y):
			stick.y = stick2.y
		now.turn = stick.x if absf(stick.x) > 0.25 else 0.0
		now.up = stick.y > 0.7
		now.down = stick.y < -0.7
		now.left = stick.x < -0.7
		now.right = stick.x > 0.7
		now.ok = club_hand.is_button_pressed(&"ax_button") or other.is_button_pressed(&"ax_button")
		now.recentre = club_hand.is_button_pressed(&"by_button") or other.is_button_pressed(&"by_button")
		now.menu = other.is_button_pressed(&"menu_button")
		now.trigger = club_hand.get_float(&"trigger")
	else:
		now.turn = float(Input.is_key_pressed(KEY_RIGHT)) - float(Input.is_key_pressed(KEY_LEFT))
		now.up = Input.is_key_pressed(KEY_UP)
		now.down = Input.is_key_pressed(KEY_DOWN)
		now.left = Input.is_key_pressed(KEY_LEFT)
		now.right = Input.is_key_pressed(KEY_RIGHT)
		now.ok = Input.is_key_pressed(KEY_ENTER)
		now.recentre = Input.is_key_pressed(KEY_R)
		now.menu = Input.is_key_pressed(KEY_ESCAPE)
		now.trigger = 1.0 if Input.is_key_pressed(KEY_SPACE) else 0.0
	var pressed := {}
	for key in ["up", "down", "left", "right", "ok", "menu", "recentre"]:
		pressed[key] = now[key] and not _prev.get(key, false)
	_prev = now
	pressed.turn = now.turn
	pressed.trigger = now.trigger
	return pressed


func _physics_process(delta: float) -> void:
	if course == null:
		return
	var inp := _read_input()
	match state:
		State.MENU:
			_menu_input(inp)
		State.ADDRESS:
			if inp.menu:
				_enter_menu()
				return
			if absf(inp.turn) > 0.0:
				aim = aim.rotated(Vector3.UP, -inp.turn * absf(inp.turn) * 0.6 * delta)
				_place_player()
			if inp.up:
				set_club(club_i - 1)
			elif inp.down:
				set_club(club_i + 1)
			if inp.recentre:
				aim = _line_to_play()
				_place_player(true)
			if mode == Mode.EASY:
				if inp.trigger > 0.5:
					if not _charging:
						_charging = true
						_rising = true
						power = 0.0
					power += (delta / 1.5) * (1.0 if _rising else -1.0)
					if power >= 1.1:
						_rising = false
					elif power <= 0.0:
						_rising = true
				elif _charging:
					_charging = false
					easy_shot(power)
		State.FLIGHT:
			if _trail.is_empty() or _trail[_trail.size() - 1].distance_to(ball.global_position) > 0.5:
				_trail.append(ball.global_position)
		State.RESULT:
			_timer += delta
			if _timer > 2.6 or inp.ok:
				next_after_result()
		State.HOLE_DONE:
			if inp.ok:
				next_hole()
		State.ROUND_DONE:
			if inp.ok:
				_enter_menu()
	_hud_clock += delta
	if _hud_clock > 0.15:
		_hud_clock = 0.0
		_refresh_hud()


func _process(delta: float) -> void:
	if ball == null or camera == null:
		return
	if vr and state == State.ADDRESS and mode == Mode.REAL:
		_watch_swing(delta, hands[1 if right_handed else 0].get_float(&"trigger") > 0.4)
	# a real ball is a speck at any distance: draw it bigger the further off it is, so it can be followed
	var far := camera.global_position.distance_to(ball.global_position)
	_ball_look.scale = Vector3.ONE * maxf(1.0, far / 14.0)
	if state == State.FLIGHT and not vr:
		camera.look_at(ball.global_position, Vector3.UP)
	var mesh: ImmediateMesh = _tracer.mesh
	mesh.clear_surfaces()
	if _trail.size() >= 2 and (state == State.FLIGHT or state == State.RESULT):
		mesh.surface_begin(Mesh.PRIMITIVE_TRIANGLE_STRIP)
		for p in _trail:
			var w := 0.02 + camera.global_position.distance_to(p) * 0.0016
			mesh.surface_add_vertex(p + Vector3(0, w, 0))
			mesh.surface_add_vertex(p - Vector3(0, w, 0))
		mesh.surface_end()


# ---------------------------------------------------------------- menu, words and numbers

func _menu_lines() -> PackedStringArray:
	var items := PackedStringArray()
	items.append("Play 18 holes" if start_hole == 1 else "Play from hole %d" % start_hole)
	items.append("Swing:  %s" % ("real (swing the controller)" if mode == Mode.REAL else "easy (aim, hold for power, let go)"))
	items.append("Hand:  %s" % ("right" if right_handed else "left"))
	items.append("Distances in:  %s" % ("yards" if yards else "metres"))
	items.append("Start at hole:  %d" % start_hole)
	items.append("Help squaring the club face:  %s" % ("on" if assist else "off"))
	return items


func _menu_input(inp: Dictionary) -> void:
	var count := 6
	if inp.up:
		_menu_at = (_menu_at + count - 1) % count
		sfx.play("click", -8.0)
	elif inp.down:
		_menu_at = (_menu_at + 1) % count
		sfx.play("click", -8.0)
	var step := int(inp.right) - int(inp.left)
	if inp.ok and _menu_at == 0:
		sfx.play("click")
		start_round(start_hole)
		return
	if inp.ok and step == 0:
		step = 1
	if step != 0:
		sfx.play("click", -8.0)
		match _menu_at:
			1:
				if vr:
					mode = Mode.EASY if mode == Mode.REAL else Mode.REAL
			2:
				right_handed = not right_handed
			3:
				yards = not yards
			4:
				start_hole = wrapi(start_hole + step, 1, 19)
			5:
				assist = not assist


func fmt(metres: float) -> String:
	if yards:
		if metres < 18.0:
			return "%d ft" % roundi(metres / 0.3048)
		return "%d yd" % roundi(metres / YARD)
	if metres < 20.0:
		return "%.1f m" % metres
	return "%d m" % roundi(metres)


func _running_score() -> String:
	var shots := 0
	var par := 0
	var played := 0
	for k in 18:
		if scores[k] > 0:
			shots += scores[k]
			par += int(course.holes[k].par)
			played += 1
	if played == 0:
		return ""
	var diff := shots - par
	return "%s after %d" % ["Level par" if diff == 0 else "%+d" % diff, played]


func card() -> PackedStringArray:
	var lines := PackedStringArray()
	for half in 2:
		var pars := ""
		var mine := ""
		var par_sum := 0
		var my_sum := 0
		for k in range(half * 9, half * 9 + 9):
			pars += "%2d " % int(course.holes[k].par)
			mine += (" – " if scores[k] == 0 else "%2d " % scores[k])
			par_sum += int(course.holes[k].par)
			my_sum += scores[k]
		lines.append("%s   par  %s= %d" % ["Out" if half == 0 else "In ", pars, par_sum])
		lines.append("       you  %s= %d" % [mine, my_sum])
	var total := _running_score()
	if total != "":
		lines.append("Round:  %s" % total)
	return lines


func _refresh_hud() -> void:
	var lines := PackedStringArray()
	match state:
		State.MENU:
			lines.append("OFFSIDE GOLF   ·   Offside Island, par %d, %s" % [int(course.info.par), fmt(course.info.length)])
			lines.append("")
			var items := _menu_lines()
			for k in items.size():
				lines.append(("›  " if k == _menu_at else "    ") + items[k])
			lines.append("")
			lines.append("Stick up/down to choose, left/right to change, A to play." if vr
					else "Up/Down to choose, Left/Right to change, Enter to play.")
		State.ROUND_DONE:
			lines.append("ROUND COMPLETE")
			lines.append_array(card())
			lines.append("Press A for the menu." if vr else "Press Enter for the menu.")
		_:
			var pin := Course.v3(hole.pin)
			var club: Clubs.Club = Clubs.list[club_i]
			lines.append("HOLE %d   %s   ·   Par %d   ·   %s" % [int(hole.n), hole.name, int(hole.par), fmt(hole.length)])
			if state == State.HOLE_DONE:
				lines.append(message)
				lines.append_array(card())
				lines.append("Press A for the next hole." if vr else "Press Enter for the next hole.")
			elif state == State.FLIGHT:
				lines.append("Shot %d   ·   %s" % [strokes, club.name])
				lines.append(last_shot)
			elif state == State.RESULT:
				lines.append("Shot %d   ·   %s" % [strokes, club.name])
				lines.append(message)
			else:
				var left := Vector2(pin.x - lie.x, pin.z - lie.z).length()
				var rise := pin.y - lie.y
				lines.append("Shot %d   ·   %s to the pin%s   ·   on %s" % [strokes + 1, fmt(left),
						"" if absf(rise) < 1.5 else (", %s %s" % [fmt(absf(rise)), "up" if rise > 0 else "down"]),
						"the tee" if on_tee else Ball.SURFACE_NAMES[course.surface_at(lie)]])
				lines.append(club.name if club.is_putter else "%s   ·   carries about %s" % [club.name, fmt(club.carry)])
				if mode == Mode.EASY:
					var bar := ""
					for k in 22:
						bar += "█" if k < int(power * 20.0) else ("|" if k == 20 else "·")
					lines.append("Power  %s  %d%%" % [bar, int(power * 100.0)])
					lines.append("Stick: aim and club.  Hold the trigger for power, let go to hit." if vr
							else "Left/Right aim   Up/Down club   hold Space for power, let go to hit   R re-aim")
				else:
					lines.append("Hold the trigger and swing through the ball.")
					lines.append("Stick left/right: aim.  Up/down: club.  B: aim me again.")
				if last_shot != "":
					lines.append("Last shot:  " + last_shot)
			var total := _running_score()
			if total != "" and state != State.HOLE_DONE:
				lines.append("Round:  " + total)
	hud.show_text(lines)
