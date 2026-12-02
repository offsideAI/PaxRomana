class_name Ball
extends RigidBody3D
## The golf ball: a rigid body in the engine's physics (Jolt), with the forces a real ball feels added to it.
##
## The engine does the collisions: bounce, friction, spin gripping the turf, the ball dropping into the cup.
## This script adds what a physics engine does not know about a golf ball: drag and lift from the air
## (lift comes from backspin, and is what makes a drive carry), the drag of grass on a rolling ball, and the
## rules of where a ball may lie.

signal stopped(reason: String)       ## "rest", "holed", "water", "jungle"
signal landed(point: Vector3)        ## the first touch of the ground after a shot

const RADIUS := 0.02135
const MASS := 0.04593
const AREA := PI * RADIUS * RADIUS
const AIR := 1.20                    # kg/m3, warm air at sea level
const GRAVITY := 9.81
# drag and lift, fitted to TrackMan's PGA Tour carry distances (see tests/test_physics.gd)
const CD0 := 0.2599
const CD_SPIN := 0.2147
const CD_FAST := 0.1039              # drag falls away at driver speeds
const CL_MAX := 0.3679
const CL_RATE := 5.6403
const SPIN_LIFE := 25.0              # seconds for spin to fall to 1/e
const SPRING_ACROSS := 0.35          # how much of its slip across the turf a landing ball gives back

const CUP_RADIUS := 0.054
const CUP_DEPTH := 0.10
const LAYER_GROUND := 1
const LAYER_CUP := 2
const LAYER_PROPS := 4
const LAYER_BALL := 8

# surface types, as in course/surface.bin
enum { OCEAN, BEACH, ROUGH, FAIRWAY, GREEN, TEE, BUNKER, JUNGLE, ROCK, FRINGE, WATER, NATIVE }
## for each surface: bounce, friction, rolling drag as a fraction of the ball's weight, and how much of its
## forward speed a ball keeps when it lands hard (turf gives under it; sand swallows it)
const SURFACES := {
	OCEAN: [0.0, 1.0, 1.0, 0.0], BEACH: [0.06, 0.9, 0.85, 0.1], ROUGH: [0.22, 0.6, 0.30, 0.34],
	FAIRWAY: [0.36, 0.45, 0.16, 0.64], GREEN: [0.32, 0.40, 0.056, 0.36], TEE: [0.36, 0.45, 0.14, 0.5],
	BUNKER: [0.05, 0.9, 0.9, 0.08], JUNGLE: [0.1, 0.8, 0.8, 0.2], ROCK: [0.6, 0.3, 0.1, 0.85],
	FRINGE: [0.32, 0.42, 0.085, 0.45], WATER: [0.0, 1.0, 1.0, 0.0], NATIVE: [0.12, 0.7, 0.55, 0.25],
}
const SURFACE_NAMES := ["the sea", "the beach", "the rough", "the fairway", "the green", "the tee", "a bunker",
	"the jungle", "the rocks", "the fringe", "the water", "the long grass"]

var course                            ## anything with surface_at(), water_level() and ground_height()
var pin := Vector3(0, -1000, 0)       ## the middle of the cup, at ground level
var wind := Vector3.ZERO
var in_play := false
var surface := FAIRWAY
var on_ground := false
var apex := 0.0
var carry_point := Vector3.ZERO
var has_landed := false
var flight_time := 0.0
var _still := 0.0
var _was_touching := false
var _air_velocity := Vector3.ZERO
var _air_spin := Vector3.ZERO
var _jungle := 0.0
var _result := ""
var _material := PhysicsMaterial.new()


func _init() -> void:
	mass = MASS
	var shape := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = RADIUS
	shape.shape = sphere
	add_child(shape)
	continuous_cd = true
	contact_monitor = true
	max_contacts_reported = 4
	can_sleep = false
	linear_damp_mode = RigidBody3D.DAMP_MODE_REPLACE
	angular_damp_mode = RigidBody3D.DAMP_MODE_REPLACE
	linear_damp = 0.0
	angular_damp = 0.0
	collision_layer = LAYER_BALL
	collision_mask = LAYER_GROUND | LAYER_PROPS
	physics_material_override = _material
	freeze_mode = RigidBody3D.FREEZE_MODE_STATIC
	freeze = true


## Puts the ball at rest at `at` (the point on the ground under it), `lift` metres up (a tee peg).
func place(at: Vector3, lift := 0.0) -> void:
	freeze = true
	in_play = false
	linear_velocity = Vector3.ZERO
	angular_velocity = Vector3.ZERO
	global_position = at + Vector3(0, RADIUS + lift, 0)
	reset_physics_interpolation()


func launch(velocity: Vector3, spin: Vector3) -> void:
	freeze = false
	sleeping = false
	linear_velocity = velocity
	angular_velocity = spin
	in_play = true
	has_landed = false
	apex = global_position.y
	carry_point = global_position
	flight_time = 0.0
	_still = 0.0
	_jungle = 0.0
	_result = ""
	_was_touching = false
	_air_velocity = velocity
	_air_spin = spin


