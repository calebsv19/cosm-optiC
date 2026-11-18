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

The bounded profile admits meter-scale runtime scenes, inline planes and
boxes, a saved ordinary V3 profile with explicit materials and illumination,
a saved scene timeline, and a selected
continuous camera in a saved rig. Use authored object XYZ and camera pose or
vertical field-of-view tracks. Each moving track must cover the aperture on
its clock. Preflight refuses intervals outside the last authored frame,
camera end holds, internal cuts, and internal stepped keys. This profile
qualifies diffuse surfaces, plane mirrors and the single smooth-glass
configuration below. Recorded rigid results and participating media use the
specific source adapters below. Generic attachments and rough transmission
have separate qualification boundaries.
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

## Mirrors, smooth glass and surface caustics

An ordinary V3 plane with explicit `"model":"mirror"` and a spectral
`reflectance` curve uses ideal delta reflection. Its continuation traces the
already evaluated world for that shutter sample. Authored translation can
move the mirror, the subject it reflects, or an occluder. The mirror can
use a static authored plane orientation. The shutter adapter currently
admits object position tracks.

Smooth glass uses one closed `mesh_asset_instance` with the saved
`"model":"smooth_glass"` material, matte plane receivers and one explicit
rectangular area source. Use the qualified ordinary V3 glass material
parameters for SCHOTT N-BK7, a constant index or bulk absorption. For shutter,
the mesh dependency must be a regular file of at most 4 MiB in
`assets/mesh_assets/<asset_id>.runtime.json` next to the scene. Add the exact
lowercase SHA-256 to the instance's existing asset path declaration.

```json
{
  "line_drawing": {
    "runtime_mesh_path": "assets/mesh_assets/lens.runtime.json",
    "runtime_mesh_sha256": "<64 lowercase hexadecimal characters>"
  }
}
```

The native camera traces Fresnel reflection, transmission and absorption
against each prepared mesh. Set `caustics.passes` to zero for camera-only
glass. A positive value builds a separate ordinary V3 surface photon map
for every stratum and replicate from the saved area source and the prepared
geometry. The shutter adds a map seed stream and limits the full exposure
to 8,388,608 photon launches. Preflight records the seed and key of each
planned map without launching photons. The completed receipt records each
actual key, Fresnel branch counts, launched and deposited power, and
deposition centroid per spectral band.

The film integrates the native camera-side `caustic` and `caustic_bounce`
layers with the same weights as direct and indirect XYZ. Glass and mirrors
are qualified in separate scene configurations. See
[the ordinary V3 material and caustic contract](spectral_surface_path.md).
Run `make test-headless-shutter-optics` for the analytic reflection check,
independent native still comparisons, and sparse glass-sequence readback.

## Recorded rigid motion

Use a saved scene with an authenticated `ray_rigid_result_binding_v1`, its
`rigid_scene` contract, and a zero-origin unretimed authored timeline and
camera rig. The scene pins each runtime mesh with
`extensions.line_drawing.runtime_mesh_path` and `runtime_mesh_sha256`.
The native reader authenticates the original result, body bindings, visual
meshes and source pose table. The sparse coordinator seals the supported
`ball_rigid_result_bundle_v1` dependencies and the visible mesh bytes along
with the scene. Physical uses the recording's 240 Hz tick clock. Held World
pins one exact recorded tick while the camera advances.

The default reads exact ticks. An aperture can contain exact samples on either
side of an impact, with the recorded solver states used at each selected time.
To reconstruct between adjacent ticks in free flight, set
`capture.rigid_reconstruction` to `"linear_slerp"` on a Physical capture.
This interpolates center-of-mass translation and takes the shortest quaternion
arc. It checks the entire aperture and its bounding ticks against the
authenticated contact table. Any recorded contact there refuses reconstruction.
It never advances the solver. Use exact samples near contacts or supply a
producer recording with the needed temporal resolution. The receipt records
the source revision, native body IDs, source tick and optional fractional
offset, COM and quaternion alongside prepared mesh transforms. An edited
Play/Hold/Resume sequence clock belongs to the separate sequence playback
workflow.

## Participating media

An ordinary V3 `surface_path_v1.medium` supplies a homogeneous box. The moved
glass element or receiver is sampled alongside the camera. The ordinary V3
surface and volume map is built independently for every shutter sample and
replicate, with same-time surface deposition and volume scattering ledgers.
The volume-caustic layer is included in total volume, and the surface gather
and its bounce retain their own XYZ layers.

For recorded fields, save the existing spectral volume calibration profile
with `participating_volume_v1` and its surface map. Set
`sampling.camera_spp_per_stratum` to 1 for this estimator's native
pixel-center evaluation. Add a typed pin table under
`extensions.ray_tracing.authoring.shutter_volume`.

```json
{
  "rate": {"numerator": 100, "denominator": 1},
  "frames": [
    {"tick": 0, "path": "media/00.vf3d", "sha256": "<sha256>"},
    {"tick": 10, "path": "media/10.vf3d", "sha256": "<sha256>"}
  ]
}
```

The positive rational rate maps world seconds to producer ticks. Each pin has
a strictly increasing tick and the digest of a scene-relative file. The
saved profile's initial source path and frame index must match one pin.
For a water-heightfield source, each pin's `path` names a single-frame
manifest, and `frame_path` and `frame_sha256` also pin its neighboring data
file. For a particle Mie field, supply the profile's scene-relative
`mie_phase_path` and add `mie_phase_sha256` alongside `rate` and `frames`.
The file header's native index and physical time must agree with the pin.
The exact aperture must fit the pinned interval. Every requested midpoint
must have a pinned state. Held World selects the same pinned field at every
camera time. This route supports up to 128 pins and 512 MiB of declared
inputs and uses the same 8,388,608-launch exposure cap.

This recorded-field route uses the no-glass, box-reconstructed spectral
calibration estimator. It reports direct receiver light, mapped
surface-indirect light and volume in the raw film. Of the volume subset layers,
it supplies single scatter only. Every sample has its own field and map
identity, and the receipt includes the per-band energy ledger. Sparse
schedules preserve the exact inputs, including water manifests and Mie tables.
Between-field interpolation and combined recorded rigid-body/volume transport
require additional source contracts.

Run `make test-headless-shutter-homogeneous test-headless-shutter-volume`
for maintained local fixtures. The integration script
`tests/integration/test_headless_shutter_rigid.py` takes an authenticated
portable rigid fixture supplied with `--fixture`, a candidate renderer
supplied with `--cli` and a fresh directory supplied with `--out`.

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
are evaluated over the exposure interval.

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
frame requests and native plans. For smooth glass it also copies and verifies
the declared asset alongside the sealed scene. Use a fresh directory to change a seal.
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
