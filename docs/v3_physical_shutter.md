# Local V3 physical shutter stills

The opt-in local headless shutter route renders one global-shutter photograph
from a continuous authored scene. It advances world time across the exposure,
evaluates the selected camera at its own authored clock rate, and traces one
prepared V3 state per planned midpoint. It averages unexposed linear XYZ
before applying the saved V3 display transform. The normalized response keeps
the steady-scene brightness independent of shutter duration.

Use the existing `--request` V3 v2 still route when shutter is Off. Use
`--shutter-request` for physical shutter. Both are arguments to
`ray_tracing_render_headless`.

```sh
ray_tracing_render_headless --shutter-request capture.json --preflight
ray_tracing_render_headless --shutter-request capture.json --render
```

Preflight emits a resolved JSON plan and leaves the output path vacant. Use an
existing parent directory and a fresh output name. On success, the render
directory contains `still.bmp`, `still.bmp.components.npy` and
`exposure.json`. Consider the photograph complete when the terminal receipt
exists and its output hashes match. A failed attempt can leave a reserved
directory without a receipt. A fresh attempt uses a new directory.

```json
{
  "schema": "optic_v3_shutter_capture_v1",
  "scene": {"runtime_scene_path": "scene.json"},
  "capture": {
    "domain": "simulation",
    "timestamp_s": {"numerator": 1, "denominator": 1},
    "camera_id": "camera/main"
  },
  "shutter": {
    "mode": "physical",
    "duration_s": {"numerator": 1, "denominator": 50},
    "alignment": "center",
    "response": "normalized"
  },
  "sampling": {
    "time_strata": 8,
    "camera_spp_per_stratum": 8,
    "replicates": 2,
    "seed": 8191
  },
  "render": {"width": 192, "height": 128},
  "output": {"root": "capture"}
}
```

Times are exact nonnegative rationals in seconds. In the authored-only adapter,
one world second advances one second on the authored timeline. World time is
the absolute frame address divided by the authored frame rate. The selected
camera's saved continuous clock resolves its own time from that address. For
example, a camera clock at half speed advances one camera millisecond per two
world milliseconds. The example exposes 0.990–1.010 s. With `open` alignment
the same timestamp exposes 1.000–1.020 s. The duration is independent of the
display or delivery frame rate. Use Open at the first authored timestamp when
the centered interval would extend before it.

The bounded profile admits self-contained meter-scale runtime scenes (world
scale 1), inline planes and boxes, a saved ordinary V3 profile with explicit
diffuse materials and illumination, a saved scene timeline, and a selected
continuous camera in a saved rig. Use authored object XYZ and camera pose or
vertical field-of-view tracks. Each moving track must cover the aperture on
its clock. Preflight refuses intervals outside the last authored frame,
camera end holds, internal cuts, and internal stepped keys. Attachments,
recorded sources, glass, media and external geometry are future adapters.
See [camera clocks](camera_sequence.md) and [V3 profiles](spectral_surface_path.md).

The sampler supports 1–128 midpoint strata, 1–4 exposure replicates and
1–8192 camera samples per stratum. Each stratum has equal temporal weight.
The output is capped at 1,048,576 pixels and 300 million pixel paths times
maximum path depth across the full exposure. The receipt separates the
photograph hash from the resolved render-plan and request hashes. It records
both clocks, prepared geometry origins, projector, time/film weights, camera
seeds, film size, and output hashes. The camera seed schedule derives from
the photograph identity, master seed and fixed replicate/stratum indices.
The same local executable and inputs can replay the exact plan in a fresh
process.

The maintained proof builds and runs with
`make test-headless-spectral-shutter`. It cross-checks native geometry and
projector readback, compares the rendered profiles to analytic pixel coverage
for static, translating and tracking controls, verifies exact legacy still
parity with matched samples, and checks temporal refinement and refusal cases.
For a retained copy of the fixture, pass `--output-root <fresh-root>` to
`tests/integration/test_headless_spectral_shutter.py` with `--cli` pointing to
the built executable.

## Held world

Set `capture.domain` to `"presentation"`, add the exact rational
`capture.held_simulation_time_s`, and set `shutter.mode` to `"held_world"`.
For example, this capture keeps the world at 3/4 s while the selected
continuous camera advances across a centered exposure at presentation time
1 s.

```json
{
  "domain": "presentation",
  "timestamp_s": {"numerator": 1, "denominator": 1},
  "held_simulation_time_s": {"numerator": 3, "denominator": 4},
  "camera_id": "camera/main"
}
```

The exposure bounds run on the presentation clock. Each sample carries
presentation, camera-motion and fixed simulation times. Geometry remains at
the held time even when its authored tracks would otherwise move. The held
world must exist at that time. Camera coverage, cuts and stepped camera keys
are evaluated over the exposure interval. The supported world scope remains
the authored matte profile described above.

## Sparse shutter sequences

Use the local `tools/shutter_sequence.py` coordinator with Python 3.11 or
newer on a POSIX host. It calls the same native shutter renderer for each
photograph. Create a JSON schedule with these fields.

| Field | Meaning |
| --- | --- |
| `schema` | `optic_v3_shutter_sequence_v1` |
| `first_frame` | First nonnegative absolute output index |
| `frame_count` | Number of consecutive eligible output indices, from 1 to 256 |
| `rate` | Positive rational delivery frames per second |
| `still_template` | A physical or held-world still request as above, with `capture.timestamp_s` and `output` omitted. Scene paths are relative to the schedule file. |

Each capture time is its absolute index divided by the delivery rate. For a
physical template that is the simulation time. For a held-world template it
is the presentation time and the separate held simulation time stays fixed.
The shutter duration remains the explicit value in the template at any
requested subset size. Every aperture and its selected camera interval must
fit the authored source even if a frame will be rendered later.

```sh
python3 tools/shutter_sequence.py seal --schedule schedule.json --root capture-set --cli /path/to/ray_tracing_render_headless
python3 tools/shutter_sequence.py render --root capture-set --cli /path/to/ray_tracing_render_headless --frames 18 24 21
python3 tools/shutter_sequence.py verify --root capture-set
python3 tools/shutter_sequence.py render --root capture-set --cli /path/to/ray_tracing_render_headless --frames 23 18 20 24 22 19 21
```

Sealing preflights every planned index and writes `sequence.json` only after
all succeed. The seal binds the scene, renderer, copied local defaults,
frame requests and native plans. Use a fresh directory to change a seal.
Use the same binary to render later. During rendering the coordinator
verifies existing output hashes and respects the requested order for
missing frames. A verified frame stays in its original directory.
Omitting `--frames` fills any gaps in ascending order.

Each complete `frames/frame_XXXXXXXXXX/` directory includes the per-frame
request, its native `output/` directory and a frame receipt binding the
exposure receipt to the sequence seal. The coordinator has one writer per
root and publishes whole verified frame directories atomically. Interrupted
attempts remain under `attempts/`. A later run can render the missing frame
in a fresh attempt. The coordinator refuses changed or incomplete published
frames, changed inputs, duplicate selections and unplanned indices.

Use `make test-headless-shutter-sequence` to run the native proof of shuffled
completion, matching ordered output, interrupted attempt isolation and held
camera/world separation.
