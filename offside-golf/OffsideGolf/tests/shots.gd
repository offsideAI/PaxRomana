extends SceneTree
## Saves screenshots of the game to build/shots/, then quits (it opens a window for a few seconds):
##
##     godot --xr-mode off --path . --resolution 1280x720 -s tests/shots.gd


func _initialize() -> void:
	_run()


func snap(name: String) -> void:
	for k in 12:
		await process_frame
	await RenderingServer.frame_post_draw
	root.get_texture().get_image().save_png("res://build/shots/%s.png" % name)
	print("saved ", name)


func _run() -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("res://build/shots"))
	var main: Node = load("res://scenes/main.tscn").instantiate()
	root.add_child(main)
	for k in 40:
		await process_frame
	var game: Game = main.game
	await snap("menu")
	for n in [1, 9, 18]:
		game.begin_hole(n - 1)
		await snap("hole%d_tee" % n)
	# on a green, putter in hand
	game.begin_hole(5)
	game.on_tee = false
	var pin := Course.v3(game.hole.pin)
	game.lie = game.course.on_ground(pin + Vector3(3.0, 0, 2.0))
	game._take_stance()
	await snap("green6")
	# from the air, the view the Blender render Cam_Island has
	var cam := Camera3D.new()
	cam.far = 12000.0
	cam.fov = 58.0
	root.add_child(cam)
	cam.look_at_from_position(Vector3(-760, 560, 980), Vector3(0, 10, -40))
	cam.current = true
	await snap("island")
	cam.look_at_from_position(Vector3(-89, 58, -70), Vector3(14, 22, -180))
	await snap("lagoon")
	quit()
