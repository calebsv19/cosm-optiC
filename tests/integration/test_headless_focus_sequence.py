"""Verify a native-editor-authored cart/wall/cart focus sequence on both V3 routes."""
import argparse
from array import array
from concurrent.futures import ThreadPoolExecutor
from copy import deepcopy
from fractions import Fraction
import hashlib
import json
import math
from pathlib import Path
import random
import subprocess

from test_headless_spectral_shutter import REPO
from spectral_components import read


FRAMES = tuple(range(1, 48))
DIMENSIONS = (256, 144)
SAMPLE_COUNT = 24
STRATA = 4
SEED = 16180339


def section(scene):
    return scene["extensions"]["ray_tracing"]


def load(path):
    return json.loads(path.read_text())


def write(path, doc):
    path.write_text(json.dumps(doc, indent=2) + "\n")


def sha(path):
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def focus_at(keys, frame):
    if frame <= keys[0][0]:
        return keys[0][1]
    for (start, a), (stop, b) in zip(keys, keys[1:]):
        if frame < stop:
            return a + (b-a) * float((frame-start)/(stop-start))
    return keys[-1][1]


def fraction(value):
    return Fraction(value["numerator"], value["denominator"])


def ratio(value):
    return {"numerator": value.numerator, "denominator": value.denominator}


def prepare(root, name):
    directory = root / name
    directory.mkdir()
    (directory / "config").symlink_to(REPO / "config", target_is_directory=True)
    return directory


def command(directory, cli, method, request):
    write(directory / "request.json", request)
    with (directory / "render.log").open("w") as log:
        subprocess.run([str(cli), method, "request.json", "--render"], cwd=directory,
                       stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)


def ordinary(directory, cli, scene_path, frame, prof, width, height, samples, seed):
    spec = deepcopy(prof)
    spec["surface_path_v1"].update(samples=samples, seed=seed)
    request = {"schema_version":"ray_tracing_agent_render_request_v2",
               "scene":{"runtime_scene_path":str(scene_path)},
               "render":{"width":width,"height":height,
                         "integrator_3d":"disney_v3_spectral"},
               "output":{"root":"output","overwrite":False}, "spectral":spec}
    if frame:
        request["render"]["start_frame"]=frame
    write(directory/"request.json", request)
    with (directory/"render.log").open("w") as log:
        subprocess.run([str(cli),"--request","request.json","--render","--summary","summary.json",
                        "--summary-file-only"],cwd=directory,stdout=log,stderr=subprocess.STDOUT,
                       check=True,timeout=120)
    summary = load(directory/"summary.json")
    assert summary["frames_rendered"] == 1
    return (directory/"output"/"frames"/f"frame_{frame:04}.bmp"), summary["spectral_transport"]


def physical(directory, cli, scene_path, frame, width, height, *, held=False, override=None):
    domain = "presentation" if held else "simulation"
    capture = {"domain":domain, "timestamp_s":ratio(Fraction(frame,24)), "camera_id":"camera/main"}
    if held:
        capture["held_simulation_time_s"] = ratio(Fraction(1,4))
    request = {"schema":"optic_v3_shutter_capture_v1",
               "scene":{"runtime_scene_path":str(scene_path),"sha256":sha(scene_path)},
               "capture":capture,
               "shutter":{"mode":"held_world" if held else "physical","alignment":"center",
                          "response":"normalized","duration_s":ratio(Fraction(1,24))},
               "sampling":{"time_strata":STRATA,"camera_spp_per_stratum":SAMPLE_COUNT//STRATA,
                           "replicates":1,"seed":SEED},
               "render":{"width":width,"height":height},"output":{"root":"output"}}
    if override:
        request["camera_lens"] = override
    command(directory,cli,"--shutter-request",request)
    receipt=load(directory/"output/exposure.json")
    assert receipt["complete"]
    image=directory/"output/still.bmp"
    assert receipt["image"]["sha256"] == sha(image)
    return image,receipt


def sequence_frame(root, cli, scene_path, frame, prof, keys, mode):
    directory = prepare(root, f"{mode}-{frame:03}")
    if mode == "physical":
        image, receipt = physical(directory,cli,scene_path,frame,*DIMENSIONS)
        assert receipt["photograph"]["camera_focus_source"] == "timeline"
        depths = []
        for sample in receipt["samples"]:
            time = fraction(sample["camera_time_s"])
            depth = sample["prepared"]["camera_lens"]["focus_distance_m"]
            assert math.isclose(depth, focus_at(keys,time*24), rel_tol=0, abs_tol=1e-12)
            assert sample["prepared"]["camera_lens"]["aperture_diameter_m"] == .1
            depths.append(depth)
        metadata = directory/"output/exposure.json"
    else:
        image, report = ordinary(directory,cli,scene_path,frame,prof,*DIMENSIONS,SAMPLE_COUNT,SEED)
        depth = report["quality"]["camera_lens"]["focus_distance_m"]
        assert math.isclose(depth, focus_at(keys,Fraction(frame)), rel_tol=0, abs_tol=1e-12)
        depths = [depth]
        metadata = directory/"summary.json"
    assert image.is_file(), image
    return {"mode":mode,"frame":frame,"depth_m":depths,
            "image":str(image.relative_to(root)), "receipt":str(metadata.relative_to(root)),
            "sha256":sha(image)}


