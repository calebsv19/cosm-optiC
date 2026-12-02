#!/usr/bin/env python3
"""Seal, fill and verify an indexed set of local V3 shutter photographs."""

import argparse
from contextlib import contextmanager
from fractions import Fraction
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import tempfile

from scene_workflow_bundle import contained
from scene_workflow_rigid_assets import rigid_dependencies

SCHEMA = "optic_v3_shutter_sequence_v1"
SEALED = "optic_v3_shutter_sequence_seal_v1"
FRAME = "optic_v3_shutter_sequence_frame_v1"
MAX_FRAMES = 256
MAX_INT = (1 << 63) - 1
FILES = {"image": "still.bmp", "linear_components": "still.bmp.components.npy"}
CONFIG_FILES = ("scene_config.json", "animation_config.json")


def require(test, message):
    if not test:
        raise ValueError(message)


def file_digest(path):
    require(stat.S_ISREG(path.lstat().st_mode), f"expected regular file: {path}")
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def json_bytes(value):
    return (json.dumps(value, sort_keys=True, indent=2, allow_nan=False) + "\n").encode()


def value_digest(value):
    return hashlib.sha256(json_bytes(value)).hexdigest()


def unique_fields(pairs):
    fields = {}
    for key, value in pairs:
        require(key not in fields, f"duplicate JSON field: {key}")
        fields[key] = value
    return fields


def read_json(path, limit=4 * 1024 * 1024):
    require(stat.S_ISREG(path.lstat().st_mode), f"expected regular JSON file: {path}")
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    require(len(data) <= limit, f"JSON file too large: {path}")
    return json.loads(data, object_pairs_hook=unique_fields)


def write_new(path, value):
    with path.open("xb") as stream:
        stream.write(json_bytes(value))
        stream.flush()
        os.fsync(stream.fileno())


def sync_dir(path):
    fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


