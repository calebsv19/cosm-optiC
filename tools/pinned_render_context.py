"""Local pinned launches use a private snapshot of the selected optiC defaults."""
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import tempfile
import unicodedata

from spectral_scene_inputs import read_strict, require

# Named material slots have stable IDs. Arbitrary extra presets are assigned
# IDs in directory iteration order by MaterialManagerLoadDir.
PRESETS = {'default.json', 'emissive.json', 'glossy.json', 'mirror.json',
           'rough_metal.json', 'transparent.json'}
SETTINGS = ('scene_config.json', 'animation_config.json')


def arguments(parser):
    parser.add_argument('--defaults-dir', type=Path, help='pinned only: directory with both configs and materials/')
    parser.add_argument('--material-slot', nargs=2, action='append', metavar=('ID','FILE'),
                        help='pinned additional preset ID and basename, once per file starting at 6')
    parser.add_argument('--context-pin', help='require the context SHA-256 from a pinned mode probe')


def filename_digest(name):
    return hashlib.sha256(name.encode('utf-8')).hexdigest()


def requested_slots(rows):
    slots = {}
    for key, name in rows or []:
        require(key.isascii() and key.isdecimal() and str(int(key)) == key and key not in slots,
                'use a unique decimal ID for each --material-slot')
        slots[key] = filename_digest(name)
    return slots


def snapshot(folder, runtime, slots):
    files = {}
    for name in SETTINGS:
        override = folder.parent / 'data/runtime' / name
        source = override if runtime and os.path.lexists(override) else folder/name
        files[name] = source
    materials = folder/'materials'
    require(materials.is_dir(), 'missing pinned materials directory')
    names = {p.name for p in materials.iterdir() if not p.name.startswith('.') and p.name.endswith('.json')}
    require(PRESETS <= names, 'missing required native material preset')
    require(len(names) <= 16, 'native MAX_MATERIALS is 16 including six fixed presets')
    require(len({unicodedata.normalize('NFC', n).casefold() for n in names}) == len(names),
            'ambiguous material filenames')
    for name in sorted(PRESETS):
        files['materials/'+name] = materials/name
    extras = {filename_digest(n): n for n in names - PRESETS}
    if len(extras) == 1 and not slots:
        slots = {'6': next(iter(extras))}
    require(set(slots) == {str(i) for i in range(len(PRESETS),len(names))}
            and set(slots.values()) == set(extras),
            'supply --material-slot ID FILE once per additional preset using existing contiguous IDs from 6')
    for key, hashed_name in slots.items():
        files[f'pinned_slots/{key}.json'] = materials/extras[hashed_name]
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
        if name.startswith('pinned_slots/'):
            # Native presets identify files by their library position. Never
            # interpret a private display name as an object binding.
            for field in ('material_id','materialId','id'):
                if field in parsed:
                    require(type(parsed[field]) is int and parsed[field] == int(Path(name).stem),
                            f'conflicting preset ID for {name}')
    hashes = {k: hashlib.sha256(v).hexdigest() for k,v in data.items()}
    identity = dict(schema='optic_pinned_defaults_v1', sha256=hashes)
    if slots:
        identity['slot_filenames_sha256'] = slots
    digest = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
    return dict(**identity, directory=str(folder), runtime_overrides=runtime,
                selected_runtime=[k for k in SETTINGS if files[k] != folder/k], digest=digest), data


def verify(context):
    folder = Path(context['directory'])
    require(folder.is_absolute() and type(context['runtime_overrides']) is bool, 'invalid pinned defaults')
    current, _ = snapshot(folder, context['runtime_overrides'], context.get('slot_filenames_sha256', {}))
    require(context == current, 'pinned render defaults changed')


