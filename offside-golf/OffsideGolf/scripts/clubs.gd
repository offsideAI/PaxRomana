class_name Clubs
## The bag, and what happens when a club face meets the ball.
##
## Impact is worked out as a collision between two bodies: along the face's normal the ball leaves by
## restitution, and across the face friction drags it, which is where spin comes from. Each club's restitution
## and grip are solved once, at start-up, so that a tour-average swing with that club gives the ball speed,
## launch angle and spin that TrackMan reports for the PGA Tour. Everything else (a slower swing, an open
## face, a steep attack) then follows from the same sums.

const BALL_MASS := 0.04593
const BALL_RADIUS := 0.02135
const MPH := 0.44704
const RPM := TAU / 60.0

## name, short name, length m, lie deg, head mass kg, then the reference swing: club speed mph, attack deg,
## and what the ball should do: speed mph, launch deg, spin rpm, carry m (carry is for the display only)
const TABLE := [
	["Driver", "Dr", 1.14, 56.0, 0.200, 113.0, -1.3, 167.0, 10.9, 2686.0, 251.0],
	["3 wood", "3W", 1.09, 57.0, 0.215, 107.0, -2.9, 158.0, 9.2, 3655.0, 222.0],
	["5 wood", "5W", 1.07, 58.0, 0.220, 103.0, -3.3, 152.0, 9.4, 4350.0, 210.0],
	["Hybrid", "Hy", 1.02, 59.0, 0.235, 100.0, -3.5, 146.0, 10.2, 4437.0, 206.0],
	["5 iron", "5i", 0.965, 61.0, 0.257, 94.0, -3.7, 132.0, 12.1, 5361.0, 177.0],
	["6 iron", "6i", 0.953, 61.5, 0.264, 92.0, -4.1, 127.0, 14.1, 6231.0, 167.0],
	["7 iron", "7i", 0.940, 62.0, 0.271, 90.0, -4.3, 120.0, 16.3, 7097.0, 157.0],
	["8 iron", "8i", 0.927, 62.5, 0.278, 87.0, -4.5, 115.0, 18.1, 7998.0, 146.0],
	["9 iron", "9i", 0.914, 63.0, 0.285, 85.0, -4.7, 109.0, 20.4, 8647.0, 135.0],
	["Pitching wedge", "PW", 0.902, 63.5, 0.290, 83.0, -5.0, 102.0, 24.2, 9304.0, 124.0],
	["Gap wedge", "GW", 0.900, 64.0, 0.295, 81.0, -5.0, 96.0, 27.0, 9800.0, 108.0],
	["Sand wedge", "SW", 0.895, 64.0, 0.300, 78.0, -5.0, 87.0, 31.0, 10300.0, 91.0],
]
const PUTTER := 12

static var list: Array = []


class Club:
	var name: String
	var short: String
	var length: float
	var lie: float              # radians
	var mass: float
	var ref_speed: float        # m/s, the tour-average club speed
	var attack: float           # radians, negative is hitting down
	var loft: float             # radians: the face's tilt at impact in the reference swing
	var restitution: float
	var grip: float             # how much more spin than a rigid ball would take
	var carry: float            # metres, a full reference shot
	var is_putter := false

	func mass_factor() -> float:
		return mass / (mass + Clubs.BALL_MASS)


static func _static_init() -> void:
	for row in TABLE:
		var c := Club.new()
		c.name = row[0]
		c.short = row[1]
		c.length = row[2]
		c.lie = deg_to_rad(row[3])
		c.mass = row[4]
		c.ref_speed = row[5] * MPH
		c.attack = deg_to_rad(row[6])
		c.carry = row[10]
		_solve(c, row[7] * MPH, deg_to_rad(row[8]), row[9] * RPM)
		list.append(c)
	var p := Club.new()
	p.name = "Putter"
	p.short = "Pt"
	p.length = 0.86
	p.lie = deg_to_rad(70.0)
	p.mass = 0.340
	p.ref_speed = 2.0
	p.attack = 0.0
	p.loft = deg_to_rad(3.0)
	p.restitution = 0.78
	p.grip = 1.0
	p.carry = 0.0
	p.is_putter = true
	list.append(p)


## Finds the face tilt, restitution and grip that turn the reference swing into the reference ball flight.
static func _solve(c: Club, ball_speed: float, launch: float, spin: float) -> void:
	var mf := c.mass_factor()
	var sl := launch - c.attack + deg_to_rad(3.0)     # spin loft: the angle between face and path
	var e := 0.8
	for i in 24:
		var vn := c.ref_speed * cos(sl)
		var ut := c.ref_speed * sin(sl)
		var bt := (2.0 / 7.0) * mf * ut
		var bn := sqrt(maxf(ball_speed * ball_speed - bt * bt, 0.0))
		e = bn / (mf * vn) - 1.0
		sl = launch - c.attack + atan2(bt, bn)
	c.restitution = e
	c.loft = sl + c.attack
	c.grip = spin * BALL_RADIUS / ((5.0 / 7.0) * mf * c.ref_speed * sin(sl) * _glance(tan(sl)))


## The ball's velocity and spin after a face moving at `head_velocity` with outward normal `face_normal`
## strikes it at rest. Returns {} if the face is moving away from the ball.
static func impact(c: Club, head_velocity: Vector3, face_normal: Vector3) -> Dictionary:
	var n := face_normal.normalized()
	var vn := head_velocity.dot(n)
	if vn <= 0.02:
		return {}
	var mf := c.mass_factor()
	var across := head_velocity - n * vn
	var ut := across.length()
	var velocity := n * ((1.0 + c.restitution) * mf * vn)
	var spin := Vector3.ZERO
	if ut > 1e-4:
		var dir := across / ut
		velocity += dir * ((2.0 / 7.0) * mf * ut)
		spin = dir.cross(n) * (c.grip * _glance(ut / maxf(vn, 0.01)) * (5.0 / 7.0) * mf * ut / BALL_RADIUS)
	return {"velocity": velocity, "spin": spin}


## A glancing blow loses grip: past about 27 degrees between face and path the ball starts to slide up
## the face. `ratio` is the face's speed across the ball over its speed into it.
static func _glance(ratio: float) -> float:
	return clampf(1.25 - 0.5 * ratio, 0.45, 1.0)


## A swing described by numbers rather than by a moving controller: `power` of the reference club speed
## along `aim` (level, unit length), with the face turned `face_deg` open or shut and the path `path_deg`
## in-to-out. Used by the easy mode, the desktop mode and the tests.
static func swing(c: Club, aim: Vector3, power: float, face_deg := 0.0, path_deg := 0.0) -> Dictionary:
	var up := Vector3.UP
	var t := aim.rotated(up, deg_to_rad(-path_deg))
	var v := (t * cos(c.attack) + up * sin(c.attack)) * (c.ref_speed * power)
	var f := aim.rotated(up, deg_to_rad(-face_deg))
	var n := f * cos(c.loft) + up * sin(c.loft)
	return impact(c, v, n)


## The club to reach for with `distance` metres to go.
static func suggest(distance: float, on_green: bool, from_tee: bool, par: int) -> int:
	if on_green:
		return PUTTER
	if from_tee and par > 3:
		return 0
	for i in range(PUTTER - 1, -1, -1):
		if list[i].carry >= distance:
			return maxi(i, 0 if from_tee else 1)
	return 1 if not from_tee else 0
