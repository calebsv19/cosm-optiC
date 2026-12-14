"""Editor subprocess. Only the parent publishes a current result to the viewport."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import numpy as np
from surface_weather_bake import run, xyz


def prepared(points, faces, smooth, separate, cache):
    # One bounded entry per session, independent of weather and refinement settings.
    digest = hashlib.sha256(bytes([bool(separate)]))
    for array in (points, faces, smooth):
        digest.update(array.tobytes())
    key = digest.hexdigest()
    if cache.exists():
        with np.load(cache, allow_pickle=False) as data:
            if str(data['key']) == key:
                return data['points'], data['faces'], data['smooth'], json.loads(str(data['stats'])), True
    stats = None
    if separate:
        from surface_weather_repair import repair
        from surface_weather_bake import normals
        points, faces, stats = repair(points, faces)
        _, smooth = normals(points, faces)
    tmp = cache.with_suffix('.new')
    with tmp.open('wb') as stream:
        np.savez(stream, key=key, points=points, faces=faces, smooth=smooth, stats=json.dumps(stats))
    tmp.replace(cache)
    return points, faces, smooth, stats, False


def write_mesh(asset, path, rest, exposure=None):
    mesh = asset['mesh']
    with path.open('wb') as stream:
        np.asarray([mesh['vertex_count'], mesh['triangle_count']], np.uint32).tofile(stream)
        for key in ('vertices', 'normals'):
            np.asarray([xyz(p) for p in mesh[key]], np.float64).tofile(stream)
        np.asarray(rest, np.float64).tofile(stream)
        np.asarray([[f[k] for k in 'abc'] for f in mesh['triangles']], np.uint32).tofile(stream)
        if exposure is not None:
            stream.write(b'CUT1')
            for key in ('coat_depths_m','cut_m'):
                np.asarray(exposure[key],np.float64).tofile(stream)


def editor(scene, renderer, folder, mode):
    row = json.loads((folder/'row.json').read_text())
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        out = Path(tmp)/'result'
        run(scene, None, out, renderer, object_id=row['object_id'], override=row,
            preview=mode=='preview', cache=folder/'prepared.npz', viewport=folder/'mesh.bin')
        if mode == 'bake':
            # Publish only a complete, independent scene on the same filesystem.
            target = Path(tempfile.mkdtemp(prefix='weather-', dir=scene.parent))
            import shutil
            try:
                shutil.copytree(out, target/'scene')
            except Exception:
                shutil.rmtree(target)
                raise
            (folder/'message').write_text('Saved '+target.name+'/scene/scene.json')
        else:
            (folder/'message').write_text('Preview active • original preserved')


if __name__ == '__main__':
    scene, renderer, folder, mode = sys.argv[1:]
    try:
        editor(Path(scene), Path(renderer), Path(folder), mode)
    except Exception as exc:
        (Path(folder)/'message').write_text(str(exc) or type(exc).__name__)
        raise
