"""Explicit existing material slots, visible native assignments and stale refusal."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from fractions import Fraction

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO/'tools'))
from render_range_receipt import validated_range
from render_scene_frames import digest
from spectral_room_testbench import plane, scene_root, v
from test_pinned_rgb_range import write


def check(tmp, cli):
    source = tmp/'poses'
    source.mkdir()
    scene = scene_root([plane(name,(x,0,0),(1,0,0),(0,0,1),(0,-1,0),.65,.8)
                        for name,x in [('a',-.4), ('b',.4)]])
    rows = [dict(object_id='a',material_id=6),dict(object_id='b',material_id=7)]
    scene['extensions'] = dict(ray_tracing=dict(authoring=dict(object_materials=rows)))
    camera = dict(camera_position=v(0,-1.6,0),camera_look_at=v(0,0,0),camera_zoom=1.4)
    q = dict(schema_version='ray_tracing_agent_render_request_v1', scene=dict(runtime_scene_path='scene.json'),
             render=dict(integrator_3d='direct_light'),inspection=dict(camera,ambient_strength=.8,
             environment_light_mode='ambient'))
    request = write(source/'request.json',q)
    view = write(tmp/'camera.json',camera)

    def seal():
        sha = write(source/'scene.json',scene)
        return write(source/'frames.json',dict(files={'scene.json':sha,'request.json':request},
            observations=dict(shot=dict(runtime=sha,seconds=[0,1])),
            frames=[dict(index=0,observation='shot',request='request.json',request_sha256=request,camera=view)]))

    files = ['private-scarlet.json', 'private-mint.json']
    configs = []
    for i in range(2):
        folder = tmp/f'config{i}'
        configs.append(folder)
        shutil.copytree(REPO/'config/materials',folder/'materials')
        for key in ('animation','scene'):
            shutil.copy(REPO/f'config/{key}_config.json',folder)
        for j in ([0,1] if i==0 else [1,0]):
            # Display text can repeat. It does not determine native IDs.
            write(folder/'materials'/files[j], dict(name='private-canary', roughness=.95,
                  base_color=[[1,.01,.01],[.01,1,.01]][j]))

    def flags(a,b):
        return ['--material-slot','6',a,'--material-slot','7',b]

    def run(name, order, *, folder=configs[0], failure=None, probe=False):
        dst = tmp/name
        cmd = [sys.executable,'-B',REPO/'tools'/('preflight_scene_modes.py' if probe else 'render_scene_frames.py'),
               source,'--cli',cli,'--frames-pin',seal(),'--defaults-dir',folder,'--out',dst,'--size','128','80',
               *order, *(['--modes','direct_light'] if probe else ['--mode','direct_light','--render'])]
        p = subprocess.run(cmd, capture_output=True, timeout=60)
        if failure:
            assert p.returncode and failure in p.stderr.decode() and not (dst/'range.json').exists(), p.stderr
            return
        assert p.returncode==0,(p.stdout,p.stderr)
        if probe:
            return json.loads((dst/'modes.json').read_text())['render_context']['digest']
        proof = validated_range(dst, Fraction(24))
        assert 'private-' not in json.dumps(proof)
        summary = json.loads((dst/'render_0.json').read_text())
        audit = summary['object_audit']
        assert [(a['object_id'],a['material_id']) for a in audit] == [('a',6),('b',7)],audit
        assert all(a['primary_hit_pixels']>0 for a in audit)
        bmp = (dst/'output_0/frames/frame_0000.bmp').read_bytes()
        offset = int.from_bytes(bmp[10:14], 'little')
        def color(x):
            start = offset+4*(128*40+x)
            return list(bmp[start:start+3][::-1])
        return proof['inputs']['render_context']['digest'], digest(dst/'output_0/frames/frame_0000.bmp'), color(39),color(89)

    order = flags(*files)
    first = run('first',order)
    assert first == run('reordered',order,folder=configs[1])
    assert first[0] == run('probe',order,probe=True)
    swapped = run('swapped',flags(*reversed(files)))
    print('native slot controls',first,swapped)
    assert first[0]!=swapped[0] and first[1]!=swapped[1]
    for red,green in (first[3:1:-1],swapped[2:]):
        assert red[0]>red[1]+40 and green[1]>green[0]+40
    run('unordered',[],failure='supply --material-slot')
    run('duplicate',flags(files[0],files[0]),failure='supply --material-slot')
    run('collision',order+['--material-slot','7',files[0]],failure='unique decimal')
    rows.append(rows[0])
    run('multiple',order,failure='duplicate material')
    rows.pop()
    rows[0]['material_id']=8
    run('missing',order,failure='unavailable native')
    rows[0]['material_id']=6
    seal()
    file = configs[0]/'materials'/files[0]
    old = file.read_bytes()
    file.write_bytes(old+b' ')
    try:
        validated_range(tmp/'first',Fraction(24))
    except ValueError as exc:
        assert 'defaults changed' in str(exc)
    else:
        raise AssertionError('stale preset accepted')
    write(file,dict(material_id=7))
    run('conflict',order,failure='conflicting preset ID')
    file.unlink()
    run('deleted',order,failure='supply --material-slot')
    # Reach the actual 16-entry MaterialLibrary boundary without changing it.
    file.write_bytes(old)
    full = order[:]
    for slot in range(8,16):
        write(folder/'materials'/f'p{slot}.json',dict(material_id=slot,base_color=[.3,.5,.2]))
        full.extend(['--material-slot',str(slot),f'p{slot}.json'])
    run('capacity',full,folder=folder)
    write(folder/'materials/overflow.json',{})
    run('overflow',full,folder=folder,failure='MAX_MATERIALS')
    print('PASS custom slots, visible colors, creation order, probe, duplicate, missing and stale controls')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli',type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp).resolve(),parser.parse_args().cli.resolve())
