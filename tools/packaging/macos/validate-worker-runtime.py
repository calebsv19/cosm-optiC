#!/usr/bin/env python3
"""Check the Ventura deployment target and dependency closure of Intel Ray workers."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess


EXECUTABLES = (
    "bin/ray_tracing_render_headless",
    "bin/ray_tracing_job_runner",
    "bin/ray_tracing_worker_runtime",
)
SYSTEM_PREFIXES = ("/usr/lib/", "/System/Library/")
MINIMUM_PATTERN = re.compile(
    r"\bcmd LC_BUILD_VERSION\s+cmdsize \d+\s+platform (?:1|MACOS)\s+minos "
    r"(\d+\.\d+(?:\.\d+)?)\b|"
    r"\bcmd LC_VERSION_MIN_MACOSX\s+cmdsize \d+\s+version (\d+\.\d+(?:\.\d+)?)\b"
)


def tool(name, *arguments):
    return subprocess.run(
        [f"/usr/bin/{name}", *arguments],
        check=True,
        capture_output=True,
        text=True,
        timeout=15,
    ).stdout


def version(value):
    if not re.fullmatch(r"\d+\.\d+(?:\.\d+)?", value):
        raise ValueError(f"invalid macOS version {value!r}")
    return tuple(int(part) for part in value.split(".")) + (0,) * (2 - value.count("."))


def regular(path, root):
    return (
        path.is_relative_to(root)
        and path.resolve() == path
        and path.is_file()
        and stat.S_ISREG(path.lstat().st_mode)
    )


def packaged_dependency(name, consumer, root):
    if name.startswith(SYSTEM_PREFIXES):
        return True
    executable_directory = root / "bin"
    bases = {
        "@loader_path/": consumer.parent,
        "@executable_path/": executable_directory,
    }
    for prefix, base in bases.items():
        if name.startswith(prefix):
            normalized = Path(os.path.abspath(base / name.removeprefix(prefix)))
            return regular(normalized, root) and normalized.parent == root / "Frameworks"
    return False


def inspect(root, target):
    if root.resolve(strict=True) != root or not root.is_dir():
        raise ValueError("worker root must be a physical absolute directory")
    rows = []
    errors = []
    libraries = sorted((root / "Frameworks").glob("*.dylib"))
    for path in [*(root / name for name in EXECUTABLES), *libraries]:
        relative = path.relative_to(root).as_posix()
        if not regular(path, root):
            errors.append(f"{relative}: missing or unsafe native file")
            continue
        try:
            commands = tool("otool", "-arch", "x86_64", "-l", str(path))
            matches = MINIMUM_PATTERN.findall(commands)
            if len(matches) != 1:
                raise ValueError("missing or ambiguous deployment target")
            minimum = next(part for part in matches[0] if part)
            references = tool("otool", "-arch", "x86_64", "-L", str(path))
        except (OSError, ValueError, subprocess.SubprocessError) as exc:
            errors.append(f"{relative}: unable to read Intel Mach-O deployment metadata: {exc}")
            continue
        if version(minimum) > version(target):
            errors.append(f"{relative}: declares macOS {minimum}, above target {target}")
        dependencies = [
            line.strip().split(" (compatibility version ", 1)[0]
            for line in references.splitlines()[1:]
            if line.startswith((" ", "\t"))
        ]
        for dependency in dependencies:
            if not packaged_dependency(dependency, path, root):
                errors.append(f"{relative}: unresolved package dependency {dependency}")
        with path.open("rb") as source:
            digest = hashlib.file_digest(source, "sha256").hexdigest()
        rows.append(
            {
                "path": relative,
                "sha256": digest,
                "minimum_macos": minimum,
                "dependencies": dependencies,
            }
        )
    return {"target_macos": target, "arch": "x86_64", "files": rows, "errors": errors}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--deployment-target", default="13.0")
    args = parser.parse_args()
    try:
        version(args.deployment_target)
        result = inspect(args.root, args.deployment_target)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2))
    return int(bool(result["errors"]))


if __name__ == "__main__":
    raise SystemExit(main())
