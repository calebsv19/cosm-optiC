"""Pinned native VF3D, water, and optional producer Mie shutter proof."""
import argparse
from array import array
from copy import deepcopy
from fractions import Fraction
import json
import math
from pathlib import Path
import shutil
import struct
import tempfile

import test_headless_spectral_shutter as still
from test_headless_shutter_sequence import bytes_of, command, identity
from spectral_components import read
from optical_comparison_artifacts import bmp_rgba, png_bytes

F = still.REPO / "tests/fixtures"
W, H = 48, 32


def profile(scene):
    return scene["extensions"]["ray_tracing"]["spectral_transport_v1"]


def seed_request():
    q = still.request(3, 1)
    q["render"] = {"width":W, "height":H}
    q["capture"]["timestamp_s"] = still.rat(8,24)
    q["shutter"]["duration_s"] = still.rat(6,24)
    return q


def vf3d(tick):
    n = 4
    data = [max(0,1.8-.9*abs(y-((tick-4)*.375))) for z in range(n)
            for y in range(n) for x in range(n)]
    header = struct.pack("<5I4xdQd7fI3I4x",0x56463344,1,n,n,n,tick/24,tick,1/24,
                         .75,-.125,-.125,.0625,0,0,1,0,0,0,0)
    return header + struct.pack("<64f",*data) + bytes(64*17)


def fixture(root, kind, phase=None):
    source = json.loads((F/"spectral_volume/scene_runtime.json").read_text())
    scene = still.scene()
    scene["objects"] = source["objects"]
    ray = scene["extensions"]["ray_tracing"]
    water = kind == "water"
    z = .50 if water else 0
    ray["authoring"]["camera_rig"]["cameras"][0].update(
        position=[.55,0,z],yaw=math.pi/2,pitch=0,fov_y=40)
    (root/"media").mkdir()
    frames=[]
    for tick in range(4,13):
        path = root/"media"/f"{tick:02d}.vf3d"
        if not water:
            path.write_bytes(vf3d(tick))
        else:
            path = root/"media"/f"manifest-{tick:02d}.json"
            data = root/"media"/f"frame-{tick:02d}.json"
            doc = json.loads((F/"water_body_boundary/frame_000000.json").read_text())
            height = .25 if tick<=7 else .70 if tick<=9 else 1.10
            doc.update(frame_index=tick,time_seconds=tick/24,dt_seconds=1/24,heights_y=[height]*16)
            doc["summary"].update(wet_columns=16,dry_columns=0,
                surface_min_y=height,surface_max_y=height,surface_avg_y=height,max_slope=0)
            data.write_text(json.dumps(doc))
            manifest = json.loads((F/"water_body_boundary/manifest_valid.json").read_text())
            manifest["frames"][0].update(path=data.name,frame_index=tick)
            path.write_text(json.dumps(manifest))
        row = {"path":path.relative_to(root).as_posix(),"sha256":still.sha(path),"tick":tick}
        if water:
            row.update(frame_path=data.relative_to(root).as_posix(),frame_sha256=still.sha(data))
        frames.append(row)
    pin = {"rate":still.rat(24),"frames":frames}
    volume = {"kind":"water_heightfield" if water else "vf3d_density",
              "source_path":frames[0]["path"],"frame_index":frames[0]["tick"],
              "sigma_s_per_m":[[380,1.2],[780,1.2]],
              "sigma_a_per_m":[[380,.25],[780,.25]],
              "cell_m":.1 if water else .0625}
    if phase:
        target=root/"media/phase.txt"
        shutil.copyfile(phase,target)
        pin["mie_phase_sha256"]=still.sha(target)
        volume["mie_phase_path"]=target.relative_to(root).as_posix()
    else:
        volume["g"]=.25
    ray["authoring"]["shutter_volume"]=pin
    ray["spectral_transport_v1"] = {
        "receiver_id":"screen","receiver_radius_m":.075,"exposure":.6,
        "surface_map":{"enabled":True,"photons_per_source":4096,"bins":24,"seed":719,
                       "absorption_per_m":0,"sources":[{"origin_m":[.62,0,z],
                           "direction":[1,0,0],"aperture_m":.1,"lines":[[450,.5],[650,.5]],"continuum":[]}]},
        "participating_volume_v1":volume}
    return scene,frames


