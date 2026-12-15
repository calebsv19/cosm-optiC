"""Cross-check projected mesh-origin Euler channels against rigid placement evidence."""

import math

from shutter_sequence import require


def xyz_matrix(radians):
    """The native mesh builder applies X first, then Y, then Z."""
    x, y, z = radians
    a, b, c = map(math.cos, (x, y, z))
    u, v, w = map(math.sin, (x, y, z))
    return ((c*b, c*v*u - w*a, c*v*a + w*u),
            (w*b, w*v*u + c*a, w*v*a - c*u),
            (-v, b*u, b*a))


def check_origin(origin, index, tick, scene, positions, angles):
    """Verify the COM and principal basis without modifying the supplied object transform."""
    binding = origin["binding"]
    state = origin["states"][index]
    name = binding["object_id"]
    obj, = (o for o in scene["objects"] if o["object_id"] == name)
    transform = obj["transform"]
    require(state["tick"] == tick and obj["geometry_ref"]["id"] == binding["mesh_asset_id"] and
            transform["scale"] == dict.fromkeys("xyz", 1) and
            all(type(v) in (float, int) for v in transform["scale"].values()) and
            transform.get("pivot_policy", "authored_origin") == "authored_origin" and "pivot" not in transform,
            f"{name}: expected a unit-scale mesh-origin rigid projection at tick {tick}")
    q = state["orientation_wxyz"]
    require(abs(math.hypot(*q) - 1) < 1e-10, f"{name}: invalid unit quaternion")
    w, x, y, z = q
    world = ((1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)),
             (2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)),
             (2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)))
    matrix = xyz_matrix(map(math.radians, angles[name]))
    basis = binding["principal_to_source"]
    center = binding["source_center_m"]
    require(len(basis) == 9 and len(center) == len(state["position_m"]) == 3,
            f"{name}: invalid principal frame")
    for i, row in enumerate(matrix):
        require(all(abs(sum(row[k] * basis[3*k+j] for k in range(3)) - world[i][j]) < 1e-9
                    for j in range(3)) and
                abs(positions[name][i] + sum(row[k]*center[k] for k in range(3)) - state["position_m"][i]) < 1e-9,
                f"{name}: projected rigid pose disagrees with principal frame at tick {tick}")


def check_rotation(sample, expected, frame):
    for obj in sample:
        name = obj["object_id"]
        require(obj["has_rotation"] is (name in expected), f"{name}: rotation ownership at {frame}")
        if name in expected:
            target = list(map(math.radians, expected[name]))
            actual = obj["rotation_radians"]
            require(len(actual) == 3 and math.dist(actual, target) < 1e-10,
                    f"{name}: native signed Euler readback mismatch at {frame}")
