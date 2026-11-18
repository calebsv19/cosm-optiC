"""Independent native stills for swept illumination in fixed homogeneous fog."""
import argparse
import json
from pathlib import Path
import tempfile

from test_headless_shutter_optics import exact_reference, glass_scene, moment, profile, q


def run(root, binary):
    scene, motions = glass_scene(move_receiver=False)
    profile(scene)["medium"] = {
        "bounds_min_m": [-.65,-.38,.03], "bounds_max_m": [.65,.40,.17],
        "sigma_a_per_m": [[380,.07],[780,.07]], "sigma_s_per_m": [[380,.8],[780,.8]],
        "g": .13, "caustic_cell_m": .035,
    }
    _, receipt, integrated, stills = exact_reference(root, binary,"swept-beam",scene,motions,
                                                     q(4,32),glass=True)
    assert receipt["photon_map_builds"] == 4
    assert len({r["map_key"] for r in receipt["smooth_glass_readouts"]}) == 4
    volume = moment(integrated,3)
    mapped = moment(integrated,6)
    surface = moment(integrated,4)
    assert 0 < mapped[0] < volume[0] and surface[0] > 0
    slices = [moment(frame[1],6) for frame in stills]
    assert all(x[0] > 0 for x in slices)
    assert abs(slices[0][1]-slices[-1][1]) > 4
    result = {"maps": 4, "independent_linear_exact": True,
              "volume_y_centroid_width": volume, "mapped_y_centroid_width": mapped,
              "surface_y_centroid_width": surface, "separate_beam_slices": slices}
    (root/"verification.json").write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result,indent=2))


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli",type=Path,required=True)
    parser.add_argument("--out",type=Path)
    args=parser.parse_args()
    if args.out:
        args.out.mkdir()
        run(args.out.resolve(),args.cli.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="optic-shutter-homogeneous-") as temporary:
            run(Path(temporary),args.cli.resolve())
