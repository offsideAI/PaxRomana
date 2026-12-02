extends SceneTree
## Plays all eighteen holes with a simple robot golfer, through the real game and the real course, without a
## window:
##
##     godot --headless --xr-mode off --fixed-fps 90 --path . -s tests/test_round.gd
##
## The robot aims where the game's caddie points and picks a power for the distance. It does not read
## greens or the wind of fortune, so it is no great player; the point is that every hole can be played from
## tee to cup and nothing in the game breaks on the way.


func _initialize() -> void:
	_run()


func _run() -> void:
	seed(7)
	var main: Node = load("res://scenes/main.tscn").instantiate()
	root.add_child(main)
	await physics_frame
	await physics_frame
	var game: Game = main.game
	game.start_round(1)
	var ticks := 0
	var holed := 0
	var waited := 0
	while game.state != Game.State.ROUND_DONE and ticks < 600000:
		ticks += 1
		await physics_frame
		match game.state:
			Game.State.ADDRESS:
				waited = 0
				var pin := Course.v3(game.hole.pin)
				var d := Vector2(pin.x - game.lie.x, pin.z - game.lie.z).length()
				var club: Clubs.Club = Clubs.list[game.club_i]
				var amount := 1.0
				if club.is_putter:
					var rise := pin.y - game.lie.y
					# a putt leaves the face sliding and settles into a roll at 5/7 of that speed
					var ball_speed := 1.4 * sqrt(maxf(2.0 * 9.81 * (0.056 * (d + 0.3) + rise), 0.05))
					var head := ball_speed / ((1.0 + club.restitution) * club.mass_factor())
					amount = sqrt(head / (club.ref_speed * 2.1))
				elif d < club.carry * 1.05:
					amount = clampf(pow(d / (club.carry * 1.05), 0.6), 0.12, 1.0)
				game.easy_shot(amount)
			Game.State.RESULT:
				game.next_after_result()
			Game.State.HOLE_DONE:
				var n := int(game.hole.n)
				var s: int = game.scores[game.hole_i]
				if s < Game.MAX_STROKES:
					holed += 1
				print("hole %2d  par %d  %2d  %s" % [n, int(game.hole.par), s, game.message.split("\n")[0]])
				game.next_hole()
			Game.State.FLIGHT:
				waited += 1
				if waited > 90 * 60:
					print("FAIL: a ball was still moving after a minute on hole %d" % int(game.hole.n))
					quit(1)
					return
	var total := 0
	for s in game.scores:
		total += s
	print("\n".join(game.card()))
	print("robot's round: %d strokes over %d simulated minutes, %d of 18 holes holed out" % [total, ticks / 5400, holed])
	var ok := game.state == Game.State.ROUND_DONE and holed >= 15
	print("ALL CHECKS PASSED" if ok else "CHECK FAILED: the robot should finish the round and hole out on at least 15 holes")
	quit(0 if ok else 1)
