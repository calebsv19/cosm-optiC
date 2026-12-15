"""Evaluate absolute studio card angles at source addresses, including seeks."""


def evaluate(settings, frame):
    env = settings.get('studio_environment')
    if not isinstance(env, dict) or 'rotation_degrees' not in env:
        return settings
    angles = env['rotation_degrees']
    if isinstance(angles, list):
        if not 0 <= frame < len(angles):
            raise ValueError(f'missing studio rotation at frame {frame}')
        return dict(settings, studio_environment=dict(env, rotation_degrees=angles[frame]))
    return settings


def validate(settings):
    if not isinstance(settings, dict):
        raise ValueError('expected studio settings object')
    env = settings.get('studio_environment')
    if not isinstance(env, dict) or 'rotation_degrees' not in env:
        return
    values = env['rotation_degrees']
    if not isinstance(values, list):
        values = [values]
    if not 1 <= len(values) <= 1000000 or any(
            type(v) not in (int, float) or not -360000 <= v <= 360000 for v in values):
        raise ValueError('expected finite studio rotation degrees in [-360000,360000]')