def setup(root):
    return lambda target: shutil.copytree(root/"media",target/"media")


def capture(root, cli, name, scene, q):
    return still.invocation(root,cli,name,scene,q,setup=setup(root))


def matched_still(root, cli, scene, tick, seed, camera=None):
    name = f"matched-{tick}"
    doc = deepcopy(scene)
    ray = doc["extensions"]["ray_tracing"]
    frames = ray["authoring"].pop("shutter_volume")["frames"]
    row = next(r for r in frames if r["tick"]==tick)
    vol = profile(doc)["participating_volume_v1"]
    vol.update(source_path=row["path"],frame_index=tick)
    profile(doc)["surface_map"]["seed"] = seed
    if camera:
        ray["authoring"]["camera_rig"]["cameras"][0]["position"]=camera
        ray["authoring"]["scene_timeline"]["tracks"]=[]
    q={"schema_version":"ray_tracing_agent_render_request_v2",
       "scene":{"runtime_scene_path":"scene.json"},
       "render":{"integrator_3d":"disney_v3_spectral","width":W,"height":H},
       "output":{"root":"output","overwrite":False}}
    d,_ = still.invocation(root,cli,name,doc,q,setup=setup(root),legacy=True)
    return d/"output/frames/frame_0000.bmp"


def raw_film(root, name):
    return read(root/name/"output/still.bmp.components.npy")[2]


def physical(root, cli, scene, frames, q=None, ticks=(6,8,10)):
    q=seed_request() if q is None else q
    directory, receipt=capture(root,cli,"physical",scene,q)
    readouts=receipt["recorded_volume_readouts"]
    ticks=list(ticks)
    lookup={frame["tick"]:frame for frame in frames}
    rate=still.number(scene["extensions"]["ray_tracing"]["authoring"]["shutter_volume"]["rate"])
    assert [row["tick"] for row in readouts]==ticks
    assert len({row["map_key"] for row in readouts})==3
    assert len({row["field_sha256"] for row in readouts})==3
    assert [row["source_sha256"] for row in readouts]==[lookup[t]["sha256"] for t in ticks]
    for row in readouts:
        for b in row["bands"]:
            assert math.isclose(b["launched_w"],sum(b[k] for k in (
                "absorbed_w","escaped_w","receiver_w","limited_w","optical_loss_w")),
                abs_tol=1e-10,rel_tol=1e-9), b
    reference = array("d",[0.]*(W*H*33))
    raw_slices=[]
    for want in readouts:
        tick,seed=want["tick"],want["seed"]
        one=seed_request()
        one["capture"].update(domain="presentation",held_simulation_time_s=still.rat(Fraction(tick)/rate))
        one["shutter"]["mode"]="held_world"
        one["capture"]["timestamp_s"]=q["capture"]["timestamp_s"]
        one["sampling"]["time_strata"]=1
        _, planned=still.invocation(root,cli,f"single-plan-{tick}",scene,one,
                                     setup=setup(root),preflight=True)
        one["sampling"]["seed"] ^= seed ^ planned["samples"][0]["photon_maps"][0]["seed"]
        d, single=capture(root,cli,f"single-{tick}",scene,one)
        assert single["recorded_volume_readouts"][0]["seed"]==seed
        old=matched_still(root,cli,scene,tick,seed)
        a,b=bmp_rgba(d/"output/still.bmp")[2],bmp_rgba(old)[2]
        assert max(abs(x-y) for x,y in zip(a,b)) <= 1
        raw=raw_film(root,f"single-{tick}")
        raw_slices.append(sum(raw[10::33]))
        for i,x in enumerate(raw):
            reference[i]+=x*(1/3)
    actual=raw_film(root,"physical")
    for pixel in range(W*H):
        for channel in range(3):
            j=pixel*33+channel
            reference[j]=(reference[j+3]+reference[j+6])+reference[j+9]
    error=max(abs(x-y) for x,y in zip(actual,reference))
    assert error <= 2e-12 and max(raw_slices) > 0 and max(raw_slices)-min(raw_slices) > 1e-8
    w,h,rgba=bmp_rgba(directory/"output/still.bmp")
    (directory/"output/still.png").write_bytes(png_bytes(w,h,rgba))
    energies=[sum(b["absorbed_w"] for b in row["bands"]) for row in readouts]
    return {"ticks":ticks,"baked_xyz_max_residual":error,"volume_y_by_tick":raw_slices,
            "absorption_w_by_tick":energies}


