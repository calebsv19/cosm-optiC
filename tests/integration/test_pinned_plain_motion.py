"""Exercise explicit plain writers on the dual-grid plate bake and its camera parent."""
import argparse
from copy import deepcopy
from fractions import Fraction
import json
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from deliver_scene_frames import check_bake, settings
from pinned_surface_history import identity
from render_scene_frames import digest
from spectral_scene_inputs import Observations
from test_pinned_graph_history import write
from test_spectral_scene_inputs import refuse


def check(base,pin,work):
    child = base/'range'
    reader = Observations(child,pin,digest)
    plan = settings(reader,None)
    check_bake(base,reader,plan)
    assert plan['count']==8 and Fraction(plan['rate'])==12
    rows = [reader.frame(i,True)[2] for i in range(8)]
    for row in rows:
        meta = row['composition']
        assert meta['plain_motion']==[['fixed','mesh','fixed']]
        assert [p['rate'] for p in meta['poses']]==[20,12]
        assert all(Fraction(p['tick'],p['rate'])==Fraction(*meta['placement_s']) for p in meta['poses'])
    for i,j in ((4,5),(1,6),(0,7)):
        assert rows[i]['runtime']==rows[j]['runtime']

    def read(path):
        return json.loads(path.read_bytes())

    bake = work/'bake'
    bake.mkdir()
    shutil.copyfile(base/'receipt.json',bake/'receipt.json')
    for update in [dict(profile='unknown'),dict(profile='placement_material/v1'),dict(plain_motion=[]),
                   dict(plain_motion=[['fixed','mesh','swivel']])]:
        write(bake/'plan.json',dict(read(base/'plan.json'),**update))
        refuse(lambda:check_bake(bake,reader,plan),'composition profile')
    stale = deepcopy(reader.report)
    stale['origin']['composition']['plain_motion'] = []
    refuse(lambda:Observations(child,write(work/'dummy',stale),digest),'wrong frame report pin')
    copy = work/'copy'
    shutil.copytree(child,copy)
    refuse(lambda:Observations(copy,write(copy/'frames.json',stale),digest),'composition parent')

    # Reconstruct the sealed placement parent independently of the sampled camera.
    parent = read(child/'parent.json')
    root = work/'parent'
    root.mkdir()
    for name,sha in parent['files'].items():
        src = child/'parent'/name if name.startswith('request_') else child/name
        (root/name).parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,root/name)
        assert digest(root/name)==sha
    original = write(root/'frames.json',parent)
    assert original==reader.report['files']['parent.json']
    direct = Observations(root,original,digest)
    assert all(direct.frame(i,True)[2]['composition']==row['composition'] for i,row in enumerate(rows))

    def invalid(reason,change,name=None):
        with tempfile.TemporaryDirectory(dir=work) as d:
            out = Path(d)/'range'
            shutil.copytree(root,out)
            report = deepcopy(parent)
            tag = report['origin']['composition']
            if name:
                doc = read(out/name)
                change(doc)
                if name=='poses/recording.json':
                    doc['revision'] = identity(doc['bindings'])
                sha = report['files'][name] = write(out/name,doc)
                if name=='poses/recording.json':
                    tag['placement_pin'] = sha
                if name.startswith('scenes/'):
                    report['observations'][Path(name).name]['runtime'] = sha
            else:
                change(tag)
            seal = write(out/'frames.json',report)
            refuse(lambda:Observations(out,seal,digest),reason)

    invalid('composition parents',lambda tag:tag.pop('plain_motion'))
    invalid('composition parents',lambda tag:tag.update(profile='placement_material/v1'))
    def downgrade(tag):
        tag.pop('plain_motion')
        tag['profile'] = 'placement_material/v1'
    invalid('wrong placement binding',downgrade)
    for value in ([],None,[['fixed','mesh']],[['fixed',False,'fixed']]):
        invalid('sorted plain',lambda tag:tag.update(plain_motion=value))
    for value in ([['swivel','mesh','swivel']],[['fixed','mesh','swivel']],[['fixed','mesh','fixed']]*2):
        invalid('plain motion member',lambda tag:tag.update(plain_motion=value))
    invalid('wrong placement binding',lambda doc:doc['bindings'][0]['target'].__setitem__(1,'stale'),
            'poses/recording.json')
    invalid('missing plain motion writer',lambda doc:doc['bindings'].pop(0),'poses/recording.json')
    invalid('wrong placement binding',lambda doc:doc['bindings'].append(doc['bindings'][0]),'poses/recording.json')
    for time in ([1,4],[1,6]):
        invalid('exact placement',lambda data:data[1].update(placement_s=time),'composition.json')
    def material(doc):
        rows = doc['extensions']['ray_tracing']['authoring']['object_materials']
        next(r for r in rows if r['object_id']=='fixed')['roughness'] = .1
    invalid('wrong rigid projection',material,'scenes/'+parent['frames'][1]['observation'])
    print('PASS moving plain peer, separate clocks, camera parent, rehashed profile, writer, grid and material controls')


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('bake',type=Path)
    parser.add_argument('--frames-pin',required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        check(args.bake.resolve(),args.frames_pin,Path(folder))
