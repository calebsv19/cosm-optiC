"""Compare V3 light evaluation and continuation PDFs to a transformed authored normal."""
import argparse
import json
import math
import tempfile
from pathlib import Path

from test_headless_spectral_native import bench, run, save_profile
from test_headless_spectral_thermal_surface import fixture


def qualify(root, cli):
    request, scene, profile = fixture()
    profile['surface_path_v1'].update(samples=8, max_depth=2)
    # A two-triangle receiver with the same local plane as the thermal fixture.
    plane = scene['objects'][0]
    prim = plane.pop('primitive')
    frame = prim['frame']
    points = [(-.5,-.5),(.5,-.5),(.5,.5),(-.5,.5)]
    vertices = [{k:u*prim['width']*frame['axis_u'][k]+v*prim['height']*frame['axis_v'][k]
                 for k in 'xyz'} for u,v in points]
    bounds = {name:{k:fn(p[k] for p in vertices) for k in 'xyz'}
              for name,fn in [('min', min), ('max', max)]}
    asset = root/'receiver.runtime.json'
    asset.write_text(json.dumps(dict(schema_family='codework_geometry',
        schema_variant='mesh_asset_runtime_v1',schema_version=1,asset_type='solid_mesh',
        asset_id='receiver',source_asset_id='receiver',local_bounds=bounds,
        topology_flags=dict(closed_volume=False,manifold_expected=True),
        mesh=dict(vertex_count=4,vertices=vertices,triangle_count=2,
            triangles=[dict(a=0,b=b,c=c,surface_group_id='surface') for b,c in [(1,2),(2,3)]]),
        surface_groups=[dict(group_id='surface',semantic='surface',triangle_span=dict(start=0,count=2))],
        extensions={})))
    plane.pop('locked_plane',None)
    plane.update(object_type='mesh_asset_instance',dimensional_mode='full_3d',space_mode_intent='3d',
        geometry_ref=dict(kind='mesh_asset',id='receiver',variant='runtime_default'),
        extensions=dict(line_drawing=dict(runtime_mesh_path=str(asset))))
    receiver = scene['objects'][0]
    receiver['transform'].update(scale=bench.v(1, 2, 1), rotation=bench.v(90, 0, 0))
    asset = Path(receiver['extensions']['line_drawing']['runtime_mesh_path'])
    document = json.loads(asset.read_text())
    mesh = document['mesh']
    mesh.update(normal_provenance='source', normal_count=mesh['vertex_count'],
                normals=[bench.v(.8, .6, 0)] * mesh['vertex_count'])
    asset.write_text(json.dumps(document))
    result, _ = run(root, cli, 'authored', request, save_profile(scene, profile))
    events = result['spectral_transport']['path_trace']['events']
    light = next(e for e in events if e['event'] == 'light_sample')
    bounce = next(e for e in events if e['event'] == 'surface')

    # Inverse-transpose scaling gives (.8,.3,0), then rotation maps Y onto Z.
    for event in (light, bounce):
        x, _, z = event['direction']
        cosine = (.8*x + .3*z) / math.hypot(.8, .3)
        assert math.isclose(event['continuation_pdf'], cosine / math.pi, rel_tol=1e-8)
        assert event['geometric_normal'] == [1, 0, 0]
        assert x > 0
    assert math.isclose(light['bsdf_f_cos_or_phase'], .75*light['continuation_pdf'], rel_tol=1e-8)
    print('PASS authored mesh normal, nonuniform scale and rotation, V3 evaluation and sampling PDFs')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='optic-v3-normals-') as directory:
        qualify(Path(directory), args.cli.resolve())
