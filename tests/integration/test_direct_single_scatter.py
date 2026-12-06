"""One-pixel closed-form radiance and shadow tests through the ordinary V3 request."""
import argparse
import copy
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile


def qualify(cli, root):
    repo = Path(__file__).resolve().parents[2]
    fixture = repo / 'tests/fixtures/spectral_volume'
    (root / 'config').symlink_to(repo / 'config', target_is_directory=True)
    (root / 'data/runtime/videos').mkdir(parents=True)
    q = json.loads((fixture / 'request.json').read_text())
    scene = json.loads((fixture / 'scene_runtime.json').read_text())
    q['scene']['runtime_scene_path'] = 'scene.json'
    q['output'].update(root='render', overwrite=True)
    q['render'].update(width=1, height=1)
    q['inspection'].update(camera_position=dict(x=.875, y=0, z=0),
                           camera_look_at=dict(x=.5, y=0, z=0))
    q['spectral']['surface_map'].update(photons_per_source=256)
    lamp = q['spectral']['surface_map']['sources'][0]
    lamp.update(origin_m=[0, 0, 0], direction=[1, 0, 0], aperture_m=.1875, lines=[[550, 1]])
    volume = dict(kind='vf3d_density', frame_index=0, source_path='density.vf3d',
                  mie_phase_path='phase.txt', cell_m=.0625, direct_single_scatter=True,
                  sigma_a_per_m=[[380, 1], [780, 1]], sigma_s_per_m=[[380, 2], [780, 2]])
    q['spectral']['participating_volume_v1'] = volume
    # Four cells along the shared light/view axis span exactly 0.25 m.
    header = struct.pack('<5I4xdQd7fI3I4x', 0x56463344, 1, 4, 4, 4, 0, 0, .1,
                         .25, -.125, -.125, .0625, 0, 0, 1, 0, 0, 0, 0)
    (root / 'density.vf3d').write_bytes(header + struct.pack('<64f', *([1.] * 64)) + bytes(64 * 17))
    isotropic = ' '.join([str(1 / (4 * math.pi))] * 3)
    (root / 'phase.txt').write_text(f'optic_mie_phase_v1 2 3\n380 {isotropic}\n780 {isotropic}\n')
    def run(success=True):
        (root / 'scene.json').write_text(json.dumps(scene))
        (root / 'request.json').write_text(json.dumps(q))
        proc = subprocess.run([cli, '--request', root / 'request.json', '--summary', root / 'summary.json',
                               '--summary-file-only', '--render' if success else '--preflight'],
                              cwd=root, capture_output=True)
        assert (proc.returncode == 0) == success, proc.stderr
        if success:
            return json.loads((root / 'summary.json').read_text())['spectral_volume']
    result = run()
    band = result['bands'][0]
    assert result['direct_single_scatter']
    expected = 1 / (math.pi * lamp['aperture_m']**2) * 2 * .25 * math.exp(-3 * .25) / (4 * math.pi)
    assert math.isclose(band['center_single_radiance'], expected, rel_tol=1e-8), (band, expected)
    volume['cell_m'] /= 2
    assert run()['bands'][0]['center_single_radiance'] == band['center_single_radiance']
    volume['direct_single_scatter'] = False
    legacy = run()['bands'][0]
    for key in ('first_scatter_w', 'higher_scatter_w', 'absorbed_w', 'escaped_w', 'receiver_w'):
        assert legacy[key] == band[key], key
    volume['direct_single_scatter'] = True
    for estimator in ('continuous', 'adaptive'):
        volume['reconstruction'] = estimator
        result = run()['bands'][0]
        assert math.isclose(result['center_single_radiance'], expected, rel_tol=1e-8)
        assert result['higher_scatter_w'] == legacy['higher_scatter_w']
        assert result['center_multiple_radiance'] > 0
    volume['reconstruction_cell_m'] = .75 * volume['cell_m']
    assert run()['bands'][0]['center_multiple_radiance'] > 0
    del volume['reconstruction_cell_m']
    # A trilinear gradient, viewed off grid nodes from either end of its axis.
    values = [1 + .125*x + .25*y + .0625*z for z in range(4) for y in range(4) for x in range(4)]
    (root / 'density.vf3d').write_bytes(header + struct.pack('<64f', *values) + bytes(64*17))
    h = .0625
    y, z = .03125, .015625
    base = 1 + .25*(y+.125)/h + .0625*(z+.125)/h
    column = h*(4*base + .125*7.5)
    reference = 2*column*math.exp(-3*column)/(4*math.pi**2*lamp['aperture_m']**2)
    for light_x, camera_x, dx in [(0, .875, 1), (.875, 0, -1)]:
        lamp.update(origin_m=[light_x,y,z], direction=[dx,0,0])
        q['inspection'].update(camera_position=dict(x=camera_x,y=y,z=z), camera_look_at=dict(x=.36,y=y,z=z))
        measured = run()['bands'][0]['center_single_radiance']
        assert math.isclose(measured, reference, rel_tol=1e-8), (measured,reference)
    (root / 'density.vf3d').write_bytes(header + struct.pack('<64f', *([1.] * 64)) + bytes(64*17))
    lamp.update(origin_m=[0,0,0], direction=[1,0,0])
    q['inspection'].update(camera_position=dict(x=.875,y=0,z=0), camera_look_at=dict(x=.5,y=0,z=0))
    # Same opaque plane, placed between lamp and medium and then between camera and medium.
    plane = copy.deepcopy(scene['objects'][0])
    plane['object_id'] = 'opaque'
    scene['objects'].append(plane)
    for x in (.1875, .375, .625):
        plane['transform']['position']['x'] = plane['primitive']['frame']['origin']['x'] = x
        blocked = run()['bands'][0]
        assert blocked['center_single_radiance'] == 0
        assert blocked['center_multiple_radiance'] == 0
    lamp['angular_radius_deg'] = 1
    run(False)
    print('PASS direct single scattering: analytic slab, grid, forward ledger, shadows and profile refusal')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        qualify(args.cli.resolve(), Path(tmp))
