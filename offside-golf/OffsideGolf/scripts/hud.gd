class_name Hud
extends Node3D
## What the player reads: a board that stands by the ball in VR, or text on the screen without a headset.
## It shows one block of text, a small map of the course, and (for the menu and the card) a larger block.

const WIDTH := 1.05
const HEIGHT := 0.62

var vr := false
var _text: Label3D
var _board: MeshInstance3D
var _map: MeshInstance3D
var _dot_ball: MeshInstance3D
var _dot_pin: MeshInstance3D
var _flat: Label
var _flat_map: TextureRect


func setup(in_vr: bool) -> void:
	vr = in_vr
	var map_tex: Texture2D = load("res://course/map.png")
	if vr:
		_board = MeshInstance3D.new()
		var quad := QuadMesh.new()
		quad.size = Vector2(WIDTH, HEIGHT)
		_board.mesh = quad
		var back := StandardMaterial3D.new()
		back.albedo_color = Color(0.03, 0.07, 0.06, 0.82)
		back.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		back.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		back.cull_mode = BaseMaterial3D.CULL_DISABLED
		_board.material_override = back
		add_child(_board)
		_text = Label3D.new()
		_text.pixel_size = 0.0011
		_text.font_size = 38
		_text.outline_size = 0
		_text.modulate = Color(0.96, 0.95, 0.88)
		_text.horizontal_alignment = HORIZONTAL_ALIGNMENT_LEFT
		_text.vertical_alignment = VERTICAL_ALIGNMENT_TOP
		_text.shaded = false
		_text.double_sided = true
		_text.position = Vector3(-WIDTH * 0.5 + 0.035, HEIGHT * 0.5 - 0.03, 0.004)
		add_child(_text)
		_map = MeshInstance3D.new()
		var mq := QuadMesh.new()
		mq.size = Vector2(0.5, 0.5)
		_map.mesh = mq
		var mm := StandardMaterial3D.new()
		mm.albedo_texture = map_tex
		mm.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		_map.material_override = mm
		_map.position = Vector3(WIDTH * 0.5 + 0.29, 0.0, 0.0)
		add_child(_map)
		_dot_ball = _dot(Color(1, 1, 1))
		_dot_pin = _dot(Color(0.95, 0.15, 0.1))
	else:
		var layer := CanvasLayer.new()
		add_child(layer)
		var shade := ColorRect.new()
		shade.color = Color(0.03, 0.07, 0.06, 0.72)
		shade.position = Vector2(16, 16)
		shade.size = Vector2(760, 250)
		layer.add_child(shade)
		_flat = Label.new()
		_flat.position = Vector2(30, 24)
		_flat.add_theme_font_size_override("font_size", 19)
		_flat.add_theme_color_override("font_color", Color(0.96, 0.95, 0.88))
		layer.add_child(_flat)
		_flat_map = TextureRect.new()
		_flat_map.texture = map_tex
		_flat_map.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		_flat_map.size = Vector2(250, 250)
		_flat_map.position = Vector2(790, 16)
		layer.add_child(_flat_map)
		_flat.set_meta("shade", shade)


func _dot(colour: Color) -> MeshInstance3D:
	var d := MeshInstance3D.new()
	var s := SphereMesh.new()
	s.radius = 0.009
	s.height = 0.018
	d.mesh = s
	var m := StandardMaterial3D.new()
	m.albedo_color = colour
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	d.material_override = m
	_map.add_child(d)
	return d


func show_text(lines: PackedStringArray) -> void:
	var t := "\n".join(lines)
	if vr:
		_text.text = t
	else:
		_flat.text = t
		var shade: ColorRect = _flat.get_meta("shade")
		shade.size.y = maxf(120.0, 34.0 + 27.0 * lines.size())


## Marks the ball and the pin on the map (positions in the world).
func mark(ball: Vector3, pin: Vector3) -> void:
	if not vr:
		return
	_dot_ball.position = Vector3(ball.x / 1280.0 * 0.5, -ball.z / 1280.0 * 0.5, 0.006)
	_dot_pin.position = Vector3(pin.x / 1280.0 * 0.5, -pin.z / 1280.0 * 0.5, 0.005)


## Stands the board `distance` metres from `eye`, off to the side of the line of play, facing the player.
func stand(eye: Vector3, ground: float, towards: Vector3, distance := 1.9) -> void:
	if not vr:
		return
	var at := eye + towards.normalized() * distance
	global_position = Vector3(at.x, ground + 1.2, at.z)
	look_at(Vector3(2.0 * at.x - eye.x, global_position.y, 2.0 * at.z - eye.z), Vector3.UP)
