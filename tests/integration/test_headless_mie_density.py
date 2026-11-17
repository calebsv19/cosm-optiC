"""Qualify Mie VF3D admission against the existing homogeneous-box transport."""
from copy import deepcopy
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import argparse

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--cli', type=Path, required=True)
parser.add_argument('--phase', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
binary, table, root = (p.resolve() for p in (args.cli, args.phase, args.output))
root.mkdir()
table_bytes=table.read_bytes()
repo = Path(__file__).resolve().parents[2]
fixture = repo / 'tests/fixtures/spectral_volume'
req = json.loads((fixture/'request.json').read_text())
scene_object = json.loads((fixture/'scene_runtime.json').read_text())
receiver = scene_object['objects'][0]
receiver['transform']['position']['x'] = -2.
receiver['primitive']['frame']['origin']['x'] = -2.
scene = json.dumps(scene_object).encode()
req['inspection'] = dict(camera_zoom=.8, camera_position=dict(x=.04,y=0,z=-.015510799774),
    camera_look_at=dict(x=.04+math.cos(math.radians(39.7)),y=0,z=-.015510799774+math.sin(math.radians(39.7))))
req['render'].update(denoise_enabled=False, temporal_frames=1, frame_count=1)
req['spectral']['exposure'] = 400.
req['spectral']['surface_map']['sources'] = [dict(origin_m=[.05,0,.03125],
    direction=[1,0,0],aperture_m=.06,spectrum=dict(type='blackbody',kelvin=5778,visible_watts=1))]
req['scene']['runtime_scene_path']='scene_runtime.json'
(root/'config').symlink_to(repo/'config',target_is_directory=True)
(root/'data/runtime/videos').mkdir(parents=True)
q=req
q['render'].update(width=161,height=91)
q['spectral']['surface_map'].update(photons_per_source=131072,bins=64)
volume=q['spectral']['participating_volume_v1']
# Cubic grid matches box bounds exactly in binary32.
lo=[.0625,-.03125,0.]
spacing=.015625
dims=[4,4,4]
hi=[x+n*spacing for x,n in zip(lo,dims)]
volume.update(bounds_min_m=lo,bounds_max_m=hi,cell_m=spacing,mie_phase_path='phase.txt')
volume.pop('g',None)
# Controlled coefficients and unchanged Mie phase. Keep optical depth low.
volume['sigma_s_per_m']=[[380,.5],[780,.5]]
volume['sigma_a_per_m']=[[380,0],[780,0]]
raw=struct.pack('<5I4xdQd7fI3I4x',0x56463344,1,*dims,0.,0,.1,*lo,spacing,0,0,1,0,0,0,0)
raw+=struct.pack('<64f',*([1.]*64))+bytes(64*17)
(root/'density.vf3d').write_bytes(raw)
(root/'phase.txt').write_bytes(table_bytes)
(root/'scene_runtime.json').write_bytes(scene)


def run(name, request, success=True):
    request=deepcopy(request)
    request['output']['root']=name
    (root/f'{name}.json').write_text(json.dumps(request))
    r=subprocess.run([str(binary),'--request',str(root/f'{name}.json'),
        '--summary',str(root/f'{name}-summary.json'),'--summary-file-only',
        '--render' if success else '--preflight'],cwd=root,capture_output=True,text=True,timeout=180)
    if success:
        assert r.returncode==0,(name,r.stdout,r.stderr)
        return json.loads((root/f'{name}-summary.json').read_text())
    assert r.returncode!=0,(name,r.stdout,r.stderr)


box=run('box',q)
grid=deepcopy(q)
v=grid['spectral']['participating_volume_v1']
v.pop('bounds_min_m');v.pop('bounds_max_m')
v.update(kind='vf3d_density',source_path='density.vf3d',frame_index=0)
vf=run('grid',grid)
def rgb(name):
    return subprocess.check_output(['ffmpeg','-v','error','-i',str(root/name/'frames/frame_0000.bmp'),
                                    '-f','rawvideo','-pix_fmt','rgb24','-'])
a,b=rgb('box'),rgb('grid')
assert max(a)>0 and max(b)>0
max_error=max(abs(x-y) for x,y in zip(a,b))
assert max_error<=1,max_error
for x,y in zip(box['spectral_volume']['bands'],vf['spectral_volume']['bands']):
    for key in ('first_scatter_w','higher_scatter_w','escaped_w','center_single_radiance'):
        assert math.isclose(x[key],y[key],abs_tol=1e-12), (key,x[key],y[key])
bad=deepcopy(grid)
bad['spectral']['participating_volume_v1']['reconstruction']='continuous'
run('unsupported',bad,False)
bad=deepcopy(grid)
bad['spectral']['participating_volume_v1']['frame_index']=7
run('wrong-frame',bad,False)
bad=deepcopy(grid)
bad['spectral']['participating_volume_v1']['g']=0
run('duplicate-phase',bad,False)
bad=deepcopy(grid)
bad['spectral']['participating_volume_v1'].update(kind='water_heightfield')
run('unsupported-water',bad,False)
result=dict(max_rgb_code_error=max_error,band_ledgers=64,refusals=4,
            box_rgb_sha256=hashlib.sha256(a).hexdigest(),grid_rgb_sha256=hashlib.sha256(b).hexdigest())
(root/'results.json').write_text(json.dumps(result,indent=2))
print(json.dumps(result))
