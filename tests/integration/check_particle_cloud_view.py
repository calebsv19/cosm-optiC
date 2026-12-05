"""Compare native cloud viewport captures with the original ParticleSim samples."""
import argparse
import json
import math
import struct
from pathlib import Path


def check_image(source, captures, image, step, plane, plot, markers):
    pop = json.loads((source / f"{step}-population.json").read_bytes())
    grid = pop["grid"]
    dims = grid["dimensions"]
    spacing = grid["spacing_m"]
    raw = (source / f"{step}-density.vf3d").read_bytes()
    density = struct.unpack_from(f"<{math.prod(dims)}f", raw,
                                 struct.calcsize("<5I4xdQd7fI3I4x"))
    a, b = ("XYZ".index(c) for c in plane)
    columns = [[0.0] * dims[a] for _ in range(dims[b])]
    for n, value in enumerate(density):
        cell = n % dims[0], n // dims[0] % dims[1], n // (dims[0] * dims[1])
        columns[cell[b]][cell[a]] += value * spacing
    count = sum(map(sum, columns)) * spacing**2 * grid["reference_number_density_per_m3"]
    assert math.isclose(count, grid["represented_count"], rel_tol=1e-6)

    with (captures / image).open("rb") as f:
        assert f.readline().strip() == b"P6"
        width, height = map(int, f.readline().split())
        assert f.readline().strip() == b"255"
        pixels = f.read()
    def pixel(x, y):
        i = 3 * (int(y * height / 800) * width + int(x * width / 1280))
        return tuple(pixels[i:i+3])

    left, top, w, h = plot
    def locate(x, y):
        return left + (x + .5)*w/dims[a], top + h - (y + .5)*h/dims[b]

    probes = []
    if markers:
        for probe in pop["particles"]:
            pos = [(v-o)/spacing for v, o in zip(probe["position_m"], grid["origin_m"])]
            x, y = locate(pos[a], pos[b])
            assert any(pixel(x+dx, y+dy) in ((237,245,248),(255,196,83))
                       for dx in range(-5,6) for dy in range(-5,6)), (image, probe["id"])
            probes.append((x,y))

    checked = nonzero = max_error = 0
    for j, row in enumerate(columns):
        for i, column in enumerate(row):
            x, y = locate(i, j)
            if any(abs(x-px) <= 8 and abs(y-py) <= 8 for px,py in probes):
                continue
            t = min(1., math.log1p(column)/math.log(101.))
            rgb = (14+round(168*t*t), 23+round(190*t), 32+round(186*t))
            err = max(abs(u-v) for u,v in zip(pixel(x, y), rgb))
            max_error = max(err, max_error)
            assert err <= 2, (image, i, j, pixel(x, y), rgb)
            nonzero += t > .01
            checked += 1
    assert nonzero > 0
    return dict(image=image, step=step, plane=plane, checked_cells=checked,
                illuminated_cells=nonzero, probes_checked=len(probes),
                max_channel_error=max_error, represented_count=count)


def check_trail(source, captures, plot):
    with (captures / "trail.ppm").open("rb") as f:
        assert f.readline().strip() == b"P6"
        width, height = map(int, f.readline().split())
        assert f.readline().strip() == b"255"
        pixels = f.read()
    left, top, w, h = plot
    points = []
    for step in (270, 280, 290, 300):
        population = json.loads((source / f"{step}-population.json").read_bytes())
        probe = next(p for p in population["particles"] if p["id"] == "1")
        grid = population["grid"]
        node = [(v-o)/grid["spacing_m"] + .5 for v,o in
                zip(probe["position_m"], grid["origin_m"])]
        points.append((left + w*node[0]/grid["dimensions"][0],
                       top+h - h*node[1]/grid["dimensions"][1]))
    # The first segment is furthest from the selected marker's outline.
    x = int((points[0][0]+points[1][0])*.5*width/1280)
    y = int((points[0][1]+points[1][1])*.5*height/800)
    trail_colour = bytes((242,164,72))
    assert any(pixels[3*(j*width+i):3*(j*width+i)+3] == trail_colour
               for j in range(y-3,y+4) for i in range(x-3,x+4)), (x,y)
    return dict(image="trail.ppm", id="1", native_steps=[270,280,290,300],
                plane="XY", earliest_segment_verified=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("captures", type=Path)
    args = parser.parse_args()
    m = json.loads((args.captures/"measurements.json").read_bytes())
    cases = [(f"combined-{step}.ppm", step, "XZ", m[i]["plot"], True)
             for i,step in enumerate((0,100,300))]
    cases.extend([("density.ppm", 300, "XZ", m[2]["plot"], False),
                  ("orthogonal.ppm", 300, "XY", m[-1]["plot"], True)])
    checks = [check_image(args.source, args.captures, *c) for c in cases]
    checks.append(check_trail(args.source, args.captures, m[-1]["plot"]))
    print(json.dumps(checks, indent=2))


if __name__ == "__main__":
    main()
