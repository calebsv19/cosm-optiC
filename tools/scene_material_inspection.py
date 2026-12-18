"""OptiC V3 material inspection. Run in a fresh private directory with a retained snapshot."""
import json
import math
import shutil
import os
from pathlib import Path
import subprocess
import sys
import tempfile

def vec(v):
    return dict(zip("xyz",v))

def bounds(o,stroke=False):
    b=o["extensions"]["line_drawing"]["local_bounds"]
    t=o["transform"]
    lo,hi=([b[k][a]*t["scale"][a] for a in "xyz"] for k in ("min","max"))
    c=[(x+y)*.5 for x,y in zip(lo,hi)]
    size=max(.005,math.dist(lo,hi))
    if stroke:
        h=o["extensions"]["ray_tracing"]["surface_sampling"]["history_v1"]
        c=[.5*(h["from_"+a]+h["to_"+a])*t["scale"][a] for a in "xyz"]
        size=max(.055,math.dist([h["from_"+a]*t["scale"][a] for a in "xyz"],
                                [h["to_"+a]*t["scale"][a] for a in "xyz"])+6*h["trace_radius"])
    for a,i,j in (("x",1,2),("y",2,0),("z",0,1)):
        ang=math.radians(t["rotation"][a])
        u,v=math.cos(ang),math.sin(ang)
        c[i],c[j]=u*c[i]-v*c[j],v*c[i]+u*c[j]
    return [x+t["position"][a] for a,x in zip("xyz",c)],size

def inspect(root,scene,renderer,mode,rig=None):
    os.chdir(root)
    retained=json.loads(Path("snapshot.json").read_text())
    s=retained["scene"]
    key=retained["object_id"]
    rt=s["extensions"]["ray_tracing"]
    author=rt["authoring"]
    for rows in (s["objects"],author["object_materials"]):
        rows[:]=[o for o in rows if o["object_id"]==key]
        if len(rows)!=1:
            raise ValueError("Inspection requires one authored material and mesh")
    target,size=rig or bounds(s["objects"][0],mode=="stroke")
    def point(x,y,z):
        return vec([a+size*b for a,b in zip(target,(x,y,z))])
    eye=point(.19,-.98,.57)
    rake=mode=="rake"
    zoom={"detail":2.6,"stroke":1.35,"near":2.6,"mid":1.45}.get(mode,.81)
    if mode in ("near","mid","far"):
        # Travel the camera along a fixed ray without moving illumination.
        d={"near":.65,"mid":1.,"far":1.7}[mode]
        eye=point(.19*d,-.98*d,.57*d)
        zoom=1.0
    author["camera_focus_target"]=vec(target)
    sp=rt["spectral_transport_v1"]["surface_path_v1"]
    sp["samples"]=8
    sp["materials"]=[m for m in sp.get("materials",[]) if m["object_id"]==key]
    if not sp["materials"]:
        sp.pop("materials")
        sp.pop("caustics",None)
        sp["max_depth"]=3
    s["lights"]=[]
    for name,pos,power,radius in [
        ("key",(-.94,-.25,.12) if rake else (-.54,-.62,.82),3.5,.065 if rake else .31),
        ("fill",(.61,-.43,.55),.85,.29)]:
        s["lights"].append(dict(light_id=name,light_type="point",transform=dict(position=point(*pos)),
            intensity=power*(.38 if mode=="stroke" else size**2),radius=radius*size,color=vec([1.,.97,.94]),falloff_distance=max(2.,6*size) if mode=="stroke" else 6*size,enabled=True))
    req=dict(schema_version="ray_tracing_agent_render_request_v2",run_id="Inspection",
        scene=dict(runtime_scene_path=str(Path.cwd()/"selected.json")),
        render=dict(integrator_3d="disney_v3_spectral",width=320,height=180),
        inspection=dict(camera_position=eye,camera_look_at=vec(target),camera_zoom=zoom),
        output=dict(root="preview",overwrite=False),resources=dict(max_workers=2))
    Path("selected.json").write_text(json.dumps(s,allow_nan=False))
    Path("request.json").write_text(json.dumps(req,allow_nan=False))
    # Native validation requires canonical project-relative resources.
    base=Path(scene).resolve().parent
    def dependencies(x):
        if isinstance(x,str) and x.startswith("assets/"):
            yield Path(x)
        elif isinstance(x,(dict,list)):
            for v in x.values() if isinstance(x,dict) else x:
                yield from dependencies(v)
    paths=set(dependencies(s))
    total=0
    Path("assets").mkdir()
    for path in paths:
        src=(base/path).resolve(strict=True)
        if ".." in path.parts or not src.is_relative_to(base/"assets") or not src.is_file():
            raise ValueError("Unsupported asset path")
        total+=src.stat().st_size
        if total>256*1024**2:
            raise ValueError("Selection exceeds staging budget")
        path.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,path)
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as cache:
        env=dict(os.environ,OPTIC_SURFACE_CACHE_MIB="128",RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=cache,
                 RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT=cache)
        for output,args in (("check.json",[]),("result.json",["--render"])):
            subprocess.run([renderer,"--request","request.json",*args,"--summary",output,"--summary-file-only"],
                           check=True,env=env,timeout=150)
            result=json.loads(Path(output).read_text())
            if not result["prepared_frame"]:
                raise RuntimeError("V3 preparation failed")
        st=result["spectral_transport"]
        if st["status"]!="completed" or st["requested_samples_per_pixel"]!=8:
            raise RuntimeError("V3 sampling incomplete")

    denoise=os.environ.get("OPTIC_INSPECTION_OIDN")
    if denoise:
        try:
            subprocess.run([sys.executable,denoise,"preview/frames/frame_0000.bmp","filtered.bmp"],
                           check=True,timeout=25)
            Path("filtered.bmp").rename("oidn.bmp")
        except (OSError,subprocess.SubprocessError):
            print("OIDN unavailable, preserving raw view")
    shutil.rmtree("assets")
    Path("snapshot.json").unlink()

