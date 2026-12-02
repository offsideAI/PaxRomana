class_name Sfx
extends Node
## Every sound in the game, made from arithmetic at start-up: no audio files.

const RATE := 22050

var _streams := {}
var _players: Array[AudioStreamPlayer] = []
var _next := 0


func _ready() -> void:
	for sound in [["drive", 0.22], ["iron", 0.16], ["putt", 0.07], ["bounce", 0.12], ["cup", 0.5], ["splash", 0.8],
			["click", 0.04], ["cheer", 0.6]]:
		_streams[sound[0]] = _make(sound[1], Callable(self, "_" + sound[0]))
	for k in 5:
		var p := AudioStreamPlayer.new()
		add_child(p)
		_players.append(p)
	# the island: slow surf, and a breath of wind
	var surf := _make(8.0, _surf)
	surf.loop_mode = AudioStreamWAV.LOOP_FORWARD
	surf.loop_end = int(8.0 * RATE)
	var air := AudioStreamPlayer.new()
	air.stream = surf
	air.volume_db = -14.0
	add_child(air)
	air.play()


# Each sound is a function of time in seconds and a noise value in -1..1.

func _drive(t: float, n: float) -> float:
	return (n * exp(-t * 90.0) * 0.9 + sin(TAU * (190.0 - 300.0 * t) * t) * exp(-t * 22.0) * 0.7
			+ sin(TAU * 3400.0 * t) * exp(-t * 60.0) * 0.25)


func _iron(t: float, n: float) -> float:
	return n * exp(-t * 120.0) * 0.8 + sin(TAU * 820.0 * t) * exp(-t * 45.0) * 0.5


func _putt(t: float, n: float) -> float:
	return sin(TAU * 1250.0 * t) * exp(-t * 110.0) * 0.6 + n * exp(-t * 300.0) * 0.2


func _bounce(t: float, n: float) -> float:
	return sin(TAU * (120.0 - 250.0 * t) * t) * exp(-t * 40.0) * 0.7 + n * exp(-t * 160.0) * 0.2


func _cup(t: float, n: float) -> float:
	var s := n * 0.02
	for k in 4:
		var u := t - 0.09 * k
		if u > 0.0:
			s += sin(TAU * (900.0 - 110.0 * k) * u) * exp(-u * 55.0) * (0.7 - 0.12 * k)
	return s


func _splash(t: float, n: float) -> float:
	return n * (exp(-t * 6.0) - exp(-t * 60.0)) * 0.9


func _click(t: float, _n: float) -> float:
	return sin(TAU * 1900.0 * t) * exp(-t * 160.0) * 0.4


func _cheer(t: float, _n: float) -> float:
	var chord := sin(TAU * 523.0 * t)
	if t > 0.12:
		chord += sin(TAU * 659.0 * t)
	if t > 0.24:
		chord += sin(TAU * 784.0 * t)
	return chord * exp(-t * 4.0) * 0.22


func _surf(t: float, n: float) -> float:
	var swell := 0.5 + 0.5 * sin(TAU * t / 8.0 - 1.2)
	return n * (0.05 + 0.16 * swell * swell)


func _rush(_t: float, n: float) -> float:
	return n * 0.5


## A sound to stand in the world: the waterfall.
func waterfall_at(parent: Node3D, where: Vector3) -> void:
	var rush := _make(3.0, _rush, 0.25)
	rush.loop_mode = AudioStreamWAV.LOOP_FORWARD
	rush.loop_end = int(3.0 * RATE)
	var p := AudioStreamPlayer3D.new()
	p.stream = rush
	p.unit_size = 14.0
	p.max_distance = 260.0
	p.volume_db = -4.0
	parent.add_child(p)
	p.global_position = where
	p.play()


func play(sound: String, volume := 0.0) -> void:
	var p := _players[_next]
	_next = (_next + 1) % _players.size()
	p.stream = _streams[sound]
	p.volume_db = volume
	p.play()


## `shape` gives each sample from the time in seconds and a noise value in -1..1; `soften` (0..1) smooths
## the noise towards a rumble.
func _make(seconds: float, shape: Callable, soften := 0.6) -> AudioStreamWAV:
	var count := int(seconds * RATE)
	var data := PackedByteArray()
	data.resize(count * 2)
	var low := 0.0
	for i in count:
		low = lerpf(randf_range(-1.0, 1.0), low, soften)
		var v: float = clampf(shape.call(float(i) / RATE, low), -1.0, 1.0)
		data.encode_s16(i * 2, int(v * 32000.0))
	var w := AudioStreamWAV.new()
	w.format = AudioStreamWAV.FORMAT_16_BITS
	w.mix_rate = RATE
	w.stereo = false
	w.data = data
	return w
