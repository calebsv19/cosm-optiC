"""Check saved rest data against a source mesh and exercise resolved V3 scene files.

Usage: test_weather_anchors.py original_scene baked_scene renderer
"""
from pathlib import Path
import sys
import json
import tempfile
import subprocess
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_weather_bake import mask, coverage_node, xyz


def check(original, baked, renderer):
    scene=json.loads(baked.read_text())
    obj=scene['objects'][1]
    graph=scene['extensions']['ray_tracing']['authoring']['object_materials'][1]['surface_graph']
    rest=obj['extensions']['ray_tracing']['rest_surface_v1']
    rel=obj['extensions']['line_drawing']['runtime_mesh_path']
    src=json.loads((original.parent/rel).read_text())['mesh']
    vertices=np.array([xyz(v) for v in src['vertices']])
    faces=np.array([[t[k] for k in 'abc'] for t in src['triangles']])
    stored=np.array(rest['positions'])
    assert np.array_equal(stored,vertices)
    p=np.array(rest['origin_m'])
    for port in ('pits','crust'):
        node=coverage_node(graph,port)
        for label,coords,reference in [('vertex',stored,vertices),
              ('interior',np.einsum('ijk,j->ik',stored[faces[::29]],[.2,.3,.5]),
               vertices[faces[::29,0]]*.2+vertices[faces[::29,1]]*.3+vertices[faces[::29,2]]*.5)]:
            error=np.abs(mask(coords+p,node)-mask(reference+p,node)).max()
            print(port,label,len(coords),'max error',error)
            assert error<1e-5
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder)
        (root/'assets').symlink_to(baked.parent/'assets')
        request=dict(schema_version='ray_tracing_agent_render_request_v2',
            render=dict(integrator_3d='disney_v3_spectral',width=96,height=72),
            scene=dict(runtime_scene_path='scene.json'),output=dict(root='out',overwrite=True))
        (root/'request.json').write_text(json.dumps(request))
        for stale in (False,True):
            if stale:rest['topology']^=1
            (root/'scene.json').write_text(json.dumps(scene))
            result=subprocess.run([renderer,'--request','request.json','--preflight','--summary',
                'preflight.json','--summary-file-only'],cwd=root,capture_output=True)
            assert (result.returncode>0 if stale else result.returncode==0),result
            if stale:
                assert 'topology mismatch' in (root/'preflight.json').read_text()+result.stderr.decode()
        print('Valid and stale topology checks passed')


if __name__=='__main__':
    check(*[Path(v).resolve() for v in sys.argv[1:]])