@contextmanager
def locked(root):
    fd = os.open(root / ".sequence.lock", os.O_WRONLY | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        require(stat.S_ISREG(os.fstat(fd).st_mode), "invalid sequence lock")
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise ValueError(f"sequence already has an active writer: {root}") from exc
        yield
    finally:
        os.close(fd)


def ratio(value):
    require(type(value) is dict and set(value) == {"numerator", "denominator"}, "expected rational")
    p, q = value["numerator"], value["denominator"]
    require(type(p) is int and type(q) is int and 0 <= p <= MAX_INT and 1 <= q <= MAX_INT,
            "invalid rational")
    return Fraction(p, q)


def rational(value):
    require(0 <= value.numerator <= MAX_INT and 1 <= value.denominator <= MAX_INT,
            "capture timestamp exceeds the native rational domain")
    return {"numerator": value.numerator, "denominator": value.denominator}


def validate_schedule(spec):
    require(type(spec) is dict and set(spec) ==
            {"schema", "first_frame", "frame_count", "rate", "still_template"} and spec["schema"] == SCHEMA,
            f"expected a {SCHEMA} schedule")
    first, count = spec["first_frame"], spec["frame_count"]
    require(type(first) is int and type(count) is int and 0 <= first <= 2147483647 and
            1 <= count <= MAX_FRAMES and first + count - 1 <= 2147483647, "invalid frame range")
    rate = ratio(spec["rate"])
    require(rate > 0 and rate.numerator <= 4294967295 and rate.denominator <= 4294967295,
            "invalid sequence rate")
    template = spec["still_template"]
    require(type(template) is dict and set(template) ==
            {"schema", "scene", "capture", "shutter", "sampling", "render"} and
            template["schema"] == "optic_v3_shutter_capture_v1", "invalid still template")
    source = template["scene"]
    require(type(source) is dict and set(source) == {"runtime_scene_path"} and
            isinstance(source["runtime_scene_path"], str) and source["runtime_scene_path"],
            "template requires a runtime scene path")
    capture = template["capture"]
    require(type(capture) is dict and "timestamp_s" not in capture,
            "the schedule supplies each capture timestamp")
    return range(first, first + count), rate


def freeze_template(spec):
    template = dict(spec["still_template"])
    template["scene"] = {"runtime_scene_path": "../../scene.json"}
    return template


def frame_request(template, frame, rate):
    return {**template,
            "capture": {**template["capture"], "timestamp_s": rational(frame / rate)},
            "output": {"root": "output"}}


def frame_name(frame):
    return f"frame_{frame:010d}"


def copy_config(source, destination):
    destination.mkdir()
    for name in CONFIG_FILES:
        file_digest(source / name)
        shutil.copyfile(source / name, destination / name)
    materials = source / "materials"
    require(materials.is_dir() and not materials.is_symlink(), "missing config/materials")
    (destination / "materials").mkdir()
    for path in sorted(materials.glob("*.json")):
        file_digest(path)
        shutil.copyfile(path, destination / "materials" / path.name)


def config_inventory(root, durable=False):
    config = root / "config"
    require(config.is_dir() and not config.is_symlink() and
            {p.name for p in config.iterdir()} == {*CONFIG_FILES, "materials"},
            "invalid sealed config directory")
    materials = config / "materials"
    require(materials.is_dir() and not materials.is_symlink(), "invalid sealed materials directory")
    paths = [config / name for name in CONFIG_FILES] + sorted(materials.iterdir())
    inventory = {}
    for path in paths:
        if durable:
            with path.open("rb") as stream:
                os.fsync(stream.fileno())
        inventory[path.relative_to(root).as_posix()] = file_digest(path)
    if durable:
        sync_dir(materials)
        sync_dir(config)
    return inventory


def validate_roots(root):
    for name in ("attempts", "frames"):
        directory = root / name
        require(directory.is_dir() and not directory.is_symlink(), f"invalid {name} directory")
    # Native setup creates data/runtime/videos even for a preflight. Only
    # protection of the runtime configuration lookup affects the sealed plan.
    data = root / "data"
    runtime = data / "runtime"
    for directory in (data, runtime):
        if os.path.lexists(directory):
            require(stat.S_ISDIR(directory.lstat().st_mode), "invalid runtime directory")
    require(not os.path.lexists(root / "Configs") and
            not any(os.path.lexists(runtime / name) for name in CONFIG_FILES),
            "runtime config overrides conflict with the sealed config")


def native(cli, root, request, render, timeout):
    # Bound discovery to the sealed config. Avoid inheriting ad hoc renderer overrides.
    env = {"PATH": os.environ.get("PATH", os.defpath), "LC_ALL": "C",
           "RAY_TRACING_PROGRAM_ROOT": str(root)}
    if "TMPDIR" in os.environ:
        env["TMPDIR"] = os.environ["TMPDIR"]
    result = subprocess.run([str(cli), "--shutter-request", str(request),
                             "--render" if render else "--preflight"],
                            cwd=root, env=env, capture_output=True, text=True, timeout=timeout)
    require(result.returncode == 0, f"{request.parent.name}: {result.stderr.strip()[-1500:]}")
    lines = result.stdout.splitlines()
    require(bool(lines), "native shutter produced no receipt")
    receipt = json.loads(lines[-1], object_pairs_hook=unique_fields)
    require(receipt.get("schema") == "optic_v3_shutter_exposure_v1" and
            receipt.get("complete") is render, "invalid native exposure receipt")
    return receipt


def rigid_inputs(document, root):
    inputs = rigid_dependencies(document, root, contained, read_json, file_digest)
    if not inputs:
        return {}
    for obj in document.get("objects", []):
        if obj.get("object_type") != "mesh_asset_instance":
            continue
        mesh = obj["extensions"]["line_drawing"]
        path = mesh["runtime_mesh_path"]
        dep = contained(root, path)
        require(file_digest(dep) == mesh["runtime_mesh_sha256"], "rigid mesh digest mismatch")
        inputs[path] = dep
    require(sum(path.stat().st_size for path in inputs.values()) <= 256 * 1024 * 1024,
            "rigid shutter inputs exceed 256 MiB")
    return {key: file_digest(path) for key, path in inputs.items()}


def recorded_volume_inputs(document, root):
    ray = document.get("extensions", {}).get("ray_tracing", {})
    volume = ray.get("authoring", {}).get("shutter_volume")
    if volume is None:
        return {}
    require(type(volume) is dict and type(volume.get("frames")) is list and
            1 <= len(volume["frames"]) <= 128, "invalid recorded volume inventory")
    files = {}
    for row in volume["frames"]:
        require(type(row) is dict, "invalid recorded volume row")
        files[row["path"]] = row["sha256"]
        if "frame_path" in row:
            files[row["frame_path"]] = row["frame_sha256"]
    if "mie_phase_sha256" in volume:
        profile = ray["spectral_transport_v1"]["participating_volume_v1"]
        files[profile["mie_phase_path"]] = volume["mie_phase_sha256"]
    total = 0
    for path, digest in files.items():
        bound = contained(root, path)
        require(file_digest(bound) == digest, "sealed recorded volume input changed")
        total += bound.stat().st_size
    require(total <= 512 * 1024 * 1024, "recorded volume inputs exceed 512 MiB")
    return files


def copy_input(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    with source.open("rb") as original, target.open("xb") as frozen:
        shutil.copyfileobj(original, frozen)
        frozen.flush()
        os.fsync(frozen.fileno())
    sync_dir(target.parent)


def glass_asset(document):
    if document.get("extensions", {}).get("ray_tracing", {}).get("rigid_result"):
        return None
    objects = document.get("objects")
    if type(objects) is not list:
        return None
    meshes = [obj for obj in objects if type(obj) is dict and obj.get("object_type") == "mesh_asset_instance"]
    if not meshes:
        return None
    require(len(meshes) == 1, "a shutter sequence can seal one smooth-glass mesh")
    mesh = meshes[0]
    geometry = mesh.get("geometry_ref")
    extensions = mesh.get("extensions")
    require(type(geometry) is dict and type(extensions) is dict, "invalid smooth-glass mesh binding")
    asset_id = geometry.get("id", "")
    require(isinstance(asset_id, str) and re.fullmatch("[A-Za-z0-9_-]{1,63}", asset_id),
            "invalid smooth-glass asset id")
    expected = f"assets/mesh_assets/{asset_id}.runtime.json"
    contract = extensions.get("line_drawing")
    require(type(contract) is dict, "smooth-glass mesh requires a scene-relative path and digest")
    digest = contract.get("runtime_mesh_sha256", "")
    require(contract.get("runtime_mesh_path") == expected and isinstance(digest, str) and
            re.fullmatch("[0-9a-f]{64}", digest), "smooth-glass mesh requires a scene-relative path and digest")
    return {"path": expected, "sha256": digest}


def mesh_path(root, asset):
    path = root / asset["path"]
    require(all(stat.S_ISDIR(directory.lstat().st_mode) for directory in (path.parent.parent, path.parent))
            and path.lstat().st_size <= 4 * 1024 * 1024 and
            file_digest(path) == asset["sha256"], "sealed smooth-glass asset changed")
    return path


def temporal_identity(receipt):
    fields = ("simulation_time_s", "timeline_address", "camera_time_s", "camera_address",
              "presentation_time_s", "presentation_address", "temporal_weight",
              "film_weight_per_sample", "camera_seeds")
    samples = []
    for sample in receipt["samples"]:
        row = {name: sample[name] for name in fields if name in sample}
        row["shot_id"] = sample["prepared"]["shot_id"]
        if "photon_maps" in sample:
            row["map_seeds"] = [plan["seed"] for plan in sample["photon_maps"]]
        samples.append(row)
    return value_digest(samples)


def check_planned(receipt, seal, entry):
    require(receipt["renderer_sha256"] == seal["renderer_sha256"] and
            receipt["photograph"]["scene_sha256"] == seal["scene_sha256"] and
            receipt["photograph"]["timestamp_s"] == entry["timestamp_s"] and
            receipt["request_sha256"] == entry["request_sha256"],
            "native exposure identity differs from the sealed inputs")
    asset = seal.get("glass_asset")
    if asset:
        require(receipt["photograph"].get("glass_asset_sha256") == asset["sha256"],
                "native exposure has a different smooth-glass asset")
    if "temporal_sha256" in entry:
        require(temporal_identity(receipt) == entry["temporal_sha256"],
                "worker resolved different shutter clocks, weights or streams")
    if "render_plan_sha256" in entry:
        require(receipt["render_plan_sha256"] == entry["render_plan_sha256"] and
                receipt["photograph_sha256"] == entry["photograph_sha256"],
                "native exposure differs from the sealed frame plan")


def seal_sequence(root, specification, cli, config, timeout):
    spec = read_json(specification)
    indices, rate = validate_schedule(spec)
    template = freeze_template(spec)
    scene = (specification.parent / spec["still_template"]["scene"]["runtime_scene_path"]).resolve()
    scene_hash = file_digest(scene)
    binary_hash = file_digest(cli)
    root.mkdir()
    with locked(root):
        (root / "frames").mkdir()
        (root / "attempts").mkdir()
        shutil.copyfile(scene, root / "scene.json")
        with (root / "scene.json").open("rb") as stream:
            os.fsync(stream.fileno())
        copy_config(config, root / "config")
        inventory = config_inventory(root, durable=True)
        seal = {"schema": SEALED, "scene_sha256": scene_hash, "renderer_sha256": binary_hash,
                "config_files": inventory, "rate": rational(rate), "first_frame": indices.start,
                "frame_count": len(indices), "still_template": template, "frames": []}
        require(file_digest(root / "scene.json") == scene_hash, "source scene changed while sealing")
        document = read_json(root / "scene.json")
        recorded = rigid_inputs(document, scene.parent)
        if recorded:
            require(shutil.disk_usage(root).free > sum((scene.parent / key).stat().st_size for key in recorded),
                    "insufficient space for recorded shutter inputs")
            for key in recorded:
                copy_input(scene.parent / key, root / key)
            require(rigid_inputs(document, root) == recorded, "recorded inputs changed while sealing")
            seal["rigid_inputs"] = recorded
        volume = recorded_volume_inputs(document, scene.parent)
        if volume:
            require(shutil.disk_usage(root).free > sum((scene.parent / key).stat().st_size for key in volume),
                    "insufficient space for recorded volume inputs")
            for key in volume:
                copy_input(scene.parent / key, root / key)
            require(recorded_volume_inputs(document, root) == volume,
                    "recorded volume inputs changed while sealing")
            seal["recorded_volume_inputs"] = volume
        asset = glass_asset(document)
        if asset:
            source = mesh_path(scene.parent, asset)
            target = root / asset["path"]
            target.parent.mkdir(parents=True)
            with source.open("rb") as original, target.open("xb") as frozen:
                shutil.copyfileobj(original, frozen)
                frozen.flush()
                os.fsync(frozen.fileno())
            mesh_path(root, asset)
            sync_dir(target.parent)
            sync_dir(target.parent.parent)
            seal["glass_asset"] = asset
        with tempfile.TemporaryDirectory(dir=root / "attempts", prefix="planning-") as temporary:
            path = Path(temporary) / "request.json"
            for index in indices:
                request = frame_request(template, index, rate)
                path.write_bytes(json_bytes(request))
                entry = {"frame": index, "timestamp_s": request["capture"]["timestamp_s"],
                         "request_sha256": file_digest(path)}
                plan = native(cli, root, path, False, timeout)
                check_planned(plan, seal, entry)
                entry.update(render_plan_sha256=plan["render_plan_sha256"],
                             photograph_sha256=plan["photograph_sha256"],
                             temporal_sha256=temporal_identity(plan),
                             linear_payload_bytes=plan["linear_payload_bytes"])
                seal["frames"].append(entry)
        check_inputs(root, seal, cli)
        seal["seal_sha256"] = value_digest(seal)
        write_new(root / ".sequence.json.tmp", seal)
        (root / ".sequence.json.tmp").rename(root / "sequence.json")
        sync_dir(root)
        return {"seal_sha256": seal["seal_sha256"], "planned": len(indices)}


def check_inputs(root, seal, cli=None):
    validate_roots(root)
    require(file_digest(root / "scene.json") == seal["scene_sha256"], "sealed scene bytes changed")
    require(config_inventory(root) == seal["config_files"], "sealed renderer config changed")
    document = read_json(root / "scene.json")
    expected_asset = glass_asset(document)
    require(recorded_volume_inputs(document, root) == seal.get("recorded_volume_inputs", {}),
            "sealed recorded volume inputs changed")
    require(rigid_inputs(document, root) == seal.get("rigid_inputs", {}), "sealed rigid inputs changed")
    require(expected_asset == seal.get("glass_asset"), "invalid sealed smooth-glass asset")
    if expected_asset:
        mesh_path(root, expected_asset)
    if cli is not None:
        require(file_digest(cli) == seal["renderer_sha256"], "renderer differs from the sequence seal")


def load_seal(root, cli=None):
    seal = read_json(root / "sequence.json")
    digest = seal.pop("seal_sha256")
    require(seal["schema"] == SEALED and value_digest(seal) == digest, "invalid sequence seal")
    seal["seal_sha256"] = digest
    check_inputs(root, seal, cli)
    return seal


def verify_frame(directory, seal, entry, *, published):
    index = entry["frame"]
    require(stat.S_ISDIR(directory.lstat().st_mode), f"invalid frame directory: {index}")
    output = directory / "output"
    require(stat.S_ISDIR(output.lstat().st_mode), f"invalid frame output directory: {index}")
    request_sha = file_digest(directory / "request.json")
    require(request_sha == entry["request_sha256"], f"frame {index} request changed")
    receipt_path = output / "exposure.json"
    receipt = read_json(receipt_path, limit=64 * 1024 * 1024 if seal.get("glass_asset") or seal.get("recorded_volume_inputs") else 4 * 1024 * 1024)
    require(receipt["schema"] == "optic_v3_shutter_exposure_v1" and receipt["complete"] is True,
            f"frame {index} is missing a completed exposure")
    check_planned(receipt, seal, entry)
    for role, filename in FILES.items():
        evidence = receipt[role]
        require(evidence["file"] == filename and file_digest(output / filename) == evidence["sha256"],
                f"frame {index} {role} bytes changed")
    record = {"schema": FRAME, "seal_sha256": seal["seal_sha256"], "frame": index,
              "exposure_sha256": file_digest(receipt_path)}
    if published:
        require(read_json(directory / "frame.json") == record, f"frame {index} receipt bytes changed")
    return record


def verify_completed(root, seal):
    entries = {frame_name(entry["frame"]): entry for entry in seal["frames"]}
    completed = set()
    for directory in sorted((root / "frames").iterdir()):
        require(directory.name in entries, f"unplanned published frame: {directory.name}")
        entry = entries[directory.name]
        verify_frame(directory, seal, entry, published=True)
        completed.add(entry["frame"])
    return completed


def fill(root, cli, selected, timeout):
    with locked(root):
        seal = load_seal(root, cli)
        entries = {entry["frame"]: entry for entry in seal["frames"]}
        selected = list(entries) if selected is None else selected
        require(len(set(selected)) == len(selected) and all(frame in entries for frame in selected),
                "frame selection contains duplicate or unplanned indices")
        completed = verify_completed(root, seal)
        pending = [index for index in selected if index not in completed]
        # BMP plus the XYZ film and a conservative metadata allowance.
        estimate = sum(entries[i]["linear_payload_bytes"] * 2 + 1024 * 1024 for i in pending)
        require(shutil.disk_usage(root).free > estimate, "insufficient space for selected frames")
        for index in pending:
            entry = entries[index]
            attempt = Path(tempfile.mkdtemp(dir=root / "attempts", prefix=f"{frame_name(index)}-"))
            request = attempt / "request.json"
            write_new(request, frame_request(seal["still_template"], index, ratio(seal["rate"])))
            require(file_digest(request) == entry["request_sha256"], "request differs from the seal")
            native(cli, root, request, True, timeout)
            record = verify_frame(attempt, seal, entry, published=False)
            check_inputs(root, seal, cli)
            write_new(attempt / "frame.json", record)
            sync_dir(attempt)
            target = root / "frames" / frame_name(index)
            require(not os.path.lexists(target), f"frame {index} destination already exists")
            attempt.rename(target)
            sync_dir(root / "frames")
            sync_dir(root / "attempts")
        return {"seal_sha256": seal["seal_sha256"], "rendered": pending,
                "reused": [index for index in selected if index in completed],
                "completed": sorted(verify_completed(root, seal))}


def verify(root):
    with locked(root):
        seal = load_seal(root)
        completed = verify_completed(root, seal)
        return {"seal_sha256": seal["seal_sha256"], "completed": sorted(completed),
                "missing": [entry["frame"] for entry in seal["frames"] if entry["frame"] not in completed]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    for name in ("seal", "render", "verify"):
        action = sub.add_parser(name)
        action.add_argument("--root", type=Path, required=True)
        if name != "verify":
            action.add_argument("--cli", type=Path, required=True)
            action.add_argument("--timeout", type=int, default=180, help="seconds per native process")
        if name == "seal":
            action.add_argument("--schedule", type=Path, required=True)
            action.add_argument("--config", type=Path, default=Path(__file__).resolve().parents[1] / "config")
        elif name == "render":
            action.add_argument("--frames", type=int, nargs="+")
    args = parser.parse_args()
    root = args.root.resolve()
    try:
        if args.command != "verify":
            require(args.timeout > 0, "timeout must be positive")
        if args.command == "seal":
            answer = seal_sequence(root, args.schedule.resolve(), args.cli.resolve(), args.config.resolve(), args.timeout)
        elif args.command == "render":
            answer = fill(root, args.cli.resolve(), args.frames, args.timeout)
        else:
            answer = verify(root)
        print(json.dumps(answer, sort_keys=True))
    except (ValueError, KeyError, TypeError, OSError, subprocess.TimeoutExpired) as exc:
        parser.exit(2, f"shutter sequence: {exc}\n")


if __name__ == "__main__":
    main()