## Drag and lift on a ball moving at `v` through the air with spin `w`, in newtons.
static func air_force(v: Vector3, w: Vector3) -> Vector3:
	var speed := v.length()
	if speed < 0.05:
		return Vector3.ZERO
	var s := w.length() * RADIUS / speed
	var t := clampf((speed - 45.0) / 30.0, 0.0, 1.0)
	var cd := CD0 + CD_SPIN * s - CD_FAST * t * t * (3.0 - 2.0 * t)
	var cl := CL_MAX * (1.0 - exp(-CL_RATE * s))
	var q := 0.5 * AIR * AREA * speed
	var force := -v * (q * cd)
	var axis := w.cross(v)
	if axis.length_squared() > 1e-12:
		force += axis.normalized() * (q * cl * speed)
	return force


func _integrate_forces(state: PhysicsDirectBodyState3D) -> void:
	if not in_play:
		return
	var dt := state.step
	var pos := state.transform.origin
	var v := state.linear_velocity
	var w := state.angular_velocity
	flight_time += dt
	apex = maxf(apex, pos.y)

	# the cup: inside its rim the ball stops feeling the turf and meets the cup's own walls instead
	var from_pin := Vector2(pos.x - pin.x, pos.z - pin.z).length()
	var in_cup := from_pin < CUP_RADIUS and pos.y < pin.y + RADIUS + 0.03 and pos.y > pin.y - 0.5
	collision_mask = (LAYER_CUP | LAYER_PROPS) if in_cup else (LAYER_GROUND | LAYER_PROPS)
	if in_cup and pos.y < pin.y - 0.035 and v.length() < 1.5:
		_finish(state, "holed")
		return

	surface = course.surface_at(pos)
	var props: Array = SURFACES[surface]
	var touching := state.get_contact_count() > 0
	on_ground = touching

	if pos.y - RADIUS < course.water_level(pos) - 0.03:
		_finish(state, "water")
		return
	if surface == JUNGLE and not in_cup:
		# under the canopy: the ball is lost once it has been in there a moment
		if pos.y - course.ground_height(pos) < 7.0:
			_jungle += dt
			if _jungle > 0.25:
				_finish(state, "jungle")
				return
	else:
		_jungle = 0.0

	if touching and not has_landed and flight_time > 0.08:
		has_landed = true
		carry_point = pos
		landed.emit(pos)

	# a hard landing bounces less than a soft one: the turf gives
	var down := maxf(-v.y, 0.0)
	_material.bounce = props[0] * clampf(1.0 - 0.022 * down, 0.3, 1.0)
	_material.friction = props[1]

	state.apply_central_force(air_force(v - wind, w))
	var decay := exp(-dt / SPIN_LIFE)
	if touching:
		var normal := state.get_contact_local_normal(0)
		if not _was_touching:
			var hit := maxf(-_air_velocity.dot(normal), 0.0)
			if hit > 1.0:
				# The moment of landing. The engine has settled the bounce; how the ball's spin bites is
				# worked out here, because a real ball is springy across the contact as well as into it
				# (that is what makes a wedge shot check), and because turf gives under a hard landing.
				var arm := -normal * RADIUS
				var v_in := _air_velocity - normal * _air_velocity.dot(normal)
				var slip := v_in + _air_spin.cross(arm)
				slip -= normal * slip.dot(normal)
				var push := -slip * ((2.0 / 7.0) * (1.0 + SPRING_ACROSS))
				var most: float = props[1] * 1.5 * (1.0 + props[0]) * hit
				if push.length() > most:
					push = push.normalized() * most
				var keep := lerpf(1.0, props[3], clampf((hit - 2.0) / 6.0, 0.0, 1.0))
				var out := (v_in + push) * keep
				v = normal * v.dot(normal) + out
				w = normal.cross(out) / RADIUS          # the turf has hold of it: it leaves rolling
				state.linear_velocity = v
		var along := v - normal * v.dot(normal)
		var speed := along.length()
		var drag: float = props[2] * GRAVITY
		if speed > 0.02 and absf(v.dot(normal)) < 1.2:
			# grass holding a rolling ball back, applied to its motion and its spin alike so it keeps rolling
			var dv := minf(drag * dt, speed)
			state.linear_velocity = v - along / speed * dv
			var roll_axis := normal.cross(along / speed)
			state.angular_velocity = w * decay - roll_axis * (dv / RADIUS)
		else:
			state.angular_velocity = w * decay
		# at rest? slow enough, and the slope cannot overcome the grass
		var slope_pull := GRAVITY * sqrt(maxf(1.0 - normal.y * normal.y, 0.0))
		if speed < 0.07 and absf(v.y) < 0.15 and slope_pull < drag * 1.15:
			_still += dt
			if _still > 0.3:
				_finish(state, "rest")
				return
		else:
			_still = 0.0
	else:
		state.angular_velocity = w * decay
		_still = 0.0
		_air_velocity = v
		_air_spin = w
	_was_touching = touching
	if flight_time > 45.0:
		_finish(state, "rest")


func _finish(state: PhysicsDirectBodyState3D, reason: String) -> void:
	state.linear_velocity = Vector3.ZERO
	state.angular_velocity = Vector3.ZERO
	in_play = false
	_result = reason
	_stop.call_deferred()


func _stop() -> void:
	freeze = true
	stopped.emit(_result)
