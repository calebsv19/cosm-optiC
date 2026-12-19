"""Native lens section edits, measured field spots and Live View replay."""
import argparse
import json
import math
from pathlib import Path

import test_editor_modeled_lenses as modeled
import test_headless_spectral_shutter as shutter


def measurements(log):
    rows = {}
    for line in log.splitlines():
        if "BENCH " in line:
            name, *values = line.split("BENCH ")[-1].split()
            rows[name] = tuple(map(float, values))
    return rows


def check(editor, folder, scene_path):
    # Native 33 x 33 bench, 546 nm, 600 mm conjugate, 28 mm square pupil.
    for name, reference in (
            ("original", (134.72067138, 182.49220203, .102115028, 4.36357483, 1089, 1041)),
            ("solar", (135.02092655, 200.14392198, .026343103, .099261192, 1089, 1089))):
        root = folder / name
        mode = "live-design-" + name
        if scene_path:
            scene = json.loads(scene_path.read_text())
        else:
            scene = shutter.scene()
            scene["extensions"]["ray_tracing"]["authoring"]["camera_rig"]["cameras"][0]["position"] = [0, -.6, 0]
            scene["objects"] = [
                shutter.plane(key, (x, y, z), (1, 0, 0), (0, 0, 1), (0, -1, 0), .13, .09)
                for key, x, y, z in [("target", -.055, 0, .065), ("back", .06, .26, -.07)]]
        modeled.run(editor, root, scene, [mode], assets=scene_path.parent / "assets" if scene_path else None)
        log = (root / (mode + ".log")).read_text()
        assert "DESIGN PASS" in log
        diagrams = [(root / (view + ".ppm")).read_bytes() for view in ("standard", "film", "blue")]
        assert len(set(diagrams)) == 3
        rows = measurements(log)
        coverage = {}
        for line in log.splitlines():
            if "COVER " in line:
                case, *values = line.split("COVER ")[-1].split()
                coverage[case] = tuple(map(float, values))
        formats = {"full": (36,24), "aps": (23.6,15.7), "mft": (17.3,13), "medium": (44,33),
                   "square": (56,56), "large": (120,96)}
        for k, dims in formats.items():
            w, h, diameter, side, light, rms, distortion = coverage[k]
            assert (w,h) == dims and diameter == coverage["full"][2]
            assert .5 < light < side <= 1 and diameter > math.hypot(w,h)
            assert math.isfinite(distortion) and rms > 0 and rows[k] == rows["standard"]
        assert coverage["large"][5] > coverage["full"][5] > coverage["mft"][5]
        assert coverage["large"][4] < coverage["full"][4] < coverage["mft"][4]
        assert coverage["assembled"][2] != coverage["single"][2]
        assert "auto" not in coverage and coverage["aps"] == coverage["aps-again"]
        assert len(rows["standard"]) == len(reference)
        assert all(math.isclose(x, y, abs_tol=1e-7) for x, y in zip(rows["standard"], reference))
        assert rows["standard"] == rows["restored"]
        assert rows["changed"][0] != rows["standard"][0]
        assert rows["curved"][0] != rows["changed"][0]
        frames = {k: (root / (k + ".bmp")).read_bytes() for k in rows}
        focus = ["focus-nm-" + str(nm) for nm in (450,546,650)]
        # The triplet reverses the longitudinal ordering of the two-element design.
        blue, green, red = (rows[k][1] for k in focus)
        assert (blue < green < red) if name == "original" else (red < green < blue)
        assert frames["full"] == frames[focus[1]]
        assert len({frames[k] for k in focus}) == 3
        assert len({(root / ("color-" + k + ".ppm")).read_bytes()
                    for k in ("poly","lateral","axial","blue","red","green")}) == 6
        response = {}
        for line in log.splitlines():
            if "MTF " in line:
                k, radial, transverse = line.split("MTF ")[-1].split()
                response[k] = float(radial), float(transverse)
        assert response["full"] == response["mtf-28"]
        assert len({response[k] for k in ("full", "mtf-14", "mtf-8", "mtf-4", "large")}) == 5
        assert frames["full"] == frames["mtf-28"]
        assert len({(root / ("mtf-" + k + ".ppm")).read_bytes() for k in ("corner","center","side","large")}) == 4
        assert frames["full"] == frames["full-again"] and frames["aps"] == frames["aps-again"]
        assert frames["standard"] == frames["auto"]
        assert frames["standard"] == frames["restored"] == frames["unbuilt"]
        assert rows["standard"] == rows["full"] == rows["aps"] == rows["custom-size"]
        assert len({frames[k] for k in ("standard", "full", "aps")}) == 3
        assert len({rows[k][0] for k in ("single", "assembled", "positive")}) == 3
        built = json.loads((root / "assembled").read_text())["definition"]
        assert built["sensor_mm"] == [23.7, 15.6]
        assert [e["front"]["sphere_radius_mm"] for e in built["elements"]] == [140, -300, 140]
        assert json.loads((root / "custom-size").read_text())["definition"]["sensor_mm"] == [23.7, 15.6]
        assert frames["reset-index"] == frames["standard"]
        assert rows["dispersion"] == rows["standard"]
        spots = {}
        for line in log.splitlines():
            if "SPOT " in line:
                case, edge, nm, rms, x, count = line.split("SPOT ")[-1].split()
                spots[case, edge, nm] = float(rms)
        for angle in ("0", "1"):
            for nm in ("450", "650"):
                assert spots["standard", angle, nm] != spots["dispersion", angle, nm]
        assert len({frames[k] for k in ("standard", "thicker", "changed", "curved")}) == 4
        accepted = json.loads((root / "accepted.json").read_text())
        assert accepted == json.loads((root / ".optic-lens-C-v1.json").read_text())
        base = "solar_iii" if name == "solar" else "original"
        stock = json.loads((shutter.REPO / "assets/lenses" / (base + ".json")).read_text())
        changed = accepted["definition"]["elements"][0]["back"]
        before = stock["definition"]["elements"][0]["back"]
        assert changed["vertex_mm"] > before["vertex_mm"]
        changed["vertex_mm"] = before["vertex_mm"]
        assert accepted == stock
        saved = json.loads((root / ".optic-lens-A-v1.json").read_text())
        updated = json.loads((root / ".optic-lens-B-v1.json").read_text())
        assert saved["mode"] == updated["mode"] == "prescription"
        back = saved["definition"]["elements"][1]["back"]
        if name == "solar":
            back["sag_mm"][0] += .01
        else:
            back["sphere_radius_mm"] += 1
        assert saved == updated
        print(name, rows, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    parser.add_argument("--scene", type=Path, help="Optional self-contained still life with adjacent assets")
    args = parser.parse_args()
    args.output_root.mkdir(parents=True)
    check(args.editor.resolve(), args.output_root.resolve(), args.scene)
    print("PASS both sections, measured edits, reset, Store, Recall, Apply and Undo")
