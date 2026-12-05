"""Verify a native pinned still against the independently rendered headless frame."""
import argparse
import hashlib
import json
from fractions import Fraction
from pathlib import Path


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify(desktop_job, headless_frame):
    job = json.loads(desktop_job.read_bytes())
    scene_path = Path(job["scene_path"])
    ray = json.loads(scene_path.read_bytes())["extensions"]["ray_tracing"]
    recording = ray["authoring"]["particle_recording"]
    obs = job["recorded_observation"]
    receipt = json.loads(Path(str(headless_frame) + ".sequence.json").read_bytes())
    assert job["state"] == "completed" and job["artifact_integrity"] and job["output_verified"]
    image_hash = digest(headless_frame)
    assert image_hash == receipt["image_sha256"] == job["image_sha256"] == digest(Path(job["image_path"]))
    assert receipt["scene_sha256"] == digest(scene_path)
    field = recording["frames"][obs["ordinal"]]
    for key in ("step", "field_sha256", "population_sha256", "manifest_sha256", "checkpoint_sha256"):
        assert receipt["recorded_sample"][key] == obs[key] == field[key]
    assert obs["field_sha256"] == job["spectral_volume_frame_sha256"]
    for name, owner in (("phase", recording), ("replay", recording),
                        ("field", field), ("population", field)):
        assert obs[name+"_sha256"] == digest(scene_path.parent / owner[name+"_path"])
    assert obs["spectral_sources"] == ray["spectral_transport_v1"]["surface_map"]["sources"]
    assert obs["camera_position_m"] == receipt["camera"] and obs["camera_id"] == receipt["camera_id"]
    assert obs["yaw_pitch_fov"] == [receipt[k] for k in ("camera_yaw", "camera_pitch", "camera_fov_y")]
    assert obs["zoom"] == receipt["camera_zoom"]
    assert obs["frame"] == receipt["frame"]
    time = (obs["frame"] + Fraction(*obs["subframe"])) / Fraction(*receipt["rate"])
    assert time == Fraction(*receipt["presentation_time"])
    return dict(step=obs["step"], frame=obs["frame"], subframe=obs["subframe"],
                seconds=str(time), image_sha256=image_hash, field_sha256=obs["field_sha256"],
                population_sha256=obs["population_sha256"], phase_sha256=obs["phase_sha256"],
                camera=obs["camera_id"], spectral_sources=len(obs["spectral_sources"]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("desktop_job", type=Path)
    parser.add_argument("headless_frame", type=Path)
    args = parser.parse_args()
    print(json.dumps(verify(args.desktop_job, args.headless_frame), indent=2))
