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
