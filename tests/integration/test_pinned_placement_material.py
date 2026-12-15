"""Re-seal inconsistent rigid, material and address data against the SR13 composition fixture."""
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import shutil
import struct
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from pinned_surface_history import identity
from render_scene_frames import digest
from spectral_scene_inputs import Observations
from test_pinned_graph_history import write


def check(source, pin, tmp):
    reader = Observations(source,pin,digest)
    origins = [reader.frame(i,True)[2] for i in range(10)]
    for i,j in ((4,5),(2,6),(0,7)):
        for key in ('runtime','surface_history','composition'):
            assert origins[i][key]==origins[j][key]
    assert origins[0]['seconds']==origins[1]['seconds'] and origins[0]['runtime']!=origins[1]['runtime']
    assert origins[1]['composition']['poses']==origins[2]['composition']['poses']
    assert origins[1]['surface_history']!=origins[2]['surface_history']
    assert [origins[i]['composition']['poses'][0]['sample_index'] for i in (9,2,8)]==[0,1,2]

    def refused(name, mutate, reason):
        root = tmp/str(len(list(tmp.iterdir())))
        shutil.copytree(source,root)
        report = deepcopy(reader.report)
        if name:
            data = json.loads((root/name).read_bytes())
            mutate(data)
            if name=='poses/recording.json':
                data['revision'] = identity(data['bindings'])
            sha = report['files'][name] = write(root/name,data)
            if name.startswith("request_"):
                report["frames"][1]["request_sha256"] = sha
            if name in ('poses/recording.json','material.json'):
                key = 'placement_pin' if name.startswith('poses/') else 'material_pin'
                report['origin']['composition'][key] = sha
        else:
            mutate(report)
        try:
            Observations(root,write(root/'frames.json',report),digest).frame(1,True)
        except ValueError as exc:
            assert reason in str(exc),exc
        else:
            raise AssertionError(reason)

    refused(None,lambda r:r['origin'].pop('composition'),'composition parents')
    refused(None,lambda r:r['frames'].reverse(),'composition row')
    for bad in ([2,10],[False,5],[1.,5],[1,0]):
        refused('composition.json',lambda a:a[1].update(placement_s=bad),'composition address')
    refused('composition.json',lambda a:a[1].update(placement_s=[1,6]),'exact placement')
    refused('composition.json',lambda a:a[1].update(material_index=True),'composition address')
    refused('composition.json',lambda a:a[1].update(material_index=1),'projection')
    refused('composition.json',lambda a:a[1].update(placement_s=[2,5]),'projection')
    refused('material.json',lambda m:m['observations']['frame_0000.json']['channels'][0]['controls'][0].update(value=1),
            'graph key')
    refused(None,lambda r:r['observations']['composed_0001.json']['poses'][0].update(sample_index=2),'pose metadata')
    refused(None,lambda r:r['observations']['composed_0001.json']['channels'].clear(),'composed observation')
    refused('request_000001.json',lambda q:q['inspection'].update(camera_zoom=1),'join key')
    for k,v in [('clock',[True,0,1,3]),('support','0'*64),('unit','mm'),('hashes',['0'*64]*3)]:
        refused('poses/recording.json',lambda d:d['bindings'][0].update({k:v}),
                dict(clock='clock',support='binding',unit='rigid',hashes='sample hash')[k])
    scene = 'scenes/composed_0001.json'
    refused(scene,lambda s:s['objects'][1]['transform']['position'].update(x=.02),'projection')
    refused(scene,lambda s:s['extensions']['shared_objects'].update(bounds_m={}), 'projection')
    refused(scene,lambda s:s['extensions']['line_drawing']['layout_snapshot']['objects3d'][0]
            ['transform']['rotationDeg'].update(z=42),'projection')

    root = tmp/'scale'
    shutil.copytree(source,root)
    doc = json.loads((root/'poses/recording.json').read_bytes())
    b = doc['bindings'][0]
    path = root/'poses'/b['path']
    data = bytearray(path.read_bytes())
    struct.pack_into('<3d',data,48,*([1.0000000000000002]*3))
    path.write_bytes(data)
    b['hashes'][0] = hashlib.sha256(data[:72]).hexdigest()
    doc['revision'] = identity(doc['bindings'])
    report = deepcopy(reader.report)
    report['files']['poses/'+b['path']] = doc['assets'][b['path']] = digest(path)
    sha = report['files']['poses/recording.json'] = write(root/'poses/recording.json',doc)
    report['origin']['composition']['placement_pin'] = sha
    try:
        Observations(root,write(root/'frames.json',report),digest)
    except ValueError as exc:
        assert 'animated scale' in str(exc),exc
    else:
        raise AssertionError('accepted a one-ULP scale change')
    print('PASS independent clocks, repeated poses, rehashed address, sample, graph, peer, bounds, scale and camera controls')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('--frames-pin',required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.source.resolve(),args.frames_pin,Path(tmp))
