"""Plain sibling controls on a pinned two-plate composition."""
import argparse
from copy import deepcopy
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from pinned_graph_history import check_mesh_assignments, layout, one, verify_edit
from render_scene_frames import digest
from spectral_scene_inputs import Observations, read_strict


def refused(fn,*args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError('accepted a changed or ambiguous peer')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--frames-pin',required=True)
    args = parser.parse_args()
    obs = Observations(args.root,args.frames_pin,digest)
    for i in range(len(obs.report['frames'])):
        obs.frame(i,rgb=True)

    def read(name):
        return read_strict(obs.path(name).read_bytes())

    source = read('scenes/source.json')
    report = read('material.json')
    history = read('graph_keys.json'),source
    check_mesh_assignments(source)
    for key in ('fixed','swivel'):
        for alias in ('objectGraph','graphBindings','namedGraph'):
            trial = deepcopy(source)
            mesh = one(layout(trial)['objects3d'],'persistentId',key)['meshAssetInstance']
            mesh[alias] = ''
            refused(check_mesh_assignments,trial)
    for field in ('surface_sampling','surface_mapping'):
        trial = deepcopy(source)
        one(trial['objects'],'object_id','fixed')['extensions']['ray_tracing'] = {field:{}}
        refused(check_mesh_assignments,trial)
    for i,row in enumerate(report['frames']):
        name = row['observation']
        scene = read('scenes/'+name)
        params = report['observations'][name],i,row,history,read('material/'+row['request'])
        verify_edit(scene,*params)
        peer = one(scene['objects'],'object_id','fixed')
        assert peer == one(source['objects'],'object_id','fixed')
        peer['geometry_ref']['sha256'] = '0'*64
        refused(verify_edit,scene,*params)
        refused(check_mesh_assignments,scene)
        trial = read('scenes/'+name)
        rows = trial['extensions']['ray_tracing']['authoring']['object_materials']
        one(rows,'object_id','fixed')['roughness'] = 0.123
        refused(verify_edit,trial,*params)
    print('PASS plain peer binding, geometry, material, aliases and partial sampling')


if __name__=='__main__':
    main()