def select(args):
    if args.frames_pin is None and not getattr(args, 'pose', None):
        require(args.defaults_dir is None and args.context_pin is None and not args.material_slot, 'render context requires --frames-pin or --pose')
        return None
    forced = os.environ.get('RAY_TRACING_PROGRAM_ROOT')
    require(not (forced and args.defaults_dir), 'choose --defaults-dir or RAY_TRACING_PROGRAM_ROOT')
    if forced:
        require(Path(forced).is_absolute(), 'use an absolute RAY_TRACING_PROGRAM_ROOT for pinned poses')
    folder = args.defaults_dir or ((Path(forced) if forced else Path(__file__).resolve().parents[1])/'config')
    context, _ = snapshot(folder.resolve(strict=True), bool(forced), requested_slots(args.material_slot))
    require(args.context_pin is None or args.context_pin == context['digest'], 'wrong render context pin')
    return context


@contextmanager
def launch(context):
    if context is None:
        yield {}
        return
    slots = context.get('slot_filenames_sha256', {})
    current, files = snapshot(Path(context['directory']), context['runtime_overrides'], slots)
    require(current == context, 'pinned render defaults changed before launch')
    # Relative native config/runtime candidates precede the program-root fallback.
    # One fresh cwd per subprocess keeps runtime writes out of the next launch.
    with tempfile.TemporaryDirectory(prefix='optic-pose-') as tmp:
        cwd = Path(tmp).resolve()
        (cwd/'config/materials').mkdir(parents=True)
        (cwd/'data/runtime/videos').mkdir(parents=True)
        if slots:
            (cwd/'config/pinned_slots').mkdir()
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
        if slots:
            env['RAY_TRACING_PINNED_MATERIAL_COUNT'] = str(len(slots))
        env.update(RAY_TRACING_PROGRAM_ROOT=str(cwd), HOME=str(cwd), TMPDIR=str(cwd))
        yield dict(cwd=cwd, env=env)
        require(all((cwd/'config'/k).read_bytes() == v for k,v in files.items()),
                'pinned render snapshot changed')
        verify(context)


def additional_bindings(context, scene):
    author = scene.get('extensions', {}).get('ray_tracing', {}).get('authoring', {})
    limit = len(PRESETS) + len(context.get('slot_filenames_sha256', {}))
    result = {}
    seen = set()
    for row in author.get('object_materials', []):
        if 'material_id' not in row:
            continue
        key, slot = row['object_id'], row['material_id']
        require(type(slot) is int and 0 <= slot < limit, f'{key}: unavailable native material slot {slot}')
        require(key not in seen, f'{key}: duplicate material assignment')
        seen.add(key)
        if slot >= len(PRESETS):
            result[key] = slot
    return result


def confirm_bindings(expected, summary):
    if expected:
        for key, slot in expected.items():
            actual = [r['material_id'] for r in summary['object_audit'] if r['object_id'] == key]
            require(actual == [slot], f'{key}: native audit did not confirm material slot {slot}')


def confirm_launch(context, result, log):
    # Native startup logs may contain local settings. Keep only
    # selection evidence and the separate native summary.
    messages = result.stdout.splitlines()
    for kind in ('scene','animation'):
        line = f'INFO: Loaded {kind} config from: config/{kind}_config.json'
        if not result.returncode and messages.count(line.encode()) != 1:
            raise SystemExit(f'unconfirmed pinned {kind} settings')
        if line.encode() in messages:
            print(line, file=log)
    slot_count = len(context.get('slot_filenames_sha256', {}))
    if slot_count and not result.returncode:
        line = f'INFO: Loaded {slot_count} pinned material slots'
        if messages.count(line.encode()) != 1:
            raise SystemExit('native CLI did not confirm additional presets, rebuild the headless CLI')
        print(line, file=log)
    if b'AddressSanitizer' in result.stdout or b'runtime error:' in result.stdout:
        raise SystemExit('native sanitizer diagnostic in pinned render')
    print('native exit', result.returncode, file=log)
    # Request parser failures precede LoadAllSettings.
    if result.returncode == 2:
        for message in messages:
            if message.startswith(b'ray_tracing_render_headless: '):
                print(message.decode(errors='replace'), file=log)
