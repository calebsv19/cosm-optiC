"""Keep recorded cloud shapes within the existing voxel and inspector budgets."""
import itertools
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from particle_recording import grid_shape_fits


class GridShapeTests(unittest.TestCase):
    def test_elongated_fields_and_existing_cube(self):
        self.assertTrue(grid_shape_fits((129, 129, 129)))
        for axes in itertools.permutations((127, 102, 131)):
            self.assertTrue(grid_shape_fits(axes))

    def test_minimum_and_storage_limits(self):
        self.assertFalse(grid_shape_fits((2, 3, 3)))
        self.assertFalse(grid_shape_fits((130, 130, 130)))
        self.assertFalse(grid_shape_fits((137, 103, 151)))  # Projection limit.
        self.assertFalse(grid_shape_fits((2**32 - 1, 2**32 - 1, 3)))


if __name__ == "__main__":
    unittest.main()