def held_and_negative(root,cli,scene):
    held_doc=deepcopy(scene)
    author=held_doc["extensions"]["ray_tracing"]["authoring"]
    author["scene_timeline"]["tracks"]=[still.track("camera-y","camera/main","camera/position",
        ([.55,-.5,0],[.55,.5,0]),vector=True)]
    q=seed_request()
    q["capture"].update(domain="presentation",held_simulation_time_s=still.rat(8,24))
    q["shutter"]["mode"]="held_world"
    _, held=capture(root,cli,"held-moving-camera",held_doc,q)
    positions=[sample["prepared"]["origin_m"][1] for sample in held["samples"]]
    fields=held["recorded_volume_readouts"]
    assert positions[0]<positions[1]<positions[2]
    assert all(row["tick"]==8 for row in fields)
    assert len({row["field_sha256"] for row in fields})==1

    malformed=deepcopy(scene)
    rows=malformed["extensions"]["ray_tracing"]["authoring"]["shutter_volume"]["frames"]
    def change_header(destination):
        setup(root)(destination)
        path=destination/rows[4]["path"]
        payload=bytearray(path.read_bytes())
        struct.pack_into("<d",payload,24,7/24)
        path.write_bytes(payload)
    altered=bytearray((root/rows[4]["path"]).read_bytes())
    struct.pack_into("<d",altered,24,7/24)
    import hashlib
    rows[4]["sha256"]=hashlib.sha256(altered).hexdigest()
    still.invocation(root,cli,"header-clock-mismatch",malformed,seed_request(),
                     preflight=True,setup=change_header,error="header time, index or payload digest")
    return {"held_tick":8,"held_camera_y_travel_m":positions[-1]-positions[0],
            "invalid_header_time_refused":True}

def sparse(root,cli,scene):
    q=seed_request()
    q.pop("output")
    q["capture"].pop("timestamp_s")
    doc={"schema":"optic_v3_shutter_sequence_v1","first_frame":7,"frame_count":3,
         "rate":still.rat(24),"still_template":q}
    schedule=root/"schedule.json"
    schedule.write_text(json.dumps(doc))
    (root/"scene.json").write_text(json.dumps(scene))
    sparse,ordered=root/"sparse",root/"ordered"
    for dest in sparse,ordered:
        command("seal","--schedule",schedule,"--root",dest,"--cli",cli)
    command("render","--root",sparse,"--cli",cli,"--frames",9)
    first=sparse/"frames"/"frame_0000000009"
    saved=identity(first)
    result=command("render","--root",sparse,"--cli",cli,"--frames",8,9,7)
    assert result["reused"]==[9] and result["rendered"]==[8,7] and identity(first)==saved
    command("render","--root",ordered,"--cli",cli)
    assert bytes_of(sparse/"frames")==bytes_of(ordered/"frames")
    path=sparse/"media"/"06.vf3d"
    payload=path.read_bytes()
    path.write_bytes(payload+b"x")
    command("verify","--root",sparse,error="sealed recorded volume input changed")
    path.write_bytes(payload)
    assert command("verify","--root",sparse)["missing"]==[]


