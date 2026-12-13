"""Independent frame oracles and deterministic definition/placement expansion."""
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from object_framework import local_matrix, world_matrices, world_pose


class PlacementTests(unittest.TestCase):
    def test_rotated_scaled_parent(self):
        local = dict(scale=1, translation_m=[.5, 0, 0], rotation_deg=[90, 0, 0])
        root = dict(scale=2, translation_m=[1, 2, 3], rotation_deg=[0, 0, 90])
        parts = dict(tip=dict(local, parent="body"), body=local)
        scene = dict(definitions={"brush": {"parts": parts}},
                     placements={"left": dict(root, definition="brush")})
        m = world_matrices(scene)
        self.assertAlmostEqual(m["left", "tip"][0][3], 1)
        self.assertAlmostEqual(m["left", "tip"][1][3], 4)
        self.assertAlmostEqual(m["left", "tip"][2][3], 3)
        parts["body"]["parent"] = "tip"
        with self.assertRaises(ValueError):
            world_matrices(scene)

    def test_rotation_round_trip(self):
        for angles in ([31, 42, -18], [37, -90, 16], [20, 90, 31]):
            m = local_matrix(dict(rotation_deg=angles, translation_m=[1, 2, 3], scale=2))
            check = local_matrix(world_pose(m))
            for row, target in zip(check, m):
                for a, b in zip(row, target):
                    self.assertAlmostEqual(a, b)


if __name__ == "__main__":
    unittest.main()
