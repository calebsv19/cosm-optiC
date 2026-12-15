"""Local pinned launches use a private snapshot of the selected optiC defaults."""
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import tempfile

from spectral_scene_inputs import read_strict, require

# Named material slots have stable IDs. Arbitrary extra presets are assigned
# IDs in directory iteration order by MaterialManagerLoadDir.
PRESETS = {'default.json', 'emissive.json', 'glossy.json', 'mirror.json',
           'rough_metal.json', 'transparent.json'}
SETTINGS = ('scene_config.json', 'animation_config.json')


def arguments(parser):
    parser.add_argument('--defaults-dir', type=Path, help='pinned only: directory with both configs and materials/')
    parser.add_argument('--context-pin', help='require the context SHA-256 from a pinned mode probe')


def snapshot(folder, runtime):
    files = {}
    for name in SETTINGS:
        override = folder.parent / 'data/runtime' / name
        source = override if runtime and os.path.lexists(override) else folder/name
        files[name] = source
    materials = folder/'materials'
    require(materials.is_dir(), 'missing pinned materials directory')
    names = {p.name for p in materials.iterdir() if not p.name.startswith('.') and p.name.endswith('.json')}
    require(names == PRESETS, 'pinned defaults require exactly the six named native material presets')
    for name in sorted(names):
        files['materials/'+name] = materials/name
    data = {}
    for name, path in files.items():
        require(path.is_file(), f'missing pinned default {name}')
        data[name] = path.read_bytes()
        try:
            parsed = read_strict(data[name])
            json.dumps(parsed, allow_nan=False)
        except (ValueError, UnicodeError):
            raise ValueError(f'invalid pinned default {name}') from None
        require(isinstance(parsed, dict), f'invalid pinned default {name}')
    hashes = {k: hashlib.sha256(v).hexdigest() for k,v in data.items()}
    identity = dict(schema='optic_pinned_defaults_v1', sha256=hashes)
    digest = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
    return dict(**identity, directory=str(folder), runtime_overrides=runtime,
                selected_runtime=[k for k in SETTINGS if files[k] != folder/k], digest=digest), data


def verify(context):
    folder = Path(context['directory'])
    require(folder.is_absolute() and type(context['runtime_overrides']) is bool, 'invalid pinned defaults')
    current, _ = snapshot(folder, context['runtime_overrides'])
    require(context == current, 'pinned render defaults changed')


def select(args):
    if args.frames_pin is None:
        require(args.defaults_dir is None and args.context_pin is None, 'render context requires --frames-pin')
        return None
    forced = os.environ.get('RAY_TRACING_PROGRAM_ROOT')
    require(not (forced and args.defaults_dir), 'choose --defaults-dir or RAY_TRACING_PROGRAM_ROOT')
    if forced:
        require(Path(forced).is_absolute(), 'use an absolute RAY_TRACING_PROGRAM_ROOT for pinned poses')
    folder = args.defaults_dir or ((Path(forced) if forced else Path(__file__).resolve().parents[1])/'config')
    context, _ = snapshot(folder.resolve(strict=True), bool(forced))
    require(args.context_pin is None or args.context_pin == context['digest'], 'wrong render context pin')
    return context


@contextmanager
def launch(context):
    if context is None:
        yield {}
        return
    current, files = snapshot(Path(context['directory']), context['runtime_overrides'])
    require(current == context, 'pinned render defaults changed before launch')
    # Relative native config/runtime candidates precede the program-root fallback.
    # One fresh cwd per subprocess keeps runtime writes out of the next launch.
    with tempfile.TemporaryDirectory(prefix='optic-pose-') as tmp:
        cwd = Path(tmp).resolve()
        (cwd/'config/materials').mkdir(parents=True)
        (cwd/'data/runtime/videos').mkdir(parents=True)
        for name, data in files.items():
            (cwd/'config'/name).write_bytes(data)
        # Like shutter_sequence.native, avoid process-wide settings such as
        # HUD output roots and locale. Preserve sanitizer instrumentation.
        env = {'LC_ALL': 'C', 'PATH': os.environ.get('PATH', os.defpath)}
        for key, value in os.environ.items():
            if key.startswith('RAY_TRACING_') and key not in {
                'RAY_TRACING_PROGRAM_ROOT', 'RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT',
                'RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT', 'RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE'
            }:
                raise ValueError(f'unsupported pinned launch override {key}, use an isolated local environment')
            if key.startswith('RAY_TRACING_RUNTIME_MESH_ASSET_') or key in {
                'ASAN_OPTIONS', 'UBSAN_OPTIONS', 'TSAN_OPTIONS', 'LSAN_OPTIONS', 'ASAN_SYMBOLIZER_PATH'
            }:
                env[key] = value
        for key in ('RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT','RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT'):
            if env.get(key):
                require(Path(env[key]).is_absolute(), f'use an absolute {key}')
        env.update(RAY_TRACING_PROGRAM_ROOT=str(cwd), HOME=str(cwd), TMPDIR=str(cwd))
        yield dict(cwd=cwd, env=env)
        require(all((cwd/'config'/k).read_bytes() == v for k,v in files.items()),
                'pinned render snapshot changed')
        verify(context)