def retimed_reference(root, cli, source, keys):
    # Half-speed camera and held world distinguish the camera clock from world time.
    doc=deepcopy(source)
    section(doc)["authoring"]["camera_rig"]["cameras"][0]["clock"]["speed"]=ratio(Fraction(1,2))
    scene_path=root/"half-speed.json"
    write(scene_path,doc)
    directory=prepare(root,"held-reference")
    image,receipt=physical(directory,cli,scene_path,26,96,54,held=True)
    assert receipt["photograph"]["camera_focus_source"]=="timeline"
    expected=array("d",[0.]*(96*54*33))
    depths=[]
    for j,sample in enumerate(receipt["samples"]):
        assert fraction(sample["simulation_time_s"])==Fraction(1,4)
        t=fraction(sample["camera_time_s"])*24
        assert t==fraction(sample["presentation_time_s"])*12
        distance=sample["prepared"]["camera_lens"]["focus_distance_m"]
        assert math.isclose(distance,focus_at(keys,t),rel_tol=0,abs_tol=1e-12)
        depths.append(distance)
        baked=deepcopy(source)
        section(baked)["authoring"]["scene_timeline"]["tracks"].clear()
        static=prepare(root, f"reference-{j}")
        saved=static/"scene.json"
        write(saved,baked)
        profile=deepcopy(section(baked)["spectral_transport_v1"])
        profile["surface_path_v1"]["camera_lens"]["focus_distance_m"]=distance
        rgb, _=ordinary(static,cli,saved,0,profile,96,54,SAMPLE_COUNT//STRATA,
                        sample["camera_seeds"][0])
        film=read(Path(str(rgb)+".components.npy"))[2]
        for i,value in enumerate(film):
            expected[i]+=value/STRATA
    actual=read(Path(str(image)+".components.npy"))[2]
    max_error=max(abs(a-b) for a,b in zip(actual,expected,strict=True))
    assert max_error <= 1e-14 * max(actual), max_error
    assert len(set(depths))==STRATA
    locked=prepare(root,"manual-lock")
    _,override=physical(locked,cli,scene_path,26,96,54,held=True,
                        override={"mode":"thin_lens","focus_distance_m":7,"aperture_diameter_m":.1})
    assert "camera_focus_source" not in override["photograph"]
    assert all(s["prepared"]["camera_lens"]["focus_distance_m"]==7 for s in override["samples"])
    return {"clock_speed":"1/2","held_world_s":"1/4","focus_per_sample_m":depths,
            "max_weighted_xyz_error":max_error,"manual_override_constant":True}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli",type=Path,required=True)
    parser.add_argument("--scene",type=Path,required=True)
    parser.add_argument("--output-root",type=Path,required=True)
    parser.add_argument("--jobs",type=int,default=6)
    args=parser.parse_args()
    root=args.output_root.resolve()
    root.mkdir()
    path=args.scene.resolve()
    source=load(path)
    timeline=section(source)["authoring"]["scene_timeline"]
    track,=timeline["tracks"]
    assert track["property_id"]=="camera/focus_distance" and track["target_id"]=="camera/main"
    keys=[(key["frame"],key["value"]) for key in track["keys"]]
    assert [frame for frame, _ in keys]==[1,24,47]
    prof=section(source)["spectral_transport_v1"]
    verified={}
    def run(mode,index):
        row=sequence_frame(root,args.cli.resolve(),path,index,prof,keys,mode)
        print(f"{mode} {index:02} verified",flush=True)
        return row
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        sparse=[(mode,i) for mode in ("off","physical") for i in (1,24,47)]
        for row in pool.map(lambda pair:run(*pair),sparse):
            verified[row["mode"],row["frame"]]=row
        before={key: row["sha256"] for key,row in verified.items()}
        rest=[(mode,i) for mode in ("off","physical") for i in FRAMES if (mode,i) not in before]
        random.Random(57).shuffle(rest)
        proof=pool.submit(retimed_reference,root,args.cli.resolve(),source,keys)
        for row in pool.map(lambda pair:run(*pair),rest):
            verified[row["mode"],row["frame"]]=row
        reference=proof.result()
    assert all(sha(root/verified[key]["image"])==digest for key,digest in before.items())
    for i in (12,36):
        assert len(set(verified["physical",i]["depth_m"]))==STRATA
    write(root/"sequence.json",{"fps":24,"dimensions":DIMENSIONS,"keys":keys,
          "source_sha256":sha(path),"sparse_previews_unchanged":True,
          "exact_reference":reference,"frames":[verified[key] for key in sorted(verified)]})


if __name__=="__main__":
    main()