def study(root,scene,renderer,mode):
    root=Path(root).resolve()
    scene=Path(scene).resolve()
    if mode not in ("compare","series"):
        return inspect(root,scene,renderer,mode)
    retained=json.loads((root/"snapshot.json").read_text())
    key=retained["object_id"]
    current=retained["scene"]
    target=next(o for o in current["objects"] if o["object_id"]==key)
    h=target["extensions"].get("ray_tracing",{}).get("surface_sampling",{}).get("history_v1",{})
    focus="stroke" if "trace_radius" in h else "detail"
    rig=bounds(target,focus=="stroke")
    if mode=="compare":
        cases=[("saved",json.loads(scene.read_text()),focus),("edited",current,focus)]
    else:
        rig=bounds(target)
        cases=[(k,current,k) for k in ("far","mid","near")]
    paths=[]
    for name,doc,view in cases:
        folder=root/name
        folder.mkdir()
        (folder/"snapshot.json").write_text(json.dumps(dict(scene=doc,object_id=key)))
        inspect(folder,scene,renderer,view,rig)
        paths.append(folder)
    # Preserve both inputs even if image joining fails.
    os.chdir(root)
    (root/"preview/frames").mkdir(parents=True)
    for file in ("preview/frames/frame_0000.bmp","oidn.bmp"):
        if all((folder/file).exists() for folder in paths):
            args=[arg for folder in paths for arg in ("-i",str(folder/file))]
            subprocess.run(["ffmpeg","-v","error",*args,"-filter_complex",f"hstack=inputs={len(paths)}",
                            "-frames:v","1",file],check=True,timeout=20)
    (root/"snapshot.json").unlink()

if __name__=="__main__":
    with open(Path(sys.argv[1])/"inspection.log","x") as log:
        os.dup2(log.fileno(),1)
        os.dup2(log.fileno(),2)
        study(*sys.argv[1:])
