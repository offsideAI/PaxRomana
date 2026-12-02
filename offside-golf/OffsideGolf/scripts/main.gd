extends Node3D
## Starts the game: builds the island, then hands over to Game, in a headset if there is one and on the
## screen if not.

var course: Course
var game: Game
var _xr: OpenXRInterface


func _ready() -> void:
	course = Course.new()
	course.name = "Course"
	add_child(course)
	course.load_data()
	course.build_collision()
	course.build_visuals()

	var in_headset := false
	_xr = XRServer.find_interface("OpenXR") as OpenXRInterface
	if _xr and _xr.is_initialized():
		DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
		get_viewport().use_xr = true
		_xr.session_begun.connect(_on_session_begun)
		in_headset = true

	game = Game.new()
	game.name = "Game"
	add_child(game)
	game.setup(course, in_headset)


## Run the headset at 90 Hz if it can, and step the physics once a frame so the club in the hand and the
## ball it strikes stay in step.
func _on_session_begun() -> void:
	var rate := _xr.get_display_refresh_rate()
	var rates := _xr.get_available_display_refresh_rates()
	if rates.has(90.0) and not is_equal_approx(rate, 90.0):
		_xr.set_display_refresh_rate(90.0)
		rate = 90.0
	if rate > 1.0:
		Engine.physics_ticks_per_second = roundi(rate)
