class_name AmbientButterfly
extends Sprite2D

var _bounds: Rect2 = Rect2(60, 60, 900, 480)
var _target: Vector2 = Vector2.ZERO
var _speed: float = 48.0
var _flap_t: float = 0.0
var _wave_t: float = 0.0


func setup(bounds: Rect2) -> void:
	_bounds = bounds
	texture = load("res://assets/images/effects/EffectButterfly.png")
	vframes = 3
	scale = Vector2(1.2, 1.2)
	position = _random_point()
	_target = _random_point()
	_speed = randf_range(38.0, 62.0)
	_wave_t = randf_range(0.0, TAU)


func _random_point() -> Vector2:
	return Vector2(
		randf_range(_bounds.position.x, _bounds.position.x + _bounds.size.x),
		randf_range(_bounds.position.y, _bounds.position.y + _bounds.size.y)
	)


func _process(delta: float) -> void:
	_flap_t += delta * 14.0
	_wave_t += delta * 4.5
	frame = int(_flap_t) % 3

	var diff := _target - position
	if diff.length() < 16.0:
		_target = _random_point()
		return
	var dir := diff.normalized()
	var perp := Vector2(-dir.y, dir.x) * sin(_wave_t) * 18.0
	position += (dir * _speed + perp) * delta
	flip_h = dir.x < 0.0