def producer_case(root, cli, source, kind):
    case = source/kind/"replay"
    seed = case/"step-000000"
    manifest = json.loads((seed/"manifest.json").read_text())
    for name in ("scene_runtime.json","request.json","phase.txt"):
        assert still.sha(seed/name)==manifest["files"][name]
    request = json.loads((seed/"request.json").read_text())
    doc = still.scene()
    doc["objects"] = json.loads((seed/"scene_runtime.json").read_text())["objects"]
    ray = doc["extensions"]["ray_tracing"]
    view=request["inspection"]
    origin=[view["camera_position"][x] for x in "xyz"]
    dx,dy,dz=(view["camera_look_at"][x]-view["camera_position"][x] for x in "xyz")
    ray["authoring"]["camera_rig"]["cameras"][0].update(
        position=origin,yaw=math.atan2(dx,-dy)%(2*math.pi),
        pitch=math.atan2(dz,math.hypot(dx,dy)),zoom=view["camera_zoom"])
    media=root/"media"
    media.mkdir()
    phase=media/"phase.txt"
    shutil.copyfile(seed/"phase.txt",phase)
    frames=[]
    for tick in (0,10,20,30,40):
        record=case/f"step-{tick:06d}"
        member=json.loads((record/"manifest.json").read_text())
        payload=record/"density.vf3d"
        assert still.sha(payload)==member["files"]["density.vf3d"]
        assert still.sha(phase)==member["files"]["phase.txt"]
        name=f"media/{tick:02d}.vf3d"
        shutil.copyfile(payload,root/name)
        frames.append({"path":name,"sha256":member["files"]["density.vf3d"],"tick":tick})
    ray["authoring"]["shutter_volume"] = {
        "rate":still.rat(100),"frames":frames,"mie_phase_sha256":still.sha(phase)}
    ray["spectral_transport_v1"]=request["spectral"]
    p=profile(doc)
    p["participating_volume_v1"].update(source_path=frames[0]["path"], mie_phase_path="media/phase.txt")
    p["surface_map"]["photons_per_source"]=16384
    shot=seed_request()
    shot["capture"]["timestamp_s"]=still.rat(1,5)
    shot["shutter"]["duration_s"]=still.rat(3,10)
    return physical(root,cli,doc,frames,shot,(10,20,30))

def run(root,cli,phase,particle_root):
    report={}
    for kind in ("vf3d","water",*(("mie",) if phase else ())):
        area=root/kind
        area.mkdir()
        scene, frames=fixture(area,kind,phase if kind=="mie" else None)
        report[kind]=physical(area,cli,scene,frames)
        if kind=="vf3d":
            q=seed_request()
            q["shutter"]["duration_s"]=still.rat(5,24)
            still.invocation(area,cli,"off-grid",scene,q,preflight=True,
                            setup=setup(area),error="between recorded volume ticks")
            missing=deepcopy(scene)
            missing["extensions"]["ray_tracing"]["authoring"]["shutter_volume"]["frames"].pop(4)
            still.invocation(area,cli,"missing-tick",missing,seed_request(),preflight=True,
                            setup=setup(area),error="no pinned recorded volume frame")
            sparse(area,cli,scene)
            report[kind].update(held_and_negative(area,cli,scene))
            report[kind].update(out_of_order_exact=True,missing_tick_refused=True,tamper_refused=True)
    if particle_root:
        for kind in ("water","dust"):
            area=root/("particle-"+kind)
            area.mkdir()
            report["particle_"+kind]=producer_case(area,cli,particle_root,kind)
    (root/"verification.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli",type=Path,required=True)
    parser.add_argument("--out",type=Path)
    parser.add_argument("--phase",type=Path)
    parser.add_argument("--particle-root",type=Path)
    args=parser.parse_args()
    if args.out:
        args.out.mkdir()
        run(args.out.resolve(),args.cli.resolve(),args.phase,args.particle_root)
    else:
        with tempfile.TemporaryDirectory(prefix="optic-recorded-volume-") as temp:
            run(Path(temp),args.cli.resolve(),args.phase,args.particle_root)
