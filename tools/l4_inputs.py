"""Review-bound shared selection and bounded dependency content identities."""
import hashlib
import json
import os
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


def snapshot(paths):
    result = {}; total = 0
    for name in sorted(set(map(str, paths))):
        path = Path(name).resolve(strict=True)
        size = path.stat().st_size
        total += size
        if size > 64 * 1024 * 1024 or total > 256 * 1024 * 1024 or len(result) >= 10000:
            raise ValueError('dependency content bound exceeded')
        # Preserve linker-selected spelling (SDK roots can be symlinks).
        result[str(Path(name).absolute())] = hashlib.sha256(path.read_bytes()).hexdigest()
    return result


def verify_shared(root):
    root = Path(root).resolve(strict=True)
    manifest = json.loads((REPO/'config/shared-inputs.json').read_text())
    files = manifest['files']
    if hashlib.sha256(json.dumps(files, sort_keys=True).encode()).hexdigest() != manifest['snapshot_sha256']:
        raise ValueError('shared manifest digest mismatch')
    for name, digest in files.items():
        path = root/name
        if path.is_symlink() or not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError('reviewed shared input drift: '+name)
    return files


def check_dependencies(paths):
    root = Path(os.environ.get('OPTIC_L4_SHARED_ROOT', REPO/'third_party/codework_shared')).resolve()
    files = json.loads((REPO/'config/shared-inputs.json').read_text())['files']
    modules={Path(n).parts[1] if Path(n).parts[0] in ('core','kit') else Path(n).parts[0] for n in files}
    for name in paths:
        path = Path(name).resolve()
        if not path.is_relative_to(root) and any(p.name in modules for p in path.parents):
            raise ValueError('unreviewed shared provider: '+str(path))
        if path.is_relative_to(root):
            relative = str(path.relative_to(root))
            if relative not in files or hashlib.sha256(path.read_bytes()).hexdigest() != files[relative]:
                raise ValueError('unreviewed shared compiler input: '+relative)


if __name__ == '__main__':
    import sys
    try:
        root=Path(sys.argv[1]).resolve(strict=True)
        count=len(verify_shared(root))
        for selected in sys.argv[2:]:
            provider=Path(selected).resolve(strict=True)
            if provider!=root and root not in provider.parents:
                raise ValueError('selected shared provider escapes reviewed root: '+selected)
        print(count)
    except (OSError, ValueError, KeyError) as error:
        sys.exit('Shared selection refused: '+str(error))
