"""Exercise camera-only edits against the sealed moving bracket survey."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from pinned_surface_history import identity
from render_scene_frames import digest
from spectral_scene_inputs import Observations, check_camera
from test_pinned_graph_history import write


def check(root,pin,tmp):
    reader = Observations(root,pin,digest)
    assert reader.dimensions(None,tmp)==[384,216]
    _,camera,origin = reader.frame(34,True)
    shot = origin['presentation']
    assert shot['frame']==34 and shot['pts_s']==[17,12] and shot['camera_s']==[7,6]
    assert origin['seconds']==shot['simulation_s']==[7,20]
    assert shot['placement_s']==origin['composition']['placement_s']==[1,3]
    assert origin['composition']['poses'][0]['tick']==80
    assert origin['camera_source']['pin']==reader.report['presentation']['cameras'][shot['camera_id']]['pin']
    try:
        check_camera({'evaluated_camera':dict(fov_y=44)},camera,composition_shots=reader.composition_shots)
    except ValueError as exc:
        assert 'base FOV' in str(exc)
    else:
        raise AssertionError('wrong evaluated FOV')
    try:
        reader.dimensions([512,288],tmp)
    except ValueError as exc:
        assert 'dimensions' in str(exc)
    else:
        raise AssertionError('wrong sealed film')

    def refused(reason,mutate):
        with tempfile.TemporaryDirectory(dir=tmp) as work:
            out = Path(work)/'copy'
            shutil.copytree(root,out)
            report = deepcopy(reader.report)
            timeline = report['presentation']
            mutate(report,timeline['frames'],out)
            try:
                Observations(out,write(out/'frames.json',report),digest).frame(34,True)
            except ValueError as exc:
                assert reason in str(exc),exc
            else:
                raise AssertionError(reason)

    def alter_request(r,rows,out):
        row = r['frames'][34]
        name = row['request']
        request = json.loads((out/name).read_bytes())
        request['inspection']['ambient_strength'] = 0
        row['request_sha256'] = r['files'][name] = write(out/name,request)

    def alter_camera(r,rows,out):
        meta = r['presentation']['cameras'][rows[0]['camera_id']]
        name = 'cameras/'+meta['pin']+'.json'
        doc = json.loads((out/name).read_bytes())
        sample = next(s for s in doc['frames'] if s['index']==rows[0]['camera_sample'])
        sample['up']['x'] *= -1
        rows[0]['sample_sha256'] = identity(sample)
        meta['pin'] = identity(doc)
        r['files'].pop(name)
        name = 'cameras/'+meta['pin']+'.json'
        r['files'][name] = write(out/name,doc)

    refused('composition parent',lambda r,*_:r['observations'].clear())
    refused('source pin',lambda r,*_:r['origin']['composition_shots'].update(source_pin='0'*64))
    refused('wrong state clocks',lambda r,f,_:f[34].update(placement_s=[2,6]))
    refused('presentation time',lambda r,f,_:f[34].update(simulation_s=[1,3]))
    refused('presentation time',lambda r,f,_:f[34].update(pts_s=[7,6]))
    refused('presentation clock',lambda r,f,_:f[34].update(camera_s=[True,6]))
    refused('camera address',lambda r,f,_:f[34].update(camera_sample=29))
    refused('camera sample',lambda r,f,_:f[34].update(sample_sha256='0'*64))
    refused('inconsistent shot',lambda r,f,_:f[34].update(shot_offset=0))
    refused('frame binding',lambda r,*_:r['frames'][0].update(camera='0'*64))
    refused('modified parent request',alter_request)
    refused('camera roll',alter_camera)
    print('PASS four clocks, cuts, held samples, stale pins, rehashed roll and lighting, FOV and resolution')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('--frames-pin',required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.source.resolve(),args.frames_pin,Path(tmp))
