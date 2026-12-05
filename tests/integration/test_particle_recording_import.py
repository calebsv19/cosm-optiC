"""Exercise the sealed producer format using a supplied real ParticleSim replay."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

IMPORTER = Path(__file__).resolve().parents[2] / "tools" / "particle_recording.py"


def check_replay(index, root):
    replay = json.loads(index.read_bytes())
    first, middle, last = replay["frames"][0], replay["frames"][1], replay["frames"][-1]
    replay["frames"] = [first, middle, last]
    packet = root / "sparse"
    packet.mkdir()
    destination = root / "shots"
    destination.mkdir()
    for sample in replay["frames"]:
        folder = sample["directory"]
        shutil.copytree(index.parent / folder, packet / folder,
                        ignore=shutil.ignore_patterns("render", "frames", "baseline", "*.bmp", "*.log"))
    source = packet / "replay.json"
    source.write_text(json.dumps(replay))

    def run():
        return subprocess.run([sys.executable, "-B", str(IMPORTER), str(source),
                               "--parent", str(destination), "--fps", "24"],
                              text=True, capture_output=True)

    result = run()
    assert result.returncode == 0, result.stderr
    scene = Path(result.stdout.strip())
    recording = json.loads(scene.read_bytes())["extensions"]["ray_tracing"]["authoring"]["particle_recording"]
    assert [f["step"] for f in recording["frames"]] == [f["step"] for f in replay["frames"]]
    assert "step_ticks" not in recording
    original = list(destination.iterdir())

    def rejected(expected):
        result = run()
        assert result.returncode and expected in result.stderr, result.stderr
        assert list(destination.iterdir()) == original, "failed import left a partial project"

    folder = packet / middle["directory"]
    field = folder / "density.vf3d"
    data = field.read_bytes()
    field.unlink()
    rejected("missing or oversized input density.vf3d")
    field.write_bytes(data[:-1])
    rejected("content mismatch in density.vf3d")
    field.write_bytes(data)

    # Re-seal the modified population to exercise physical validation after checksum admission.
    population_path = folder / "population.json"
    pop = json.loads(population_path.read_bytes())
    pop["particles"][0]["position_m"] = pop["bounds_max_m"][:2]
    population_path.write_text(json.dumps(pop))
    manifest_path = folder / "manifest.json"
    manifest = json.loads(manifest_path.read_bytes())
    manifest["files"]["population.json"] = hashlib.sha256(population_path.read_bytes()).hexdigest()
    manifest_path.write_text(json.dumps(manifest))
    middle["manifest_sha256"] = hashlib.sha256(manifest_path.read_bytes()).hexdigest()
    source.write_text(json.dumps(replay))
    rejected("invalid metric probe")
    print("Sparse 24 fps import and three admission rollback checks passed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replay", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="optic-recording-test-") as directory:
        check_replay(args.replay, Path(directory))
