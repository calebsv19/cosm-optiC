"""Independent original-request isolation and presentation identity regressions."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import os
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO/'tools'))
from pinned_material_shots import material_shots
from pinned_surface_history import identity
from render_scene_frames import digest
from spectral_room_testbench import plane, scene_root, v


def save(path, doc):
    path.write_text(json.dumps(doc, sort_keys=True, separators=(',',':')))
    return digest(path)


def check(tmp, cli):
    source = tmp/'source'
    source.mkdir()
    scene = scene_root([plane('panel',(0,0,0),(1,0,0),(0,1,0),(0,0,1),2,2)])
    sha = save(source/'panel.json', scene)
    view = dict(camera_position=v(0,-1,1), camera_look_at=v(0,0,0), camera_zoom=1.2)
    req = dict(schema_version='ray_tracing_agent_render_request_v1',run_id='native_original',
               scene=dict(runtime_scene_path='panel.json'),inspection=view,resources=dict(max_workers=1),
               render=dict(integrator_3d='disney_v2',width=80,height=48,start_frame=0,frame_count=1,
                           normalized_t=0,temporal_frames=1,denoise_enabled=False),
               output=dict(root='output_000000',overwrite=False),
               progress=dict(summary_path='summary_000000.json',progress_path='progress_000000.json'))
    name = 'request_000000.json'
    request = save(source/name,req)
    row = dict(index=0, request=name, request_sha256=request, camera=identity(view), observation='panel.json')
    report = dict(files={name:request,'panel.json':sha},frames=[row],
                  observations={'panel.json':dict(runtime=sha,seconds=[0,1],objects={})})
    pin = save(source/'frames.json',report)
    env = os.environ.copy()
    env.pop('RAY_TRACING_PROGRAM_ROOT',None)

    def run(folder, *extra, error=None):
        out = tmp/folder
        cwd = tmp/(folder+'-cwd')
        (cwd/'config').mkdir(parents=True)
        save(cwd/'config/animation_config.json',dict(note='private-canary',forwardDecay=len(folder)))
        p = subprocess.run([sys.executable,'-B',REPO/'tools/replay_scene_frames.py',source,
                            '--frames-pin',pin,'--cli',cli,'--out',out,'--indices','0',
                            '--probe-pixel','10','12',*extra],env=env,cwd=cwd,capture_output=True,timeout=60)
        if error:
            assert p.returncode and error in p.stderr and not out.exists(),p.stderr
            return
        assert p.returncode==0,(p.stderr,p.stdout)
        result = json.loads((out/'replay.json').read_bytes())
        assert (out/name).read_bytes()==(source/name).read_bytes() and digest(out/'frames.json')==pin
        assert result['frames'][0]['run_id']==req['run_id']
        assert digest(out/'output_000000/frames/frame_0000.bmp')==result['frames'][0]['image_sha256']
        log = (out/'native0.log').read_text()
        hits = [json.loads(line[12:]) for line in log.splitlines() if line.startswith('PIXEL_PROBE ')]
        assert [h['placement_id'] for h in hits]==['panel','panel']
        assert 'private-canary' not in log and not (out/'config').exists()
        return result
    first = run('east','--probe-pixel','20','12')
    second = run('westbound','--probe-pixel','20','12','--context-pin',first['render_context']['digest'])
    for key in ('image_sha256','log_sha256'):
        assert first['frames'][0][key]==second['frames'][0][key]
    run('bad','--context-pin','0'*64,error=b'wrong render context pin')
    run('outside','--probe-pixel','80','0',error=b'outside source film')
    run('repeat','--probe-pixel','10','12',error=b'distinct native probes')
    req['output']['root']='../outside'
    row['request_sha256']=report['files'][name]=save(source/name,req)
    pin=save(source/'frames.json',report)
    run('unsafe',error=b'original local request')
    assert set(p.name for p in source.iterdir())=={name,'panel.json','frames.json'}
    print('PASS exact request, two probes, cwd isolation, digest, bounds and unsafe output refusals')


def shots(path):
    report = json.loads((path/'frames.json').read_bytes())
    assert material_shots(report)
    for field,value in [('camera_s',[999,1]),('pts_s',[999,1]),('simulation_s',[999,1]),
                        ('shot_offset',999),('sample_sha256','bad')]:
        changed = deepcopy(report)
        changed['presentation']['frames'][1][field] = value
        try:
            material_shots(changed)
        except ValueError:
            continue
        raise AssertionError(field)
    print('PASS shot offset, sample identity and three independent clocks')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--cli',required=True,type=Path)
    p.add_argument('--shots',type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        check(Path(folder),args.cli.resolve())
    if args.shots:
        shots(args.shots)
