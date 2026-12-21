# RayTracing Headless Agent Render CLI


## Deliver a pinned RGB sequence

From the optiC checkout, set `CLI` to the local headless executable and
`BAKE` to a trusted local `scene_sequence_bake/v1` directory. Use a fresh
external output directory per command. The first invocation preflights
every native frame and the encoders. The second renders and verifies both
movies. Skip the first invocation when you are ready to render directly.

```sh
python3 -B tools/deliver_scene_frames.py "$BAKE/receipt.json" --cli "$CLI" --out check --mp4
python3 -B tools/deliver_scene_frames.py "$BAKE/receipt.json" --cli "$CLI" --out delivery --render --mp4
```

Selecting a receipt trusts its hashes for sibling `plan.json` and
`range/frames.json`. Supply `--receipt-pin`, `--plan-pin` or `--frames-pin`
to require independent agreement. For a direct directory or `frames.json`
use the producer's independent frame pin instead.

```sh
python3 -B tools/deliver_scene_frames.py "$SOURCE/frames.json" --frames-pin "$PIN" \
  --cli "$CLI" --out delivery-direct --render
```

The command uses the source dimensions, full frame count, lighting, resources
and declared presentation rate. Without that rate, add `--rate 24` or an
exact fraction such as `--rate 24000/1001`. Observation times can repeat or
reverse. The first selected presentation frame plays at zero. Conflicting
rates fail. Select defaults with the existing pinned context options.

Inspect `preflight.json` for the confirmed trace routes, context pin,
pixel count and raw BMP pixel bytes. Allow extra disk space for summaries,
movie data and receipts. This path accepts sharp `scene_runtime_v1` stills
with uniform native `direct_light` or `disney_v2` settings and positive even
dimensions. A declared runtime scene version must be integer 1. Older
versionless scenes can still use the native import bridge. This delivery
command requires an explicit version.

`--render` writes lossless RGB `movie.mov`. Add `--mp4` for a lossy viewing
copy. Keep the source and output directory together with their original
paths. `delivery.json` records the verified range and movie hashes after
all requested checks pass. If a later step fails, keep `native.log`, the
`range/` directory and any completed receipts for diagnosis. Choose a new
output for a retry.

### Reuse exact Disney V2 holds

Add `--reuse-exact` to an eligible pinned RGB delivery. Without `--render`
the command preflights every address and reports the number of distinct
native requests. The ordinary path continues to trace every frame.

```sh
python3 -B tools/deliver_scene_frames.py "$BAKE/receipt.json" --cli "$CLI" \
  --reuse-exact --out hold-check
python3 -B tools/deliver_scene_frames.py "$BAKE/receipt.json" --cli "$CLI" \
  --reuse-exact --out hold-delivery --render --mp4
```

This option covers indexed, directly bound mesh histories with ordinary
material rows, static lights and sealed support. It requires source Disney
V2, explicit `max_workers=1`, ambient environment, `tlas_blas`, center
sampling and one sharp native frame at zero. Other routes, including
glass derivatives, should omit the flag. Check `launches` for actual
preflights, distinct requests, renders and independent BMP copies.

Each address still receives a native preflight and an individual request.
The reader compares the native request bytes after normalizing only the
run ID and output root. The scene path, camera, inspection, resources,
build and render defaults must agree. It also checks the runtime digest,
source state, sealed mesh and material dependencies and native readbacks.
Presentation addresses can differ. Changes in the simulation time or
material history cause a fresh render even if the pixels happen to match.
Reuse is confined to the current run. Each copy takes the full BMP space.

This opt-in path writes `optic_render_range_v3`. A reused address records
a `reuse` event in place of a native render event, followed by the ordinary
frame row. In the movie receipt, `source.requests["i"].reuse` identifies
the earlier directly rendered index and its render-summary and image
digests. The address retains its own preflight, first camera, origin and
PTS. It has no render summary, render diagnostics or last camera of its
own. Use the referenced direct request for that evidence. The range
verifier rejects chains, forward references, altered digests and aliased
images. Keep the independently recorded range pin and original paths.

### Deliver a glass derivative

Use the same input and output conventions. The examples assume 24 fps
playback and at least ten observations. Omit `--start 7 --count 3` for
the full sequence. Omit `--render` for a native cost and capability check.

```sh
python3 -B tools/deliver_scene_frames.py "$SOURCE" --frames-pin "$PIN" --cli "$CLI" \
  --rate 24 --mode glass_studio --replace-inspection --studio-exposure-ev 1.5 \
  --start 7 --count 3 --out preview --render --mp4
python3 -B tools/deliver_scene_frames.py "$SOURCE" --frames-pin "$PIN" --cli "$CLI" \
  --rate 24 --mode disney_v3_spectral --derive-glass --rgb-anchors --replace-inspection \
  --start 7 --count 3 --size 96 54 --out spectral --render
```

Each derivative preserves the source camera, pose and CPU budget.
`--replace-inspection` authorizes dropping all non-camera inspection
controls, including RGB lighting, sampling and trace settings. The plan
retains the originals. Sealed camera dimensions still apply. Sampled
surface histories require the original RGB route.

Studio uses sharp direct receivers and approximate reflection cards.
Choose `--studio-environment FILE` for authored cards. Only explicit
`--studio-spheres FILE` replaces selected mesh geometry. V3 projects
smooth glass with zero caustic passes. `--rgb-anchors` allows approximate
tint conversion. Use `--profile FILE` for explicit optics or an area
light, adding `--replace-native-lights` to replace existing lights.
`--workers N` overrides only the V3 worker count. Check per-frame
`native_projection` in `preflight.json` for studio budgets or spectral
samples, depth, bindings and native RGB receivers. A refused projection
stops delivery. The range receipt retains the selected settings and
rechecks them against the original input when verifying either movie.

## Check native modes on one scene

Run from the checkout with a freshly built local headless CLI. Use a new
output directory. The first example compares an editable scene at frame
zero. The second checks one observation from a sealed sequence with its
producer-supplied SHA-256 pin and camera.

```sh
python3 tools/preflight_scene_modes.py scene.json --inspection camera.json \
  --cli path/to/ray_tracing_render_headless --out new-modes --size 320 180
python3 tools/preflight_scene_modes.py path/to/observations --frames-pin "$PIN" \
  --frame 7 --cli path/to/ray_tracing_render_headless --out new-pose-check \
  --modes direct_light glass_studio disney_v2 disney_v3_spectral \
  --derive-glass --rgb-anchors
```

Omit `--inspection` to use the editable scene camera. A supplied inspection
file can contain only camera position, look-at and zoom. By default the tool
asks the CLI about the four modes above. Pass `--modes` with specific
integrator labels or the `glass_studio` inspection preset to narrow or
extend the comparison. Each probe requests native preflight only. It never
renders or selects a replacement mode. Admission establishes preparation
for that address, size and camera. It cannot establish visible transmission,
sampling quality or suitability for a whole sequence.

`--derive-glass` adds a separate V3 probe alongside unmodified V3.
`--rgb-anchors` explicitly permits the three-point tint approximation
described below. The projected probe checks glass IDs in the native receipt
and lists native opaque receivers. A common result is that V3 needs
optical entries and the projected probe supplies them. Both results remain
visible. Explicit spectral light replacement requires a separate render
helper invocation.

Read stdout or `modes.json` for each requested mode, projection flag,
admission, stage, reason and available approximations. Each probe directory
contains its own input and execution records. The helper stage covers input
and projection errors, the native stage reports CLI decisions and the
receipt stage checks route and camera agreement. Exit 0 means all probes
passed, 1 means at least one failed and 2 means the comparison could not
be completed. Keep external scene dependencies stable during comparison.
For pinned renders use [ordinary Direct Light or Disney V2 poses](#render-ordinary-pinned-rgb-poses),
the studio preset or an explicit V3 projection. Other raw probes, including
unprojected V3, are preflight only. Successful preflight of one pose does
not admit an entire range.

## Render an authored scene or frame range

From the checkout root, select a freshly built CLI and an unused output directory.

```sh
python3 tools/render_scene_frames.py path/to/scene.json \
  --cli path/to/ray_tracing_render_headless --out new-range \
  --mode disney_v3_spectral --size 320 180 --start 2 --count 3 --render
```

Omit `--render` for preflight alone. The helper keeps the original scene location
for relative assets. Supply `--inspection camera.json` for an inspection object
with camera position, look-at and zoom. The native validator decides admission.
The helper passes the selected integrator through unchanged. It stops on a refusal,
records native diagnostics and leaves completed frames in place. Use a new output
directory for a retry. Keep inputs and their dependencies stable throughout.
The helper checks the scene and generated requests between calls. It does not
seal external assets.

Direct Light (`direct_light`) and RGB Disney (`disney`, `disney_v2`) use the
native multi-frame loop. Direct Light can accept a glass scene and display opaque
shading. Verify transmission separately. For ordinary V3 the helper preflights
every address and then invokes one sharp render per address. A static scene
repeats its pose unless the scene itself supplies time-varying inputs.
`events.jsonl` contains ordered absolute indices, relative BMP paths, hashes
and invocation timings. No frame rate, motion interpolation or encoding is implied.

The summary reports `evaluated_camera.zoom` with the evaluated vertical field
of view. For a single mesh primitive the object audit projects the midpoint
of the evaluated world bounds. A center inside the film can still be occluded.
Inspect primary hit counts and the rendered pixels as well.

### Render ordered scene and camera pairs

For separately authored stills, pass one `--pose SCENE CAMERA` for each
playback frame, in order. Use a standalone inspection JSON object for each
camera file. For example, save this as `view-a.json` and adjust the position
or zoom for `view-b.json`.

```json
{
  "camera_position": {"x": -1.25, "y": -1.4, "z": 1.28},
  "camera_look_at": {"x": 0, "y": 0, "z": 0.41},
  "camera_zoom": 1.36
}
```

This example takes two editable glass poses and holds the second for an
additional frame. Set CLI to your current headless executable. Omit
`--render` for a preflight of the entire list. Use a fresh output path for
each run and use the returned range_sha256 as RANGE_PIN.

```sh
python3 -B tools/render_scene_frames.py \
  --pose opening.json view-a.json --pose lifted.json view-b.json --pose lifted.json view-b.json \
  --mode glass_studio --studio-environment tests/fixtures/studio_environment/cove.json \
  --studio-passes 4 --studio-shadow-mode stable_chord --studio-exposure-ev 1.25 \
  --size 320 180 --cli "$CLI" --out ordered --render
python3 -B tools/render_range_video.py --range ordered --range-pin "$RANGE_PIN" \
  --rate 12 --output ordered.mp4
python3 -B tools/render_range_video.py --range ordered --range-pin "$RANGE_PIN" \
  --rate 12 --output ordered.mp4 --verify
```

Use the same scene repeatedly for a camera-only move. Keep the files in
place. Each output has a distinct index, even if two images are identical.
The helper checks scene, camera and supported asset hashes and uses the
[isolated defaults](#select-reproducible-defaults-for-pinned-poses).
The camera file takes exactly the three fields above. The list supplies
the count and replaces positional scene, inspection and range selection.
Use Direct Light, Disney V2, studio or explicitly projected V3. All poses
run at native frame zero. Receipts identify authored stills and omit solver
times. Use the authored timeline workflow for camera rigs, motion blur or
sequence clocks, and `--frames-pin` for producer-sealed observations.

### Deliver a still range to Capture

Use this local workflow for successful `render_scene_frames.py --render`
output with a completion record. It preserves the ordered BMPs in place.
For an authored simulation clock and per-frame motion receipts, follow
[sequence playback](sequence_playback.md) and use `sequence_video.py`.
The still-range tool refuses authored sequence clocks, camera rigs and
native motion sidecars. It never fabricates motion receipts.

First check the actual encoder. Select an unused range directory and
a new external MP4 path whose parent already exists.

```sh
python3 tools/sequence_video.py --preflight --encoder libx264
python3 tools/render_scene_frames.py scene.json --mode direct_light \
  --cli path/to/ray_tracing_render_headless --size 320 180 \
  --start 2 --count 4 --out new-range --render
python3 tools/render_range_video.py --range new-range --rate 24000/1001 \
  --output preview.mp4
```

For a pinned sequence, obtain `PIN` independently from the producer. Keep
the final `range_sha256` printed by the renderer as `RANGE_PIN` for the
optional independent completion check. This example requires 24 poses.

```sh
python3 tools/render_scene_frames.py observations --frames-pin "$PIN" \
  --mode glass_studio --studio-passes 4 --studio-exposure-ev 1.5 \
  --studio-card-gain 1.35 --size 320 180 --start 0 --count 24 \
  --cli path/to/ray_tracing_render_headless --out new-glass --render
python3 tools/render_range_video.py --range new-glass --range-pin "$RANGE_PIN" \
  --rate 24 --output glass.mp4
python3 tools/render_range_video.py --range new-glass --range-pin "$RANGE_PIN" \
  --rate 24 --output glass.mp4 --verify
```

Import the silent MP4 into Capture. Keep its adjacent `.mp4.json` receipt,
the original range and the sources at their recorded paths for replay.
Playback starts at zero. Picture i appears at i divided by the specified
rate, independently of simulation seconds. Every address is used once.
Identical pixels at distinct addresses preserve intentional holds. No
interpolation occurs. The default encoder is libx264. To choose MPEG-4
Part 2 use `--encoder mpeg4` for both encoding and verification. Both
profiles use lossy yuv420p with even dimensions. The tool verifies codec,
dimensions, every presentation timestamp, total duration and full decode.

The final `range.json` binds the run ID, `inputs.json` and `events.jsonl`.
Preflight alone, partial runs and older unsealed outputs are ineligible.
Rerender those ranges to obtain original completion evidence. The checker
verifies native requests, summaries, scene bytes, pinned dependencies or
ordinary explicit runtime mesh paths, and ordered BMP hashes. Other external
dependencies of editable scenes must remain stable. A separately recorded
range pin protects against rewriting the completion record. The movie receipt
stores each frame's relative path and request index. For pinned observations
each request includes its camera and source hashes and rational solver time.
For a persistent multi-frame RGB request the CLI reports the first and last
evaluated cameras only. Intermediate camera poses and solver times are not
inferred.

### Select reproducible defaults for pinned poses

With `--frames-pin`, both discovery and rendering default to the checkout
`config/` beside the tools. The working directory and its runtime settings
are ignored. Each native invocation runs in a fresh private directory with a
temporary copy of the selected scene, animation and material defaults.
Ordinary single-scene launches keep normal native lookup. The ordered
`--pose` route uses the same isolation as sealed observations.

- Use `--defaults-dir /absolute/path/to/config` on both commands to select
  your own `animation_config.json`, `scene_config.json` and `materials/`.
  Keep the six named presets from the checkout. For additional files
  [specify the native material slots](#bind-additional-material-presets).
- Alternatively set an absolute `RAY_TRACING_PROGRAM_ROOT` to use its
  `config/` and prefer each corresponding file in `data/runtime/` when
  present. Combining this with `--defaults-dir` is refused. Use a clean
  local environment. Absolute mesh cache roots and mesh pack cache policy
  are supported. Other optiC environment switches require a separate launch.
- Read `render_context.digest` from the probe's `modes.json`. Pass it as
  `--context-pin` to require the same defaults bytes on a later run. Use
  the same renderer and request arguments too. A producer pin covers its
  source files. The context pin covers the selected settings. The printed
  range pin binds those inputs and the actual native results.
- Keep the defaults at their recorded location through verification.
  New pinned ranges use `optic_render_range_v2`. The movie receipt includes
  the path, selected runtime filenames and hashes under
  `source.inputs.render_context`. No configuration documents are embedded.
  Verification checks current files and the context on every native event.
  Earlier v1 receipts remain verifiable with their original evidence only.

### Replay original RGB requests for a producer

For movie delivery, use `render_scene_frames.py`. It issues a fresh run ID
and relative output directory for each observation. When a producer joins
native evidence by its **original** run ID, use `replay_scene_frames.py`.
It copies only the sealed input files and frames.json to a new directory,
preserves the request bytes and uses each request's original size, integrator,
inspection, resources and output addresses. It never writes back to the source.

For example, from the renderer checkout, select a Disney V2 view with a
visible surface at (192,108). Set `CLI`, `SOURCE` and `PIN` to the executable,
observation directory and independent frames.json SHA-256. Choose fresh
output paths. To use checkout defaults, start without a forced program root.

```sh
unset RAY_TRACING_PROGRAM_ROOT
python3 -B tools/preflight_scene_modes.py "$SOURCE" --frames-pin "$PIN" \
  --cli "$CLI" --modes disney_v2 --size 384 216 --frame 11 --out discovery
CONTEXT=$(python3 -c 'import json; print(json.load(open("discovery/modes.json"))["render_context"]["digest"])')
python3 -B tools/replay_scene_frames.py "$SOURCE" --frames-pin "$PIN" \
  --context-pin "$CONTEXT" --cli "$CLI" --indices 11 12 16 \
  --probe-pixel 192 108 --out original
python3 -B tools/render_scene_frames.py "$SOURCE" --frames-pin "$PIN" \
  --context-pin "$CONTEXT" --cli "$CLI" --mode disney_v2 --size 384 216 \
  --start 11 --count 2 --render --out comparison
cmp original/output_000011/frames/frame_0000.bmp comparison/output_11/frames/frame_0000.bmp
```

Pass the same explicit defaults and material options to each command when
selecting a custom context. For a fixed macro derivative, include
`--macro-parent DIRECTORY PIN` on all three commands. A wrong settings digest
fails before replay. Use only the original numbered single-frame RGB requests
with local `output_NNNNNN`, summary and progress paths. A replay is a separate
producer check. Only the ordered range creates the seal for movie delivery.

Repeat `--probe-pixel X Y` for up to 64 distinct positions in top-left pixel
coordinates. All selected frames must resolve a Disney V2 shade at each
requested pixel. Split the replay into separate directories if the point of
interest moves. A background or light emitter can leave no surface shade.
Omit probes to replay a direct-light request. Never enable probe-only rendering.

For index 11, read `native11.json` and the `PIXEL_PROBE` shade lines in
`native11.log`. Compare the placement ID, mesh-local triangle and barycentric
coordinates against the expected target. Keep the printed SHA-256 of
`replay.json` independently. That file binds the CLI, context, request origins,
preflight and render summaries, filtered logs and BMP hashes. Use the
producer's join validator for its own placement and observation receipts.
Compare BMP and shade hashes across runs. Summary timings and paths can vary.

### Bind additional material presets

The six fixed filenames under `materials/` are `default.json` (0),
`mirror.json` (1), `rough_metal.json` (2), `glossy.json` (3),
`emissive.json` (4) and `transparent.json` (5). The native library has
16 slots total. Ordinary app launches still append extra JSON files in
directory enumeration order. For isolated `--frames-pin` and `--pose` runs,
supply the intended existing numeric IDs. One additional file can only be
slot 6. With two or more, specify every extra basename once, using consecutive
slots starting at 6. Keep the same flags during discovery and rendering.

```sh
python3 -B tools/preflight_scene_modes.py observations --frames-pin "$PIN" \
  --defaults-dir "$CONFIG" --material-slot 6 mint.json --material-slot 7 copper.json \
  --modes direct_light disney_v2 --cli "$CLI" --out material-check
python3 -B tools/render_scene_frames.py observations --frames-pin "$PIN" \
  --defaults-dir "$CONFIG" --material-slot 6 mint.json --material-slot 7 copper.json \
  --mode disney_v2 --size 320 180 --cli "$CLI" --out material-pass --render
```

Use a freshly built CLI. Confirm existing IDs from your original bindings
before choosing the order. The helper never rewrites saved IDs. Each active
custom assignment in `extensions.ray_tracing.authoring.object_materials`
must identify one object with a numeric `material_id` confirmed in the
native object audit. The usual object overrides still apply, including
`object_color` over preset base color. A preset's display name is descriptive
and can repeat. Case-equivalent filenames, conflicting numeric ID fields,
missing or duplicate bindings and excess files are rejected. The selected
slot mapping uses filename and content hashes in the context. A custom slot
does not inherit the special native transport of mirror or transparent merely
by copying its fields. Use the fixed transport slots for those effects.

### Render ordinary pinned RGB poses

Use a producer-sealed flat observation directory and an independently supplied
SHA-256 of its frames.json. This example uses five poses. Use a new output
directory for each invocation. Set RANGE_PIN to the printed range_sha256.

```sh
python3 tools/preflight_scene_modes.py observations --frames-pin "$PIN" --frame 0 \
  --modes direct_light disney_v2 --size 224 126 --cli "$CLI" --out rgb-check
CONTEXT=$(python3 -c 'import json; print(json.load(open("rgb-check/modes.json"))["render_context"]["digest"])')
python3 tools/render_scene_frames.py observations --frames-pin "$PIN" \
  --context-pin "$CONTEXT" --mode disney_v2 --size 224 126 --start 0 --count 5 --cli "$CLI" --out poses --render
python3 tools/render_range_video.py --range poses --range-pin "$RANGE_PIN" \
  --rate 24000/1001 --output poses.mp4
python3 tools/render_range_video.py --range poses --range-pin "$RANGE_PIN" \
  --rate 24000/1001 --output poses.mp4 --verify
```

Choose either `direct_light` or `disney_v2` explicitly. Both accept a pinned
v1 RGB source in either mode. The receipt records the source integrator
separately from the chosen mode. Neither requires glass. All selected poses
preflight before rendering. Every pose uses native frame zero with one sharp
sample, normalized time zero and denoising off. The invocation chooses the
size. The producer supplies the camera, resource budget and supported RGB
inspection controls (ambient, background brightness, environment mode and
preset, light intensity, radius, forward decay, fill and secondary sample counts).
Keep non-camera controls and resources constant. The helper checks the
native route, camera including zoom, requested overrides and each receipt.
It refuses unsupported source settings. See [pinned defaults](#select-reproducible-defaults-for-pinned-poses)
for the separate startup context. An explicit supported RGB inspection
setting takes precedence over the selected defaults.

Supported dependencies include explicit mesh paths, native curves, surface
field sources, texture channels and strand payloads under the sealed root.
Point sets, edge sets and layout curves are authoring helpers skipped by
native loaders. Use preflight to check actual scene and mode compatibility.
Attached volumes, authored sequence clocks and camera rigs need separate
evaluation. The range preserves rational solver seconds. With a presentation
table, each request origin also records the absolute source frame and PTS,
shot, camera sample and time, rate, observed state hash and object revisions.
Follow the pinned observation for evaluated geometry hashes. The MP4 starts
at zero at the explicit playback rate. A camera hold can span distinct solver
poses, and a solver hold can span distinct camera positions.

#### Changing materials at fixed geometry

Use the same pinned RGB commands for authored material observations. Keep
their original order even when two scene files or images are identical.
For six observations shown twice per second, set `--count 6` at render time
and `--rate 2` at encoding time. That produces three seconds of playback
regardless of elapsed model time. A water or cleaning event may update only
the observation record. No time interpolation, wet sheen, new corrosion
calculation or rigid timeline bake occurs here.

For shared draws the reader checks the assigned material row, per-object
graph and ray tracing extension together against the observation digest.
It checks the mesh, field source and selected channel hashes separately.
Deformed curves can have different rest and evaluated bindings. A retained
layout supplies the source part and placement mapping. Keep the producer
pin independent. These consistency checks cannot authenticate a replacement
manifest and all its assets signed off by an untrusted producer.

For `foundry_exposure/v1`, retain `exposure.json` and the authored layout.
The reader checks the event schedule, face table identity, target, authored
graph prefix, sampled field selection and recorded state digest. The producer
owns compilation from the active graph to the field images. The request
origin records `surface_history` with the observation state, channel digest
and material digest for each target. Use the sealed observations for details.

For a sealed `scheduled_exposure` range, retain both `plan.json` and
`exposure.json`. The recording pin identifies the plan. The origin separately
identifies its source library and exposure table. The reader checks target
assignments, active graph and field bindings, event steps, state digests and
the exact millisecond address requested at each presentation index. The
producer owns the response library, event model and prescribed age. The
renderer consumes the selected fields without deriving age from elapsed time.

Use the request count, including repeats, for `--count`. The observations
may be sparse, held or revisited. For example, eight requests ending with
a return to 500 ms produce eight frames at `--rate 2`. The final picture has
presentation time 3.5 seconds and observation time 0.5 seconds. Keep these
as independent stills when the fields change.

Explicit `trace_route` must use the native label and match the active route
without acceleration failure, fallback or parity mismatch. Use multiples
of four from 4 to 64 for `secondary_diffuse_samples_3d`. The tool rejects
normalized values that differ from the request. Match the pinned startup
context and CLI build when comparing pixels across runs.

An RGB observation using `surface_sampling.score_v1` requires a CLI that
reports `prepared_score_v1`. Older readers can accept the textures while
ignoring the authored scratch slopes. Current preflight and render check
each object's prepared pass count independently of the primary pixel audit.
This confirms preparation only. Check hit probes for visibility. New pinned
RGB range inputs set `score_readback` so movie verification repeats the
check. Older receipts without the marker retain their original guarantees.

A producer may also seal absolute age keys in `ages.json`. Keep the original
`parent.json`, projected `plan.json`, exposure table, selected face tables,
scenes and field assets in the range. The recording pin now identifies the
age keys. Each address selects the last key at or before the requested
millisecond. Before the first key, `origin.surface_history.age_sample.age`
is null. Repeated values can share a response even when elapsed time changes.
The reader verifies the keyed placement, graph control, event order, selected
response, source face support and image bindings. It does not infer or
accumulate an age, regenerate the fields, or compute the producer's ledger.

Use the producer project to edit material history and regenerate a new
sealed range. Native object motion baking does not carry graph or image
changes. The timeline registry includes a material roughness descriptor,
but the current runtime has no enabled material track consumer or keyed
resource selector.

#### Inspect a keyed named graph on one draw

A producer can seal a `named_history/v1` range with `graph_keys.json`,
`scenes/source.json`, evaluated scene files and referenced assets. Use the
ordinary pinned RGB commands. This profile needs neither an exposure ledger
nor a fixed macro derivative. For a six-request, 384×216 example, choose
fresh output paths and set `SOURCE`, `PIN` and `CLI` as above.

```sh
python3 -B tools/render_scene_frames.py "$SOURCE" --frames-pin "$PIN" --cli "$CLI" \
  --mode disney_v2 --size 384 216 --count 6 --render --out fields
python3 -B tools/render_range_video.py --range fields --range-pin "$RANGE_PIN" \
  --rate 2 --encoder png --output fields.mov
```

Use the renderer's returned `range_sha256` as `RANGE_PIN`. The example shows
each observation for half a second. The observed millisecond times may
repeat or run backward. In the movie receipt look under
`source.requests["0"].origin.surface_history.named_control`. Each entry
identifies the source and key plan, placement, part, draw, graph, control,
parameter path, observation tick, selected key index, absolute value, graph
digests, support and sampled resource hashes. Use the original-request
[replay command](#replay-original-rgb-requests-for-a-producer) to probe both
the edited surface and a separate peer.

The supported edit selects the last key at or before the observation.
The original named graph must be assigned directly to one draw and expose
the selected numeric history field. The reader reconstructs the control and
node change and checks the corresponding scene against the sealed source.
The geometry, surface mapping, compiled material rows, other draws and
peer field bindings stay fixed. Unchanged channel bytes keep the authored
file address. Two draws may already share an address in the source.

The producer evaluates the graph and supplies the compiled fields. optiC
checks their bindings and bytes against the independent seal. It does not
recompute the producer's graph-to-texture conversion. Different key values
can legitimately produce identical images. Retain every requested time
and use the lossless RGB movie or native BMPs to compare small changes.

#### Inspect multiple control tracks and draws

Use the same pinned render, replay and movie commands for
`named_history/v2`. A sealed `graph_keys.json` supplies `tracks`, ordered by
draw ID and then control ID. Each track identifies a placement, part and
draw, a directly assigned graph, a control and its numeric parameter path.
Control IDs and paths must be unique within a draw. Controls on separate
draws can have the same name. Use the producer to edit the plan and
regenerate the sealed range.

A selected draw can share its original mesh with an unedited plain indexed
peer. Keep the peer's original geometry reference, path, digest and material
row. Omit graph assignments, graph defaults and sampled surface fields on
plain peers, including empty aliases. The reader rejects competing
`objectGraph` or `graphBindings` entries and checks each material sample
against the source before applying any separately recorded placement.

Each `keys_ms` list contains strictly increasing nonnegative integer times
paired with finite absolute values. The first key must cover the earliest
observation. Selection uses integer milliseconds even above 2^53. Every
draw starts from its original graph and receives all its selected edits
before the reader checks the active graph digest. A hold of one draw's
complete set of values must preserve that draw's sampled response while
other draws can change. A hold of all values must preserve the runtime
scene. A later key can repeat an earlier value. Keep the separate key
indices in the record even when the fields match.

For a v2 movie inspect
`source.requests["0"].origin.surface_history.named_tracks.channels`.
There is one channel per selected draw in draw order. Its `controls` list
records each control ID, path, selected key index and value. The v1
`named_control` receipt stays unchanged. There is no v2 reader ceiling
of 32 keys or 256 observations. The number of rendered frames and film
size still determine render cost. The movie verifier accepts up to
1,000,000 addresses and requires even dimensions. Check a small span with
`--start` and `--count` before a long render.

#### Move a placement while editing its surface

Use a sealed `placement_material/v1` or `placement_material/v2` composition
as the input directory.
The ordinary pinned workflow reads both parents from that directory.
Keep `material.json`, the relocated requests under `material/`, `graph_keys.json`,
the original and placed scenes, `poses/` and `composition.json` together.

For example, to inspect the first two observations of a 384 × 216 Disney V2
composition and make a lossless two-frame review, run these commands from
the checkout. Supply the producer's frame pin, the local CLI and the agreed
defaults digest. Choose new output paths outside the source.

```sh
python3 -B tools/render_scene_frames.py "$SOURCE" --frames-pin "$PIN" \
  --size 384 216 --mode disney_v2 --cli "$CLI" --context-pin "$CONTEXT" \
  --count 2 --render --out "$RANGE"
python3 -B tools/render_range_video.py --range "$RANGE" --range-pin "$RANGE_PIN" \
  --rate 2 --encoder png --output "$MOVIE"
```

Set `RANGE_PIN` to the first command's `range_sha256` before running the second.
Use a `.mov` path and repeat the second command with `--verify` to recheck
each decoded RGB frame. For shade hits use the original-request replay
command with `--probe-pixel` at the projected positions of a known point.
Compare local triangle and barycentric coordinates. A moving point can
cross pixel centers, so exact agreement requires matched sampling locations.

In a movie receipt, `source.requests["0"].origin.seconds` is the material
observation time. Its sibling `composition` contains the two parent pins,
`material_index`, exact `placement_s`, the original material runtime hash
and each placement's sample index, tick and payload hash. Playback rate
is independent of both clocks. Repeated and reverse selections are valid.

The reader verifies the static v2 parent before recomputing each distinct
material and placement pair. Rigid tracks require contiguous little-endian
`world_pose_xyz` samples in metres and XYZ degrees at exact recorded ticks.
Scale stays fixed. Every moving placement needs complete catalog membership
and matching support. In v1 each moving placement also needs a material track. Native bounds and editable transforms
must agree with the projection. There is no pose interpolation or live
material evaluation here. A static peer can receive different indirect
lighting as another surface moves or changes color.

In v2 a plain mesh can move independently of another draw's material
keys. The producer must declare a nonempty, sorted `plain_motion` list
of unique `[placement, part, draw]` triples in `origin.composition`.
Each declaration identifies the sole member of a graph-free placement
and needs exactly one `placement_origin` writer. No material channel is
added for that mesh. Every selected placement time must land exactly on
all writers' sample grids. For example, writers sampled every quarter
second and every sixth of a second can meet every half second.

The same delivery commands accept a `scene_sequence_bake/v1` receipt
for either composition profile. The sibling plan must match the profile
and any plain motion declarations. Direct ranges still require the
independent frame pin. Camera derivatives retain the entire parent tag.

A compact plan with `mapping.hold` must expand to one identical row per
output frame. An explicit mapping list is checked in order. The raw
`plan.json` digest always covers the original bytes. For comparison to
`graph_keys.json`, the reader sorts a copy of the tracks by draw and
control and converts numeric control values to floating point, matching
the producer. Key times remain ordered integer milliseconds.

#### Play a sampled camera over moving, keyed surfaces

For a camera derivative marked `origin.composition_shots`, use its own
`frames.json` pin. Keep `parent.json`, the original requests under
`parent/`, the sampled camera files under `cameras/` and the placement
and material inputs together. Preflight and rendering take the sealed
child film dimensions automatically. A conflicting `--size` is rejected.

For example, to reproduce an 81-frame, 24 fps survey with the source
Disney V2 lighting, run the following from the checkout. Use fresh output
paths, the agreed render context and the pin for the camera derivative.

```sh
python3 -B tools/preflight_scene_modes.py "$SOURCE" --frames-pin "$PIN" \
  --cli "$CLI" --context-pin "$CONTEXT" --frame 34 --modes disney_v2 --out "$PROBE"
python3 -B tools/render_scene_frames.py "$SOURCE" --frames-pin "$PIN" \
  --cli "$CLI" --context-pin "$CONTEXT" --mode disney_v2 --count 81 --render --out "$RANGE"
```

Use the printed `range_sha256` for `RANGE_PIN`. Set `MOVIE` to a new
`.mov` path. For other shots supply the actual count and use the rational
rate in `presentation.rate`, for example `--rate 24000/1001`. Selecting
another rate explicitly retimes playback. A selected span keeps its original
presentation frame and shot offset in provenance. The new movie starts
at PTS zero.

```sh
python3 -B tools/render_range_video.py --range "$RANGE" --range-pin "$RANGE_PIN" \
  --rate 24 --encoder png --output "$MOVIE"
python3 -B tools/render_range_video.py --range "$RANGE" --range-pin "$RANGE_PIN" \
  --rate 24 --encoder png --output "$MOVIE" --verify
```

Each child request keeps the parent's observation, resources and lighting.
The reader rechecks the original placement and graph, the source sample
digest before conversion, position in metres after translation, forward
direction, zoom and request identity. The inspection camera uses a 55°
base vertical FOV with zoom derived from the sample's vertical FOV. Roll
and vertical views outside the native pitch range are unsupported. Source
near and far values are metadata. The native primary ray interval still
applies, including the 0.1 m near plane. Check actual hits and framing.

In the movie receipt, inspect each request's `origin.presentation`.
The four independent times are `pts_s` for presentation, `camera_s` for
the sampled camera, `placement_s` for the rigid pose and `simulation_s`
for the authored material observation. A static camera can span different
material keys. A camera move can reuse the same placed scene. The parent
pin is in `origin.composition_shots.source_pin`, the camera file pin in
`origin.camera_source.pin` and the pre-conversion sample digest in
`origin.presentation.sample_sha256`.

#### Animate the camera over material history

For a sealed material shot range, use the ordinary pinned RGB commands
with the producer's resolution and request count. Use the presentation rate
for movie delivery unless deliberately retiming. The camera can move during
a held observation and stay fixed across several material changes. A cut can
revisit an earlier observation. Per-shot camera sample time, observation
time and presentation time remain independent.

The reader checks the shot addresses, camera sample clock, repeated camera
bindings and observation times against the sealed report. The request
origin includes the original and rebaked history pins plus camera source
metadata. These hashes are producer declarations under the report seal.
To independently check them, retain the producer's camera sample file and
source history, verify their pins and rerun its projection checks. The
renderer evaluates the supplied inspection requests without resampling.

#### Reframe a sealed target and deliver lossless RGB

Use a producer-generated fixed inspection view with its original sealed
parent. Keep both independent frames.json hashes and both directories.
This example reads ten requests at their sealed resolution and shows each
for half a second. Use fresh output paths outside both inputs.

```sh
python3 -B tools/preflight_scene_modes.py "$VIEW" --frames-pin "$VIEW_PIN" \
  --macro-parent "$PARENT" "$PARENT_PIN" --cli "$CLI" --frame 0 \
  --modes direct_light disney_v2 --out checks
python3 -B tools/render_scene_frames.py "$VIEW" --frames-pin "$VIEW_PIN" \
  --macro-parent "$PARENT" "$PARENT_PIN" --cli "$CLI" --mode disney_v2 \
  --count 10 --out inspection --render
# Keep the range_sha256 returned by the renderer as RANGE_PIN.
python3 -B tools/render_range_video.py --range inspection --range-pin "$RANGE_PIN" \
  --rate 2 --encoder png --output inspection.mov
python3 -B tools/render_range_video.py --range inspection --range-pin "$RANGE_PIN" \
  --rate 2 --encoder png --output inspection.mov --verify
```

The reader reconstructs the inspection requests from their parent, including
the fixed draw binding, camera offsets in metres, vertical FOV, resolution
and request IDs. Producer script digests remain declarations under the view
pin. Non-request file hashes, observation order, materials and timing must
match the parent. An explicit size must equal the sealed dimensions.

A macro aim at or inside the 0.1 m native near plane is refused. Regenerate
the view from a greater distance with a narrower field of view to retain
framing. At fixed aspect, keep distance times tan(vertical FOV / 2) constant.
The aim can still be occluded. Check a native shade probe at the desired
pixel and compare its placement ID to the intended draw. The probe reports
both scene-wide triangle and mesh-local triangle indices. Neither alone
identifies the placement.

For any verified still range, the optional PNG MOV profile checks every
decoded RGB24 frame against the corresponding decoded native BMP and stores
ordered SHA-256 values in the adjacent .mov.json receipt. Verification repeats
the comparison and checks presentation timestamps, including holds and seeks.
The existing even-size range requirement applies. The default H.264 MP4
is lossy and can obscure small changes or introduce differences on holds.
The MOV preserves the 8-bit display image, without linear film or alpha.

#### Inspect a fixed region without movie compression

For small changes use the native RGB pixels. Keep the full movie and its
adjacent receipt, range, defaults and observations. Set `RECEIPT_PIN` to the
trusted SHA-256 of the **.mp4.json** or **.mov.json** file. The region uses top-left source
pixel coordinates in X, Y, width, height order. Choose a fresh directory
outside the range and sealed inputs. This example requires a film at least
153 pixels wide and 340 pixels high.

```sh
python3 -B tools/render_range_crop.py --movie poses.mp4 --receipt-pin "$RECEIPT_PIN" \
  --crop 105 300 48 40 --out detail
python3 -B tools/render_range_crop.py --movie poses.mp4 --receipt-pin "$RECEIPT_PIN" \
  --crop 105 300 48 40 --out detail --verify
```

The tool verifies the movie and source chain, crops each original BMP to
an unscaled RGB24 PNG using FFmpeg, and checks the decoded crop byte for
byte against the corresponding source rows. It records the original frame,
request index, exact PTS, observation seconds when present and source, PNG
and RGB hashes in `review.json`. It prints the SHA-256 of that manifest.
A repeated image still gets its own playback address. A fixed pixel window
does not track a moving object. Import the full movie into Capture and use
the PNGs for inspection. A directory without a completed, verified manifest
is incomplete.

### Project native glass and pinned observations

Use a V3 request overlay to leave the editable scene untouched.

```sh
python3 tools/render_scene_frames.py path/to/scene.json --mode disney_v3_spectral \
  --cli path/to/ray_tracing_render_headless --derive-glass --rgb-anchors \
  --workers 2 --out new-glass --render
python3 tools/render_scene_frames.py path/to/observations --frames-pin "$PIN" \
  --mode disney_v3_spectral --cli path/to/ray_tracing_render_headless \
  --derive-glass --profile optics.json --replace-native-lights \
  --start 0 --count 3 --workers 4 --out new-observations --render
```

Supply either a saved spectral_transport_v1 object or its contents in
`--profile`. Explicit rows win by exact ID. The helper fills missing rows
from transparent preset 5 with an explicit override, zero roughness, full
transmission, solid walls, IOR 1.0001–2.5, absorption distance 0.25–8 m
and packed color. Explicit native glass overrides legacy alpha and reflectivity.
Glass absorption color wins over object color. Unresolved bindings, extra glass
fields, partial transmission and rough glass require explicit optical decisions.

For gray use scalar extinction. For color, `--rgb-anchors` explicitly approximates
the spectral curve by treating B, G and R bytes divided by 255 as transmittance
at 450, 550 and 650 nm. Extinction is the negative natural logarithm of each
value floored at 1e-12, divided by absorption distance. This is an authoring
convention. Supply measured spectral coefficients directly when available.
Missing settings default to 32 samples, depth 10, seed 19 and zero photon passes.
Scene lights remain active unless an explicit profile light replaces them.
That replacement requires `--replace-native-lights` when scene lights exist.

For a pinned flat frames.json directory of mesh and plane observations, obtain
the independent SHA-256 pin from the producer. Start and count select consecutive
observation indices. Each pose uses native frame zero inside its own output
folder. Follow the ordered events.jsonl entries for image paths, solver times,
bindings and source hashes. Presentation cadence belongs to the edit.
The helper verifies declared inputs, carries over the inspection camera, checks
evaluated position, orientation and zoom, and records displaced RGB inspection
fields. Size, resources and spectral settings come from the new invocation.
Use a separate output directory. Keep sealed inputs unchanged throughout.

### Fast RGB glass inspection

Studio previews shade even tiles with no geometry so the directional
background stays continuous across the full image. Allow for the full
pixel budget even if the objects occupy only a small part of the frame.

Use the local headless CLI for a sharp Direct Light preview with deterministic
reflection and transmission branches. Choose one pass for blocking and four
for smoother contours. The helper defaults to one pass and preflights the
full range before rendering. Each request covers a single frame.

```sh
python3 tools/render_scene_frames.py scene.json --inspection camera.json \
  --mode glass_studio --cli path/to/ray_tracing_render_headless \
  --out new-preview --render
python3 tools/render_scene_frames.py path/to/observations --frames-pin "$PIN" \
  --mode glass_studio --studio-passes 4 --size 320 180 --start 6 --count 3 \
  --cli path/to/ray_tracing_render_headless --out new-impact --render
```

An optional camera.json contains the inspection object without a preset.
Pinned observations supply their own camera. Scene lighting applies in place
of source request overrides, which are listed in events.jsonl. For raw JSON
set `inspection.preset` to `glass_studio`, `render.integrator_3d` to
`direct_light` and `render.temporal_frames` to 1–4. Confirm the
`inspection.glass_studio` budget in the summary. The helper refuses to
continue without that receipt.

The default film budget is 2,073,600 pixels. For a larger film, supply
`--studio-pixel-budget` explicitly. Width × height × passes must fit
8,294,400 camera samples per request. For example, a 2560 × 1440 preflight
can use `--size 2560 1440 --studio-passes 2 --studio-pixel-budget 3686400`.
This trades passes for resolution. The summary reports camera samples and
the maximum number of glass continuations. These exclude light visibility
rays and acceleration work. Larger films also require more memory. Preflight
does not guarantee enough memory for rendering.

Try `--studio-exposure-ev 1.5 --studio-card-gain 1.35` to brighten a dark
preview. Exposure scales linear RGB across the whole image before display
mapping (−6 to +6 stops, default zero). Card gain scales the two fixed
studio patterns on glass escape rays (0–8, default one, zero disables).
Cards also follow the main light intensity clamped to [0,1]. To change
receiver lighting, edit the native lights. The helper accepts these controls
with pinned inputs and verifies their receipts. Raw inspection keys are
`studio_exposure_ev`, `studio_card_gain` and `studio_pixel_budget`.

For smooth round glass, optionally add `--studio-spheres spheres.json`
to either preview command. The file maps exact mesh object IDs to positive
**local** radii about the mesh pivot, for example `{"amber":1,"clear":0.5}`.
Raw requests use the same map in `inspection.studio_spheres` (nonempty,
under 4096 bytes in compact JSON). A local unit sphere uniformly scaled
by 0.18 has world radius 0.18. Translation and rotation use the evaluated
placement. This explicit approximation replaces facets and normals during
native TLAS tracing only. It can move silhouettes and reflections. The
editor, picking, saved assets and unlisted objects keep their original
geometry. Scene loading, world mesh preparation and BLAS setup still run.

Each selected ID must resolve to one closed, outward-facing plain glass
mesh with positive uniform scale. Avoid face materials, texture bindings,
material stacks and graphs. World radius must be in [0.0001, 100000] and
center distance from the world origin below 100 million radii. Vertex radii
must agree within one part per million, facet planes must lie at least
99% of the radius from center and the signed solid angle must match 4π
within 0.00001 steradians. Camera and pair clearance use the ideal sphere.
If preflight refuses an entry, omit that ID to keep the mesh. No inference
uses filenames or collision shapes. Verify `inspection.studio_spheres` and
`scene_acceleration_trace_summary` counters `studio_sphere_tests`,
`studio_sphere_hits` and `blas_calls`. Hits count candidate intersections
before final visibility. Analytic hits retain object and primitive identity
and have no triangle index or face attributes.

Opaque objects use Direct Light and consume no glass slots. The native input
loader supports [1,024 independent objects and mesh assets](scene_asset_storage.md#native-placement-compatibility). Transparent
objects require closed triangle meshes, an explicit solid glass transport
override, full transmission, zero roughness and IOR above one. Keep the
camera outside glass. When world bounds overlap, a bounded search checks
candidate separating planes against all mesh vertices. Every glass pair
and the camera must clear a one-micrometer margin. Touching, nesting and
overlaps are unsupported. Disjoint concave meshes or exhausted searches
can still fail. Simplify meshes or increase clearance for inspection.
For opaque framing checks, omit the preset and use plain Direct Light.
For spectral transport see the V3 workflow below and its separate
[material and source limits](spectral_surface_path.md#primitive-bindings-and-explicit-rows).

Exclude curves, volumes, emissive geometry, compound ingestion, adaptive
sampling, denoising, sampling windows, checkpoints and lobe sample overrides.

Glass uses native dielectric events and RGB absorption along each segment.
By default, fixed bright cards appear on rays escaping through glass. They help reveal
edges and do not light opaque surfaces. This preview omits indirect light
and photon caustics. Transmission runs first. Truncated branches contribute
black at depth eight, after 20 secondary continuations per camera sample or
below 0.002 peak throughput. Shadow work is separate. Expect darkening in
complex internal reflections, aliasing and some direct shadow noise.

### Author a studio environment

From the checkout root on a configured build host, build just the headless
target and render the supplied editable block and ellipsoid. This uses
mesh geometry throughout. Each invocation needs new output directories.

```sh
work=$(mktemp -d)
export RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT="$work/cache"
make -j4 BUILD_DIR="$work/build" ARCH_FLAGS=-O3 ray-tracing-render-headless
cli="$work/build/tools/cli/ray_tracing_render_headless"
d=tests/fixtures/studio_environment
python3 -B tools/preflight_scene_modes.py "$d/scene.json" --inspection "$d/camera.json" \
  --modes direct_light glass_studio --studio-environment "$d/cove.json" \
  --cli "$cli" --out "$work/discovery"
python3 -B tools/render_scene_frames.py "$d/scene.json" --inspection "$d/camera.json" \
  --mode glass_studio --studio-environment "$d/cove.json" --studio-passes 4 \
  --studio-exposure-ev 1.5 --size 320 180 --cli "$cli" --out "$work/preview" --render
echo "$work/preview/output_0/frames/frame_0000.bmp"
```

Keep the image and its associated range directory for movie verification.
The build and cache directories are disposable once local checks finish.
Replace the scene and camera for another composition. For pinned input,
replace the scene argument and `--inspection` pair with the observation
directory and `--frames-pin "$PIN"`. The input owns its camera. Mode
discovery sends the environment and optional `--studio-spheres` map only
to `glass_studio`. Successful receipts include the profile and model
explanation under `inspection.studio_environment` and
`inspection.studio_environment_model`.

Start with [Cove](../tests/fixtures/studio_environment/cove.json) for
narrow cyan and amber strips or [Pearl](../tests/fixtures/studio_environment/pearl.json)
for broad warm highlights. Omit the profile to retain the original
environment and cards. In raw requests, set `inspection.studio_environment`
to the profile object. Include the six required fields, use unique keys and keep
compact JSON under 4096 bytes.

| Profile field | Meaning |
| --- | --- |
| `lower`, `upper` | Linear RGB triples, each component 0–8. Camera and glass misses see a gradient from −Z to +Z, interpolated by (1 + direction.z) / 2. |
| `receiver` | Linear RGB multiplier 0–4 for opaque direct and ambient shading including views through glass. Use [1,1,1] for unchanged receivers. |
| `reflection`, `transmission` | Card gains 0–8 by the **last** reflection or transmission event on an escaping ray. Zero hides cards on that path. |
| `cards` | Zero to eight distant cards. An empty array gives the gradient alone. |

| Required card field | Meaning |
| --- | --- |
| `shape` | `rectangle` or `ellipse` |
| `azimuth`, `elevation` | World degrees from +X toward +Y (±360) and above the XY plane (±90) |
| `roll` | Degrees about the outward card direction (±360). At zero, card width follows increasing azimuth. |
| `width`, `height` | Full angular spans on the card centerlines, 1–160 degrees each |
| `feather` | Fraction of half-extent fading smoothly to zero at the boundary, 0.01–1 |
| `color`, `intensity` | Linear RGB triple 0–1 times scalar radiance 0–64 |

Cards add when a secondary ray escapes, before dielectric weighting and
camera exposure. Overlap adds radiance and can clip highlights. The
global `--studio-card-gain` also applies. Authored cards use their own
intensity independent of native lamp power. Direct camera misses show
the gradient alone. Cards cast no shadows, supply no indirect light and
do not contribute to diffuse shading. Native lights and visibility still
determine receiver shading. Receiver grading and separate card gains are
artistic approximations. A floor covering the frame hides the camera sky.

### Reflect objects and turn the studio cards

Add optional fields to a copy of Cove or Pearl. For example, use
`"receivers": {"plinth": 0.35, "panel": 0.8}` and
`"rotation_degrees": [0, 5, 5, 9]`. Replace the example keys with stable
object IDs from the scene. Supply the saved profile with
`--studio-environment` on `render_scene_frames.py` or
`deliver_scene_frames.py` in `glass_studio` mode. For authored animation,
nest it under `studio_environment` in the `--studio-profile` file.

* Each of 1–16 receiver IDs must resolve to one opaque primitive.
  The weight from 0 to 1 mixes the tinted local result with an ideal
  reflection in linear RGB. Zero retains local shading. One replaces it.
  Unlisted objects keep their shading and can occlude reflected rays.
  The same mix applies behind glass. It follows the hit normal, including
  on tilted surfaces. Cards are hidden on direct opaque reflection
  misses by default. Set `"receiver_cards": 0.001` with `receivers`
  to introduce faint bands. This 0–1 multiplier scales only the card
  contribution when the last bounce was opaque. The sky, reflected
  objects and subsequent glass events retain their own gains. This inspection override leaves material roughness,
  coating, authored lights, camera and saved scene unchanged.
* Positive angles rotate all distant cards around world +Z from +X toward
  +Y, preserving elevation and roll. The vertical gradient is invariant.
  Use a single number or up to one million absolute degree samples within
  ±360000. Array indices are zero-based source frame addresses, including
  on a seek. The example holds at 5° on frames 1 and 2. Skipped timeline
  frames hold the whole sampled picture. No interpolation or accumulation
  occurs. Render each frame to sample every angle.
* A raw native single-frame request takes a scalar angle. The 4096-byte
  limit applies after evaluation. Retain the profile, plan or range inputs
  with the original source pins. Check the resolved
  `inspection.studio_environment` and `studio_receiver_model` in the
  native summary. Range verification compares each angle against the
  retained profile. Reuse the same profile and addresses to replay.

Each path can reflect once off a selected opaque object. Reflected glass,
light hits, visibility and sky use the existing studio continuation.
Transmission runs first. Depth 8, 20 secondary rays per camera sample and
the 0.002 throughput cutoff still apply across all branches. A large
receiver can add a ray for nearly every sample plus glass branches and
shadow work. Sharp cards can clip or alias. This RGB preview does not
solve rough reflection, indirect diffuse illumination or caustics.

### Batch stills that share meshes

Use the local opt-in batch when a scene has different cameras or
studio cards at different addresses. Start with a pinned, preflight-only
`render_scene_frames.py` range using `--mode glass_studio` and an explicit
studio environment. Use an absolute CLI path from a build that advertises
`--studio-batch`. Keep the original inputs and independent pins.

```sh
tool=tools/studio_still_batch.py
pin=$(python3 -B "$tool" pack "$preflight" --frames-pin "$frames_sha" \
  --indices 4 7 8 --out "$fresh_directory") || exit 1
receipt=$(python3 -B "$tool" run "$fresh_directory" --pin "$pin" --cli "$cli") || exit 1
python3 -B "$tool" verify "$fresh_directory" --pin "$pin" --receipt "$receipt"
```

By default the packer verifies source observations and copies one scene, each named
relative mesh dependency once, and ordinary v1 requests. Only the scene
path changes unless you explicitly add `--size WIDTH HEIGHT` to pack for
a resolution derivative. Retain the returned SHA-256 pins separately.
The directory can move before execution. Use a fresh private directory
with trusted inputs and no concurrent writers. Matching native runtime
configuration is still required.

The default native command used by run is `"$cli" --studio-batch --render 4 7 8`
from inside that directory. Use `--preflight` alone on a separate fresh
copy for inspection. Native mode does not verify the packer's manifest.
Use the wrapper for input and output verification. This is a local still
receipt, separate from a movie, range or managed queue receipt.

For sealed named surface histories, pack also copies the original support
meshes, evaluated meshes and referenced field images under
`assets/surface_fields/`. The packer records the pinned observation's
`field_objects` in each batch row. It checks each draw against the shared
object index, material assignment and surface history state. Verify checks
the retained dependencies, native material slots, audited object IDs and
prepared score pass counts. Keep the independently trusted frames and
batch pins. Replacing the manifest and its trusted pin breaks that chain.

Use a separate pack for each change to a named graph, channel, dependency,
or retained layout. A single index is supported. A later hold or seek
can reuse the same scene. The local worker requires the Python verifier
for these checks. Managed worker and external grouping support must be
qualified separately.

For changing poses, add `--poses` to pack. This selects
`optic_studio_poses_v1` and the native `--studio-poses` mode. Each
`scene_N.json` is the exact source observation with its own digest.
Translation, rotation and derived shared-object bounds may differ.
Split when the object list, materials, scale, mesh bytes or other
fields change. Each distinct relative mesh path is stored once.

New still and pose packs use v2 manifests. The packer verifies the pinned
preflight defaults again and copies the selected settings, six presets,
additional pinned slots and canonical identity into `config/`. Keep this
directory with the pack when moving it. It can contain private settings.
The native batch binds its program root to the pack, rejects local runtime
overrides and verifies the snapshot before and after each operation.
The manifest, indexed native summaries and receipt must agree on
`context_sha256`. Verification needs the original independently retained
pins. A change outside the packed snapshot after packing does not change
its settings. Rebuild the preflight and pack to select different defaults.
For independent singles use the same pinned launch context. Legacy v1
packs still use ambient defaults and provide no configuration evidence.
Repack from pinned preflight inputs to obtain that guarantee.

To qualify a **local** native worker on either type of fresh pack,
build `ray-tracing-worker-runtime` alongside the headless renderer and
add `--worker "$worker"` to the run command. The wrapper calls the
worker in the pack directory with `studio-local --message batch.json
--pin "$pin" --render-cli "$cli"`. It checks the returned worker and
renderer digests, ordered addresses, camera, studio settings, summary
hashes and indexed BMPs. Only use the receipt pin after the wrapper
exits successfully. Use verify with that independently retained pin.
This trusted local test entry point has no managed capability negotiation,
lease, cancellation or queue integration.

For a local one-worker run, use these command-scoped defaults on a
fresh pack of v1 requests that omit the `resources` object. An explicit
`resources` object takes precedence over all three defaults.

```sh
receipt=$(CODEWORK_RAY_TRACING_DEFAULT_MAX_WORKERS=1 \
  CODEWORK_RAY_TRACING_DEFAULT_CPU_PERCENT=25 \
  CODEWORK_RAY_TRACING_DEFAULT_RESERVE_CPU_COUNT=1 \
  python3 -B "$tool" run "$fresh_directory" --pin "$pin" \
    --cli "$cli" --worker "$worker") || exit 1
python3 -B "$tool" verify "$fresh_directory" --pin "$pin" --receipt "$receipt"
```

After receipt verification, check each indexed preflight and render
summary for `resources.has_budget=true`, `max_workers=1`, `cpu_percent=25`
and `reserve_cpu_count=1`. Require each render's
`render_stats.temporal_tile_scheduler_actual_workers` to equal 1.
Preflight performs no rendering. These settings limit renderer worker
selection. OS CPU affinity and host capacity reservations are separate.

* Use 1–16 strictly increasing source indices from 0 to 2147483647.
  Addresses can skip. Use matching dimensions and pass count. Supply
  explicit camera position, aim and zoom at each address.
  Change camera and evaluated environment values per request. Split
  at unsupported scene changes. Nested asset dependencies, sampling windows,
  video, progress overrides, attached volumes and compound inputs
  are outside this route.
* One process preflights all requests, then renders sequentially
  using the existing still pipeline with its normal validation.
  Native sampling remains at frame zero. Address N owns
  `request_N.json`, `preflight_N.json`, `render_N.json` and
  `output_N/frames/frame_0000.bmp`. Use the receipt's ordered indices
  and hashes. No inter-frame interpolation, pixel reuse or guarantee
  of persistent acceleration structures.
* Stop on failure. Retain partial evidence and retry only in a fresh
  directory. An incomplete batch has no verified receipt. No worker
  submission, scheduler reservation or package change is performed.

### Stabilize studio shadows

Omit `--studio-shadow-mode` for the original Direct Light shadow sampler.
To try a fixed pattern, append `--studio-shadow-mode stable_disk` to
either studio example above. Use `stable_chord` for the same sampling
with distance-dependent glass shadows. In raw JSON set
`inspection.studio_shadow_mode`. Confirm that field and
`inspection.studio_shadow_model` in the native receipt. These options
require `glass_studio` and are independent of the card and sphere maps.

- `stable_disk` uses pairs of opposite points in equal-area radial strata
  over the existing projected disk of a sphere lamp. A golden-angle spiral
  fixes their orientation across camera motion and changes in hit or light
  position. The projection rotates with the direction to the lamp and
  has a basis seam near world −Z. It samples eight points at one pass
  or four per pass for two to four passes, with no visibility-based early
  stop for those lamps. Other source samplers retain their native behavior.
  The original one-metre minimum absorption path through solid glass remains.
- `stable_chord` also measures the straight segment inside each solid
  on visibility rays for all lamps. It applies the existing RGB Beer
  absorption using the resolved material distance and tint. It handles a
  first exit from a flush receiver, checks matching entry and exit surfaces,
  and excludes air between separate solids. A missing or mismatched exit
  or exhausted 24-boundary walk blocks the connection. Use consistently
  outward-wound closed shells, keep lamps outside glass and avoid details
  near the 0.1 micrometre crossing tolerance. The native authoring importer
  clamps glass absorption distance to 0.25–8 metres.

These are direct visibility approximations. Glass shadows do not follow
bent rays, include interface Fresnel losses or reconstruct caustics. Thin
glass paths can look much lighter in `stable_chord`. Fixed samples can
leave steps in hard penumbrae, especially with opaque blockers. Inspect
moving frames as well as stills. For diagnostic runs set
`inspection.render_trace_cost_ledger_enabled` to true. Compare
`direct_light_visibility_policy.evaluated_samples` and
`ray_class_counts.direct_light_visibility` in `render_trace_cost_ledger`.
One sampled light position can require several visibility rays. Geometry
traversal counters also include work outside this ledger.

## Selecting a qualified renderer

For opt-in, single-image physical exposure using an authored continuous timeline, see
[local V3 physical shutter stills](v3_physical_shutter.md). This route has its own
versioned request and exposure receipt. The [desktop and sealed worker workflow](v3_physical_shutter.md#render-panel-and-mcp) uses that same native capture planner.

For ordinary opaque spectral indirect lighting, see the [V3 surface path workflow](spectral_surface_path.md) and [backend contract](spectral_transport_backend.md). Native rendering, editor jobs and local headless v2 requests share the versioned quality default, scene policy and diagnostics. Explicit per-object spectra, native RGB adapters, mesh geometry and a homogeneous scattering medium are supported within the documented limits. The prism calibration and glass photon-map estimator remain separate routes.

Disney V3 Spectral is available on the local headless route using a v2 request
with a saved/default ordinary scene profile or explicit calibration spectra. The completed render reports its execution settings in `spectral_execution`.
The local film uses one pass for one frame. For an ordinary local surface-path render,
set `"resources": {"max_workers": 4}` at the request root to trace eight-row bands
in one process. The worker limit accepts integers from 1 through 64. The CPU
budget and band count cap the pool size. The completed receipt reports the
actual count in `spectral_execution.film_threads`. Omitting the budget retains
serial rendering. An ordinary V3
request can set `render.start_frame` to render an absolute authored frame
address, including the camera's focus track at that time. The request may spell
out `temporal_frames: 1`, `frame_count: 1`, `denoise_enabled: false` and
`use_tiled_renderer: false`. Additional temporal passes, tile scheduling, denoise and checkpoint/resume require a different route. Detached
submission rejects spectral requests before creating a job. Worker protocol v1
reserves optional capability bit 7 for spectral transport.

For an imported ParticleSim recording, a sharp V3 still can specify an exact fractional presentation frame with `render.recorded_subframe`. At 24 fps, `"start_frame": 2, "recorded_subframe": [2, 5]` selects 0.1 s. Use the same saved shot and image dimensions as the desktop optical check. [Recorded observations and the cloud inspector](particle_recording.md#render-a-pinned-observation)

The scene snapshot and worker export tools can prepare an ordinary V3 still
with a saved `surface_path_v1` profile and raw linear components. They
preserve the selected camera and use the same pinned dependency manifest as
RGB. V2 carries one serial frame and one temporal pass. Its output object
contains only `root` and `overwrite`, with the summary and progress paths
bound inside the worker attempt. An exported input bundle is source-side
preparation. Running it on a worker requires a qualified package and worker
materializer that both accept the V2 request.

For an explicit experimental render-then-HDR workflow, use
[`tools/spectral_render_denoise.py`](spectral_denoise.md#one-command-experimental-local-still-workflow).
It composes the ordinary local raw V3 render with a separate verified OIDN
postprocess, retaining raw output. Native `denoise_enabled` remains false;
this does not enable detached/remote V3 jobs or establish feature preservation.

The editor's New Scene command seeds Direct Light. To create new scenes with
the RGB Disney V2 preset, start the editor with
`OPTIC_NEW_SCENE_INTEGRATOR=disney_v2`. Set this to `direct_light` to roll
back. The editor saves the selected preset in
`extensions.ray_tracing.editor_render_integrator_v1`. Opening a saved scene
uses its own preset. Older documents use their historical rendering settings.
The panel still offers an explicit per-render selection. Existing readers use
their own historical settings when they ignore the additive editor preference.
The native editor also accepts `disney_v3_spectral` as a new-scene preset.

### Render a spectral frame in the editor

In the Render workspace, open **Render frame**, then cycle **Direct Light → Disney V2 → Disney V3 Spectral**.
The main 3D integrator menu also includes V3 immediately after V2. In the frame panel select one of the following.

| V3 control | What the frame uses |
| --- | --- |
| Scene transport | The saved/default qualified scene policy. Ordinary opaque scenes use spectral GI with explicit spectra or labeled RGB source/material adapters. A saved glass photon-map scene retains that estimator. |
| Surface photons | Spectral emitters, the named closed glass mesh, receiver planes and a wavelength-resolved surface photon map. The renderer omits the participating volume and can run with its file offline. |
| Surface + volume | The same surface instrument plus the selected spectral medium. A VF3D input supplies the density grid and frame identity. Its absorption and scattering spectra come from the scene profile. |

For photon modes, place the v2 request’s `spectral` object at
`extensions.ray_tracing.spectral_transport_v1` in a meter-scale scene. Use a surface map with
`enabled: true`. Use the profile’s sources for a photon scene and leave the ordinary light list empty. Volume paths resolve relative to the scene file. The supported glass, emitters,
sensors, receivers and volume coefficients follow the contracts below. Use this spectral volume
attachment with V3. RGB atmosphere attachments use the legacy integrators.
The normal 3D menu loads the saved profile when present and uses `surface_path_v1`
otherwise. The editor panel overrides selection for one native frame job.
Ordinary V3 uses its spectral display transform through both native and headless
paths, without an additional desktop tone transform. Photon and calibration
instruments keep their declared film/display contract.

The scene profile currently supplies measured optics, emitter parameters, volume asset and photon budget.
The panel controls integrator, scene transport/deposition mode, ordinary camera
samples (**0=scene**), photon budget per source (scene, 16,384, 65,536 or 262,144)
and photon exposure relative to the scene (−1 through +2 EV). Use an explicit
optical profile for dispersive glass. `legacy_direct_v1` is the explicit saved
rollback to the historical direct spectral approximation.
The editor job receipt records the selected mode, surface deposits, volume scatter events, VF3D frame digest
and verified image SHA-256. The native UI regression is `tests/integration/test_editor_spectral_render.py`;
pass the workspace visual-test binary via `--binary` and a fresh directory via `--output-root`.

Run `make test-headless-spectral-compatibility` to exercise the renderer and
local worker contract. For the 512 × 288 default-qualification measurements,
run `python3 tests/integration/measure_spectral_default_budget.py --cli <renderer> --output <new-report.json>`
on macOS or Linux. The report includes full-process wall time and peak resident
memory, three warmed timing samples and two independent higher-budget
references for per-band receiver power and center-pixel radiance.

## Participating volumes in headless Disney V3

The [slab request](../tests/fixtures/spectral_volume/request.json) illuminates
a participating medium with two spectral lines and renders the light scattered
toward the camera. From the checkout, build `make ray-tracing-render-headless`
and pass `--request tests/fixtures/spectral_volume/request.json --render` to the CLI.
Use `make test-headless-spectral-volume` for radiometry and simulation input checks.

Add `participating_volume_v1` to the `spectral` block of a v2 surface-map request
with `surface_map.enabled = true`. The medium occupies the exterior portion of
its domain. One optional closed dielectric uses its own interior optics. Omit
`glass_id`, `glass`, `glass_roughness` and `constant_ior` together for a scene
with only matte planes. At least the named receiver plane is required.

| Field | Meaning |
| --- | --- |
| `kind` | `homogeneous`, `vf3d_density` or `water_heightfield` |
| `sigma_a_per_m`, `sigma_s_per_m` | Separate nonnegative piecewise-linear absorption and scattering coefficients in m⁻¹ at unit density. Each table has 2–32 increasing `[vacuum_nm, value]` pairs spanning exactly 380–780 nm. |
| `g` | Henyey–Greenstein mean cosine in [−0.99, 0.99]. Zero is isotropic, positive is forward scattering. |
| `mie_phase_path` | Full-angle phase table for a homogeneous volume or VF3D density field with box reconstruction. Supply this field in place of `g`. Paths resolve relative to the request. |
| `cell_m` | Base photon bucket and averaging scale; also the evaluation spacing unless `reconstruction_cell_m` is set. Adaptive support may widen to twice this scale. Refine it together with the photon budget. |
| `reconstruction_cell_m` | Optional experimental continuous/adaptive evaluation spacing, from `cell_m / 2` through `cell_m`. Photon buckets, averaging widths and adaptive count selection retain `cell_m`. Omission preserves legacy behavior. Finer independent spacing currently requires rectangular occupied components, refuses intersecting mesh obstacles, normalizes each photon kernel over its component, and retains the 256 MiB reconstruction budget. |
| `bounds_min_m`, `bounds_max_m` | World-space XYZ corners, required only for the homogeneous box. Density inside is one. |
| `source_path`, `frame_index` | Required for simulation inputs. Paths resolve relative to the request. The decoded frame must match the requested nonnegative index. |

### Tabulated Mie scattering

The table is a regular text file with whitespace-separated values. Start with
`optic_mie_phase_v1 B N` where `B` is the number of wavelength bands (2–16)
and `N` is the number of angular nodes per band (3–32,769). For each band,
write its vacuum wavelength in nanometers followed by exactly `N` nonnegative
phase densities in sr⁻¹. Wavelengths increase from exactly 380 to 780 nm.
Angular nodes run from backscatter to forward scatter with cosine
`mu[i] = -cos(pi * i / (N - 1))`.

Each band's piecewise-linear integral over solid angle must be within 0.5%
of one. The renderer normalizes the table and uses the same distribution
for photon direction sampling and camera radiance. Between wavelength knots
it linearly mixes their normalized phase functions. Use enough wavelength
and angular nodes to resolve the droplet distribution of interest. The phase
table and the per-meter extinction coefficients are separate inputs.

The participating-volume digest includes the loaded normalized phase values.
The source qualification fixture uses the Particle Sim sphere oracle to
generate a five-band, full-angle table and checks its rainbow against the
independent droplet-angle reference.

### Experimental analytic reconstruction and local integration

`reconstruction: "kernel"` evaluates normalized, photon-centered tensor tents
without a global fine reconstruction lattice. It reuses admitted occupied
components and the convex-mesh face partition, including clipped normalization
and opposite-face restrictions. The original box, continuous and adaptive modes
retain their behavior. Kernel mode does not accept `reconstruction_cell_m`.

Optional kernel-only fields:

- `higher_scatter_support_m`: requested wider bandwidth for sparse higher-order events,
  between `cell_m` and `64 * cell_m`. First scattering retains its dense/sparse
  base support; dense higher-order events also retain the base support. This
  setting never narrows the existing dense/sparse bandwidths.
- `local_refinement_v1`: `bounds_min_m`, `bounds_max_m`, and positive `step_m`
  no greater than `cell_m`. This refines camera integration inside an explicit
  world-space box. It changes neither the VF3D extent nor the density or photon
  support. The analytic source field is shared across the box boundary, so no
  coarse/fine field blend or extra photon energy is introduced. The box does
  not automatically follow an animated camera.

For example, a 2 mm base scale can use `step_m: 0.00025` in a small focus region
while retaining the full VF3D asset. Reconstruction-owned storage stays under
256 MiB; the optional achromatic candidate cache falls back to the scalar BVH
when unavailable or full. This is an opt-in qualification mode, not a default.

The existing `surface_map.gather: "adaptive_scattered"` additionally accepts
`scattered_support_m` (between the receiver radius and 64 times that radius,
with a 1 m parser ceiling) and `scattered_neighbors` (4–64, default 16).
These choose sample-point k-nearest bandwidths for scattered receiver deposits
only. A separate coarse index covers those footprints; unscattered caustics
retain the original radius. Expanded supports are capped by finite receiver
edges and conservative clearance to other geometry. Each kernel retains unit
area normalization. These controls trade spatial bias for lower variance;
qualify beam detail and energy for the intended scene. They do not change
photon transport or remove the participating volume.

For example, use this medium with the water fixture from a request alongside the slab request.

```json
{
  "kind": "water_heightfield",
  "source_path": "../water_body_boundary/manifest_valid.json",
  "frame_index": 0,
  "sigma_a_per_m": [[380, 0.1], [550, 0.2], [780, 1.5]],
  "sigma_s_per_m": [[380, 0.4], [780, 0.1]],
  "g": 0.3,
  "cell_m": 0.05
}
```

For VF3D, set `kind` to `vf3d_density` and point to a raw frame, pack, or
VF3D manifest, for example `../scene_project_worker_snapshot/assets/vf3d/active/manifest.json`
at frame 0. Density multiplies both coefficients. The native importer supplies
the metric grid, frame time, trilinear density and masked samples. For PhysicsSim
water, use a manifest with a validated closed `water_body_boundary_v1`. Density
is one between the bottom and resolved triangular top surface. The native
closure supplies the inset, dry-column policy and simulator Y to scene Z mapping.
This input describes occupancy in the exterior optical medium. A separate
dielectric supplies refraction. Each request selects one static simulation frame.

Forward paths sample an optical depth, consume it along the ray and scatter or
absorb at the collision. The photon retains its vacuum wavelength. Camera and
shadow paths integrate Beer–Lambert extinction. Camera radiance includes the
normalized phase-weighted collision flux per reconstruction-cell volume, integrated
along the camera path. The estimator includes repeated scattering and caustic
light entering or leaving glass. The grid averages emission within each cell,
so a small cell and a sufficient photon count matter near sharp density boundaries.
The reference route bounds each spatial axis at 4096 cells, the retained map at
1,048,576 scattering events and a path at 1024 combined volume/surface steps.
Exceeding a work bound fails the request. Existing beam and brick implementations
apply to their separately qualified renderer routes.

The JSON summary adds `spectral_volume`. It reports the field digest, observed
source and selected-frame SHA-256 values, frame/time metadata and a per-band power
ledger. Terminal watts are classified as absorbed in the volume, received on a
plane, escaped, limited at a dielectric, or net optical loss at surfaces. First and
higher scattering orders count interaction power, which can exceed launched
power when a path scatters repeatedly. Rendering also reports center-pixel
single- and multiple-scattering radiance before exposure and sensor response.

## Disney V3 spectral emitters, sensors and materials

The [solar disk request](../tests/fixtures/spectral_optics/request.json) renders a
5770 K blackbody through the prism with a finite angular radius and two simultaneous
sensor readings. Build the headless CLI and pass
`--request tests/fixtures/spectral_optics/request.json --render`. Run
`make test-headless-spectral-optics` for the metamer, emitter, sensor, rough glass,
procedural texture, optical thickness and incidence checks.

**Emitters.** Each `spectral.surface_map.sources[]` entry accepts the S3 line and
continuum tables below, or a `spectrum` object with one of these types. All generated
spectra normalize to `visible_watts` integrated over 380–780 vacuum nm.

| Type | Fields and interpretation |
| --- | --- |
| `blackbody` | `kelvin` from 500 to 100000. Uses Planck wavelength density on a 4 nm grid. |
| `gaussian_mixture` | `peaks` contains one to four triples of center nm, standard deviation nm (0.01–400), and nonnegative relative peak height. Each peak contributes nodes at half-sigma intervals. The tabulation tapers to zero beyond six sigma. Use the exact-line input for atomic power. |
| `rgb_approximation` | `linear_rgb` contains three values in [0,1]. The explicit compatibility model weights 610, 545 and 455 nm Gaussian primaries of 20 nm standard deviation. Measured SPDs can use the continuum table directly. |

Set `angular_radius_deg` on any source to give its planar aperture a uniform-radiance
angular disk. Zero gives a collimated source. A solar radius of 0.265° gives a 0.53°
diameter. Forward paths sample a uniform projected angular disk (cosine-weighted solid
angle). Direct illumination integrates 64 equal projected-area samples with aperture
and visibility tests. Atmospheric absorption and sky radiance require separate inputs.

**Sensors.** The optional `spectral.sensors` array accepts one to four scalar
channels. Each has a `type` of `radiometric` or `quantum_efficiency` and a
piecewise-linear `response` table of two to 32 `[vacuum_nm, sensitivity]` pairs.
Use increasing wavelengths with endpoints 380 and 780 and sensitivity in [0,1].
All channels integrate the same band radiance in one render. The radiometric result
has units W m⁻² sr⁻¹. The QE result has units electrons s⁻¹ m⁻² sr⁻¹ and multiplies
energy by λ/(hc) once, with λ in meters. Results appear in request order in
`spectral_center_sensor_signals`, before exposure. Optional zero-based
`spectral.display_sensor` displays that channel as grayscale across the frame.
Choose exposure for the selected units. The default display and independent raw
XYZ measurement use the CIE observer. Band midpoints approximate continuum integrals.

**Materials.** These optional fields belong to `spectral` when using the surface map.

| Field | Behavior |
| --- | --- |
| `exterior_ior` | Constant index of the surrounding medium (1–3, default 1). Source and camera begin in that medium. Glass and exterior indices use the same reference. |
| `glass_roughness` | Zero selects smooth ballistic transmission and TIR. Positive values up to 1 use the native solid dielectric Smith GGX reflection/transmission sampler with α = roughness². The camera averages 16 seeded paths through rough interfaces per band. Forward samples carry flux and camera samples carry radiance. |
| `receiver_reflectance` | Bounded 380–780 nm table in the same format as sensor response. Multiplies direct and gathered Lambertian radiance on the named receiver. |
| `receiver_texture` | `scene_rgb_approximation` opts the named receiver into the native matte material and procedural texture at each camera hit. RGB channels from the native material are interpolated at 455/545/610 nm, held at the endpoints and clamped to [0,1]. This factor multiplies the spectral reflectance curve. |

Texture authoring can use a single named matte receiver entry in
`extensions.ray_tracing.authoring.object_materials` with its packed object color
and native procedural controls (none, rust or fog). Additional receiver planes
keep their neutral response. The transport contract has one closed dielectric
and one homogeneous exterior. Sensor, display and terminal receiver color can
change independently of the incident-flux map. Preflight lists the effective
source models and the explicit RGB receiver approximation.

## Local Disney V3 two-surface diffuse calibration

A v2 `disney_v3_spectral` request can opt into a single diffuse bounce between
two finite rectangular planes. This is a local headless calibration route.
Use a meter-scale runtime scene with a named receiver and panel, optionally
with opaque rectangular blockers (at most eight planes total). The two named
planes use explicit, one-sided Lambertian reflectances. Do not supply scene
lights, object material extensions, photon maps or participating media in this
profile.

Example `spectral` block:

```json
{
  "receiver_id": "receiver",
  "receiver_reflectance": [[380, 0.8], [780, 0.8]],
  "origin_m": [0.4, 1, 0],
  "lines": [[450, 1], [610, 1]],
  "exposure": 50,
  "selected_pixel": {"x": 4, "y": 4},
  "diffuse_bounce_v1": {
    "panel_id": "panel",
    "panel_reflectance": [[380, 0.02], [450, 0.02], [610, 0.8], [780, 0.8]],
    "grid": 32,
    "indirect": true
  }
}
```

The source is an isotropic point with total radiant power in watts for each
discrete vacuum wavelength (nm). Reflectance curves span 380–780 nm and are
bounded by 0 and 1. The panel uses deterministic midpoint area quadrature
with `grid` samples along each axis (4–64). The request caps
`width * height * grid * grid` at 4,194,304. Set `indirect: false` for the
same profile's direct-only control. Test with `make test-headless-spectral-diffuse`.

For environment illumination, replace both `origin_m` and `lines` with a
`sky` object. The sky emits constant radiance inside the specified angular
cap and zero outside it. The axis points from the scene toward the sky.
A 90-degree half angle describes a hemisphere.

```json
"sky": {
  "axis": [-0.6, 0.8, 0],
  "half_angle_deg": 10,
  "grid": 16,
  "radiance_lines": [[450, 1], [610, 1]]
}
```

Each line gives a vacuum wavelength in nm and radiance in W/m²/sr.
The axis is normalized. Half angles range from 1 to 90 degrees and the grid
ranges from 4 to 64 cells along each angular coordinate. Equal solid-angle
cells sample incoming directions, with opaque-plane visibility and cosine
weighting at the receiver and panel. The sky profile also caps
`(width * height + panel_grid²) * sky.grid²` at 4,194,304. The selected-pixel
report gives the source `sky_radiance` per line and the
`direct_geometry_per_sky_radiance` and `indirect_geometry_per_sky_radiance`
transfer factors. The scene background remains black in this calibration route.

The optional `selected_pixel` accepts one zero-based in-film pixel. It reports
unexposed XYZ and signed linear RGB, direct and bounced radiance per wavelength
line, the geometric transfer, and panel visibility counts. The probe also
works for single-map v2 requests (without progressive sampling). For maps it
reports direct surface, photon surface, first and higher volume scatter,
camera throughput and interface counts, gather candidates and the largest
surface deposit per band, including the source index and map record index
relative to the existing map key. Band values are integrated radiance in
W/m²/sr; `width_nm: 0` identifies an exact line. The reported map record is
not a complete photon path history. Adding a probe does not affect the
sampling, map key or displayed image.

## Spectral display and linear film controls

A local V3 single-frame request can set these optional fields in `spectral`.

| Field | Value | Effect |
| --- | --- | --- |
| `display_transform` | `"spectral_soft_v1"` | Compresses out-of-gamut colors toward neutral at constant luminance, then rolls off highlights with a common scale for the RGB channels before sRGB encoding. |
| `surface_observer` | `"deposit_wavelength"` | Uses the exact vacuum wavelength of each gathered surface deposit to form XYZ. Requires an enabled surface map. |
| `linear_strip` | `{"x":0,"y":31,"count":257}` | Returns an in-film horizontal row of unexposed XYZ values in the summary. A surface-map request can select up to 512 pixels. |
| `pixel_grid` | Integer 1–4 | Integrates a regular subpixel grid in linear light before display. A 2×2 grid uses four primary ray positions. A surface-map request is required. |

The observer option changes the color weighting of deposited surface light.
Camera attenuation, reflectance, direct and volume light, and custom sensor
responses keep their band evaluation. The option shares the same photon
map and power ledger. Use the linear strip to compare these estimates at
identical screen coordinates. The display transform operates after exposure
and leaves the strip and selected-pixel linear values intact.

These controls are qualified for local headless requests. Saved editor
profiles and progressive convergence requests use their existing controls.
Omitting the new fields preserves the previous display, observer and
one-ray behavior. Run `make test-headless-spectral-prism-film` for the
independent prism, pixel-area and display checks.

## Smooth Fresnel glass and mixed spectral lighting

For a V3 surface-map request with one closed smooth dielectric, set
`spectral.smooth_glass_transport` to `"fresnel"`. Each smooth interface
samples ordinary reflection or transmission using the wavelength-dependent
Fresnel probability. Total internal reflection continues deterministically.
`glass_camera_samples` is optional and accepts 1–64, with a default of 16.
The forward map key identifies the Fresnel mode independently of this camera
budget. Omission of the mode retains the ballistic comparison profile.

The `fresnel_transport` record in each map band lists launched, receiver,
escaped, glass-absorbed, medium-absorbed, depth-limited and other loss in watts.
It also counts ordinary reflection and total internal reflection events.
The terminal power categories sum to launched power. Reflection event counts
can exceed the number of reflected exits when a ray bounces inside the glass.

A local single-map request can combine Fresnel glass with the
`diffuse_bounce_v1` and `sky` objects above. Declare each sky line wavelength
as an exact line in a map source. A zero-watt line suffices to register a band.
Set `receiver_reflectance` and use distinct named receiver and panel planes.
The map lamp supplies caustics and fog scattering. The sky contributes direct
light and one diffuse panel bounce, including medium extinction along those
segments. A glass mesh blocks these sky illumination segments. Camera rays
can see the lit surfaces through reflection and refraction. The mixed mode
accepts up to eight scene objects and applies a bounded sky quadrature budget.

The selected-pixel report separates `sky_direct_radiance` and
`indirect_radiance` from the lamp's direct, photon surface and volume terms.
This is a headless mixed fixture profile for these enumerated paths.
Run `make test-headless-spectral-fresnel` for the independent slab controls.

## Disney V3 spectral surface photon map

The [broadband prism request](../tests/fixtures/spectral_surface_map/request.json) sends
1 W distributed uniformly over 380–780 vacuum nm through N-BK7 glass onto a matte
screen. Build with `make ray-tracing-render-headless`, then run the CLI with
`--request tests/fixtures/spectral_surface_map/request.json --render`. The BMP is
under `build/agent_runs/spectral_surface_map/frames/`. Run
`make test-headless-spectral-surface-map` for the independent optical and replay checks.

Select the v2 request schema and `disney_v3_spectral`. The `spectral` block uses
the glass, primary receiver, exposure and glass-index settings described below.
In place of the pencil source fields, supply `surface_map` with these settings.

| Field | Meaning |
| --- | --- |
| `enabled` | Include gathered surface caustics. False gives the direct-light control. |
| `photons_per_source`, `seed` | Deterministic launch count per source (up to 262144) and sampling seed. |
| `bins` | Number of equal-width continuum intervals across the visible domain (1–128). Each distinct line has its own channel. |
| `absorption_per_m` | Nonnegative uniform bulk coefficient in inverse meters or a piecewise-linear table of wavelength and coefficient covering the visible domain. |
| `sources` | One to four collimated disks. Give each an `origin_m`, `direction`, positive disk radius `aperture_m`, and its spectrum. |
| `continuum`, `lines` (per source) | Ordered pairs of wavelength and W/nm for a linear SPD (2–32 knots), and wavelength and integrated W for exact lines (up to 16). An unused component may be empty. |

The launch sampler draws uniformly over disk area and samples the combined radiant
power distribution. Each path starts with visible source watts divided by the
launch count. It keeps its sampled wavelength through refraction, Fresnel transmission,
total internal reflection and Beer–Lambert absorption. A path reaching a matte plane
after a glass interaction deposits its remaining watts once. A camera hit gathers
deposits on the same plane, side and spectral channel. For distance *d* within
`receiver_radius_m` = *r*, the unit-albedo Lambertian radiance contribution is
`watts × 2(1 − d²/r²)/(π²r²)`. Direct disk illumination is evaluated separately with
visibility and incidence cosine. Each camera channel traces its own dielectric path.
The film sums band-integrated radiance times camera throughput and the CIE observer
at the band midpoint or exact line. The continuum approximation can be refined by
increasing the band count together with the photon budget.

`--preflight` reports `spectral_surface_map` with its SHA-256 key, deposit counts,
watts and flux-weighted world centroids by band. Rendering adds center-pixel
band-integrated radiance and raw `spectral_center_pixel_xyz`. Record size, gather
candidates, build and film milliseconds are diagnostic fields. Within one CLI
process the preflight map can serve the render. Geometry, optical profile, source,
sampling and gather settings enter the key. Camera and exposure are independent.

The base S3 request supports a static scene with one closed smooth dielectric mesh and flat,
unit-albedo matte receivers. It follows the transmitted beam and total internal
reflections. Partial Fresnel reflections leave that beam. Volume deposition,
subsequent diffuse bounces and disk checkpoints require later work. Use the S4
material settings above for rough solid dielectric transport.

## Disney V3 Spectral pencil instrument

Select `render.integrator_3d = "disney_v3_spectral"` with
`schema_version = "ray_tracing_agent_render_request_v2"`. The [prism request](../tests/fixtures/spectral_prism/request.json)
is an executable example with a portable scene and mesh. From the checkout run
`make test-headless-spectral-prism` for the numerical gates. To keep the image, build
`make ray-tracing-render-headless` and run the resulting CLI with
`--request tests/fixtures/spectral_prism/request.json --render`. The fixture writes
`build/agent_runs/spectral_prism/frames/frame_0000.bmp`. Use a fresh output root for a replay.

This mode follows one collimated source through one outward-wound closed glass solid
onto one flat, unit-albedo matte detector. The request binds the optics by scene object
ID. Geometry, camera projection, ray intersection and dielectric interfaces are native
renderer operations. Existing saved RGB requests retain their selector and default.

* Author the ordinary geometry in meters at world scale 1, with no scene-level
  extensions or lights. Use a closed mesh asset for the glass.
  The detector must be a plane. The only object extension supported is the mesh
  path in `line_drawing.runtime_mesh_path`. The source and camera start in air.
* Set a finite `origin_m`, a nonzero `direction`, and 1–16 strictly increasing
  discrete `lines` from 380 through 780 vacuum nm. Each line has integrated
  `watts` and a nonnegative glass `absorption_per_m`. Exact line summation
  preserves each authored power without a sampling-PDF correction.
* Select `glass = "constant"` and `constant_ior`, or `"schott_n_bk7"` for the
  three-term Sellmeier fit at catalog conditions. The fit uses standard-air
  wavelength in micrometers and refractive index relative to air. The path keeps
  its vacuum wavelength across every boundary. [SCHOTT optical glass datasheet](https://media.schott.com/api/public/content/41e799d0bf874807a0bb8e702fbb75b5?v=54856406)
* Each transmitted branch receives the unpolarized Fresnel power fraction and
  Beer–Lambert attenuation over its actual internal path length. Camera
  transmission also carries the squared incident/transmitted index ratio.
  TIR continues inside the solid. Partial Fresnel reflections leave the measured
  transmitted beam. A 32-interface path limit is reported in each probe.
* `receiver_radius_m` is the radius of a normalized circular detector response.
  For line flux Φ its radiance inside the footprint is Φ/(π²r²) on the illuminated
  face. Each camera line traces its own path to that face. Camera throughput
  weights its raw CIE 1931 XYZ contribution. `exposure` scales summed XYZ before
  D65 linear sRGB conversion, per-channel clipping and sRGB display encoding.
* `--preflight` reports `spectral_pencil` with line wavelength, index, deviation,
  final direction, position, interface count, internal length, forward path watts
  and optical-axis camera throughput. Use `receiver_hit` to interpret a position
  as a screen measurement. On render, `spectral_center_pixel_xyz` gives the raw
  pre-exposure pixel at (width/2, height/2), with integer division.
* S2 selects a single static undenoised local frame, with a maximum of 4096
  pixels along either axis. General light spectra, rough or nested media, photon
  map gathering, video, checkpointing, worker jobs and desktop selection are
  outside this request contract. The v1 request remains the RGB contract.

## Photon runtime reports

When `inspection.caustic_photon_render_prep_population_enabled` is true, completed
frames write `photon_runtime_0000.json` (and corresponding frame indices) in the
output root. These are `ray_tracing_photon_runtime_v1` snapshots captured after
rendering and before synthetic diagnostic probes. `preparation_count`,
`rebuild_count` and `reuse_count` include preflight and runtime preparations in
this process; the latest preparation flags describe the actual most recent
frame preparation. An unchanged three-frame request can therefore report one
initial build and three reuses. Separate CLI processes do not share this map.

`cumulative_wall_ms` includes fingerprinting, map build, emission, path transport,
support preparation and preparation probes/deposition. Emission, path transport
and support preparation are nested parts of map build, not additive to it. Build
phases only accumulate on rebuild; `latest_map_build_wall_ms` is zero on reuse.
Frame-render wall time includes runtime preparation and shading. Camera-gather
time is explicitly unavailable; surface-query counts cover calls since the last
consumer bind/reset and are not unique pixels. Support-search counts describe the
last successful map build. Flux totals describe the stored photon population.

The existing final-summary `map_lifecycle` stays a compatible preflight snapshot,
now labeled `capture_stage: preflight_legacy_snapshot`. Its legacy `*_cpu_ms`
fields measure wall milliseconds; explicit wall aliases and inserted-record
counts clarify those units. Use the per-frame reports to establish runtime reuse.
This reporting adds no per-ray timer or locking and does not change rendering,
estimators, sampling budgets, UI, MCP or saved scenes.

## Opt-in BVH traversal diagnostics

Headless renders omit expensive per-node BVH counter updates by default. Set
`RAY_TRACING_BVH_TRACE_STATS=1` on the CLI process to enable them; an unset
variable or any other value keeps them off. The `bvh_summary.trace_stats_enabled`
field reports whether these counters were enabled. Disabled traversal totals
are reset to zero, which means unavailable measurement rather than zero tracing.
Overflow and fallback safety totals remain active in either mode, preserving
render failure detection. Scene preparation, TLAS/route statistics, render budgets
and optical behavior are unchanged. This process-local setting does not alter
the Desktop app or saved scenes/settings.

For editable scene revisions, sampled/consecutive previews and frozen local
render packages, see [Local scene workflow](scene_workflow.md).

For a repeatable fixed-camera object animation example, see
[Agent motion frame sets](agent_motion_frame_sets.md).

Status: Phase 4 volume handoff image export contract landed, with runtime-scene camera fallback for native `3D` renders, additive colored volume inspection tint support, first PhysicsSim water-surface sidecar ingestion, and a first detached RayTracing local job runner.

Environment-light inspection overrides now also support the shipped three-way
renderer lane:
- `off`
- `top_fill`
- `ambient`

Use `ambient_strength` for the ambient-mode surface-fill amount (`0.0..1.0`)
and `top_fill_strength` for the top-fill lane (`0.0..20.0`). Ambient mode now
resolves through an authored native `3D` environment model:
`environment_preset` selects `sky`, `warm_sky`, or `neutral`;
`background_brightness` controls miss-pixel/background radiance independently
from ambient surface fill; and `background_color` tints the preset gradient.
The older `environment_brightness` override remains available as a
compatibility knob for the underlying byte-domain environment brightness state.

The first RayTracing agent command is:

```bash
make -C ray_tracing ray-tracing-render-headless
ray_tracing/build/arm64/tools/cli/ray_tracing_render_headless \
  --request ray_tracing/tests/fixtures/agent_render_preflight_request.json \
  --preflight
```

To render BMP frame images:

```bash
make -C ray_tracing ray-tracing-render-headless
ray_tracing/build/arm64/tools/cli/ray_tracing_render_headless \
  --request ray_tracing/tests/fixtures/agent_render_image_export_request.json \
  --render
```

When a caller already declares a durable summary artifact, it may suppress
only the duplicate JSON summary written to stdout:

```bash
ray_tracing/build/arm64/tools/cli/ray_tracing_render_headless \
  --request ray_tracing/tests/fixtures/agent_render_preflight_request.json \
  --preflight \
  --summary /tmp/render_summary.json \
  --summary-file-only
```

`--summary-file-only` requires a resolved summary path, either from
`--summary` or the request. It preserves small legacy startup diagnostics on
stdout; it does not promise a globally silent process. The immutable
CPU-still guest invocation profile uses this mode so the durable JSON artifact
is not duplicated into the compute runtime's bounded stdout channel.

For the baseline unattended visual proof, use the make target:

```bash
make -C ray_tracing visual-artifact
```

The target renders a deterministic first frame, validates that the BMP is
parseable and nonblank, writes metrics to
`ray_tracing/visual_artifacts/source_first_frame/artifact_validation.json`, and
prints:

```text
ray_tracing visual artifact ready: <repo>/ray_tracing/visual_artifacts/source_first_frame/frames/frame_0000.bmp
```

`visual_artifacts/` is ignored and is separate from the `build/agent_runs/`
test-output roots.

For the canonical RT-R2 agent demo pack, including the richer mesh-asset spheres
scene and local queue-bundle dry run, see `docs/AGENT_DEMO_PACK.md`.

On non-Darwin builds the binary may be under:

```bash
ray_tracing/build/tools/cli/ray_tracing_render_headless
```

Detached submit/status/cancel now also exist:

```bash
make -C ray_tracing ray-tracing-job-runner
ray_tracing/build/arm64/tools/cli/ray_tracing_job_runner \
  submit --request ray_tracing/tests/fixtures/agent_render_job_runner_request.json
```

Optional submit policy flags:

- `--overwrite`: rerender even when target frames already exist
- `--resume`: continue from the first missing contiguous frame when earlier
  frames already exist

## Portable Worker Queue Fixture Export

Before packaging a project, create or update its RayTracing-owned render
intent without opening the menu:

```bash
make -C ray_tracing scene-project-render-request-tool
ray_tracing/build/toolchains/clang/arm64/tools/cli/scene_project_render_request_tool \
  --runtime-scene /path/to/project/scene_runtime.json \
  --start 0 \
  --count 3 \
  --stride 1
```

The tool uses the same resolver and JSON-preserving writer as the desktop
menu. It writes only a project-owned request, preserves unknown request fields,
and rejects unsafe or external write targets. When PhysicsSim has promoted a
valid project-owned active VF3D cache, the writer also enables the native
volume request and binds its contained active manifest. An absent cache keeps
the compatibility behavior; an invalid existing cache fails closed.

Validate the complete LineDrawing -> PhysicsSim -> RayTracing project contract
before export:

```bash
python3 ray_tracing/tools/validate_scene_project.py \
  --project-root /path/to/project \
  --report /path/to/project/ray_tracing/project_validation.json
```

The validator checks active pointers, project containment, scene identity,
LineDrawing mesh attachments, declared hashes, PhysicsSim retained-frame
availability, and RayTracing frame-window consistency. Its stable content hash
is independent of the project root and is copied into scene-plus-physics-cache
package manifests. The separate `--runtime-scene` mode retains loose explicit
path compatibility without claiming that those files form a portable project.

RayTracing can now create a local, queue-root-style fixture package for the
Desktop VPS worker queue without opening the UI or submitting remotely:

```bash
python3 ray_tracing/tools/export_worker_queue_fixture.py \
  --fixture \
  --output-root ray_tracing/visual_artifacts/worker_queue_exports \
  --item-name ray-tracing-portable-fixture-20260624a
python3 bin/vps_worker_job_queue.py \
  --queue-root ray_tracing/visual_artifacts/worker_queue_exports \
  validate \
  --item-name ray-tracing-portable-fixture-20260624a
```

The original mode is `scene-only`: it exports a runtime scene, referenced
`assets/mesh_assets/*.runtime.json` sidecars, `bundle/render_request.json`,
queue-compatible `bundle/request/job.json`, `bundle/request/payload/...`, and a
manifest. That package shape remains unchanged.

For a project-backed scene with an active PhysicsSim cache, use the explicit
R2-B mode:

```bash
python3 ray_tracing/tools/export_worker_queue_fixture.py \
  --mode scene-plus-physics-cache \
  --scene-project /path/to/portable_scene_project \
  --output-root ray_tracing/visual_artifacts/worker_queue_exports \
  --item-name ray-tracing-scene-project-cache-20260712a \
  --job-id ray-tracing--scene-project-cache--20260712T220000Z--rtbundle05 \
  --ray-version <active-worker-package-version>
```

This mode reads the project-owned `ray_tracing/render_request.json`, selects
PhysicsSim frames using `simulation_frames.start`, `count`, and `stride`, and
copies only those VF3D/pack and water-surface frames. It also includes the
project, authoring, runtime, optional object manifest, referenced mesh assets,
active cache/scene-bundle/water manifests, package hashes, and source lineage.
The package manifest also records `source_project_content_sha256` and its file
count, allowing a relocated copy to be matched to the validated source content
without comparing absolute lineage paths.

The portable bundle and live worker request keep canonical project attachment
paths under `assets/vf3d/...` and `assets/physics/...`. Portable-only project
metadata remains in the snapshot and lineage but is not duplicated into the
inline renderer projection. This keeps the current live preview request within
its 16-file limit. This is a snapshot of an existing cache: `start_stage` is
`ray_tracing`, and PhysicsSim is not run automatically.

When a compatible package exists on only one worker, `--force-worker-id <id>`
can hard-target that exported job. The option changes only the generated job's
submit arguments; it does not alter scheduler policy.

The first approved live proof reached Linux PC and rendered successfully but
exposed a completed-result schema mismatch. S5-B corrected the bounded inline
result contract; fresh job `r2bscene05` subsequently imported four RayTracing
outputs on the VPS and reached terminal `batch_ready` publication.

The same helper can export explicit runtime scene and render-request paths:

```bash
python3 ray_tracing/tools/export_worker_queue_fixture.py \
  --scene-runtime ray_tracing/tests/fixtures/mesh_asset_runtime_spheres/scene_runtime_pressure_mrt8.json \
  --render-request ray_tracing/tests/fixtures/agent_render_mesh_asset_sphere_pressure_mrt8_request.json \
  --mesh-asset-root ray_tracing/tests/fixtures/mesh_asset_runtime_spheres/assets/mesh_assets \
  --output-root ray_tracing/visual_artifacts/worker_queue_exports \
  --item-name ray-tracing-explicit-scene-only-20260624a \
  --job-id ray-tracing--explicit-scene-only--20260624T000003Z--rtbundle04
```

Use `--scene-authoring <path>` when an authoring-state JSON should be copied
alongside the runtime scene as `bundle/scene_authoring.json`.

`bundle/render_request.json` is the portable render request for review and later
direct tooling. Current Desktop queue prepare still expects
`--ray-inspection-file` to be an inspection-settings JSON object, so the fixture
also writes `bundle/presets/inspection_settings.json` and points queue
`submit_args` at that file.

For a runtime scene beside `scene_project.json`, RayTracing also recognizes a
project-owned render request. It prefers the manifest's active render-request
pointer and otherwise uses `ray_tracing/render_request.json`. The request keeps
the existing `ray_tracing_agent_render_request_v1` schema and adds
project-relative `scene_project` metadata plus a `simulation_frames` object:

```json
{
  "simulation_frames": {
    "cache_manifest": "physics_sim/active_cache_manifest.json",
    "start": 0,
    "count": 1,
    "stride": 1
  }
}
```

The menu's existing scene-only export creates this sidecar when it is absent.
Existing request fields are preserved during writeback. Unsafe project pointer
traversal is rejected; explicit external request paths remain read-only
compatibility inputs. The R2-B CLI snapshot mode consumes this state without
changing the menu's scene-only behavior.

After terminal worker evidence has been fetched through an approved handoff,
retain its lineage in the originating project without downloading large frame
or video outputs implicitly:

```bash
python3 ray_tracing/tools/scene_project_worker_receipt.py import \
  --project-root /path/to/portable_scene_project \
  --export-manifest /path/to/export/manifest.json \
  --completion-evidence /path/to/completion_evidence.json \
  --render-run-id <render-run-id> \
  --render-summary /path/to/render_summary.json

python3 ray_tracing/tools/scene_project_worker_receipt.py validate \
  --project-root /path/to/portable_scene_project \
  --render-run-id <render-run-id>
```

Import requires terminal `completed` evidence whose job and source-project
identity match the worker export. It writes only beneath
`ray_tracing/runs/<render-run-id>/`, is idempotent for identical evidence, and
rejects conflicting or tampered retained files. It does not mutate the
LineDrawing authoring document or PhysicsSim cache manifests.

## Publication Lanes

There are two different post-render publication targets:

1. local repo docs review sets
   - helper: `ray_tracing/tools/publish_render_review_set.sh`
   - output root: `ray_tracing/docs/render_review_sets/<set_id>/`
   - purpose: local documentation and repo-side artifact inspection
2. live visualizer website runs
   - helper lane: `skills/codework-visualizer-drop/`
   - contract: `visualizer-run/v1`
   - local staging root:
     `_private_workspace_artifacts/codework_visualizer_runs/<drop_id>/`
   - purpose: actual website/VPS-facing visualizer publication
3. unified publish helper
   - helper: `ray_tracing/tools/publish_render_outputs.sh`
   - mode switch: `--mode local|visualizer|both`
   - defaults to the visualizer lane when `--mode` is omitted
   - can also include the full frame sequence in the staged visualizer drop
     with `--include-all-frames`
4. latest-run convenience helper
   - helper: `ray_tracing/tools/publish_latest_render_run.sh`
   - can infer the latest run root, latest frame, default set id, and title
   - useful immediately after a completed detached render when you do not want
     to spell out every path manually

Publish helpers require publish run roots to be absolute existing directories
and treat `set_id`, `drop_id`, `job_type`, and selected frame names as single
path segments. Use letters, numbers, dot, underscore, or dash; slashes,
traversal segments, and leading dash values are rejected before staging.

`publish_render_review_set.sh` is not a live website deploy step. Use it for
local docs only. Its public `request.json` and `summary.json` copies redact
local/private paths before writing into `docs/render_review_sets/<set_id>/`;
the full source artifacts remain in the private run root.

The current D2.18 denoise ablation review set is:

```text
ray_tracing/docs/render_review_sets/disney_v2_d218_denoise_on_off_visual_proof/
```

## Bake sealed placement samples into an editable scene

Use `tools/bake_scene_frames.py` to turn a verified SR13 placement range into
one ordinary `scene_runtime_v1` file, local runtime meshes and a separate
`bake.json` receipt. This is sampled motion. It has no live solver and needs
no original recording to play. Keep the sealed range and independently
supplied `frames.json` digest for later verification. The command never
writes to the input range.

Obtain the vertical field of view from `evaluated_camera.fov_y` in a pinned
native preflight. The source inspection binds eye, aim and zoom but omits
that default. The following example uses a measured 55° field and a range
without presentation metadata. Choose a playback rate explicitly for such
a range. **Omit `--rate` when the report includes a presentation edit.**
The edit already specifies its cadence, absolute frame origin and shots.

```sh
python3 -B tools/bake_scene_frames.py bake "$SOURCE" --frames-pin "$PIN" \
  --fov-y 55 --rate 24 --out product > product-proof.json
BAKE_PIN=$(python3 -c 'import json;print(json.load(open("product-proof.json"))["bake_pin"])')
python3 -B tools/bake_scene_frames.py verify "$SOURCE" --frames-pin "$PIN" \
  --out product --bake-pin "$BAKE_PIN"
```

Choose a new output directory outside the source with an existing parent.
Move the whole directory together. The receipt retains body-to-draw IDs
as strings, source state, camera and request hashes, recording and native
tick metadata, solver time in seconds, presentation mapping and clip-relative
PTS. For each frame, `sample_index` selects `source.origin.samples`. That
entry describes the native tick or the producer's interpolation between
ticks, including any contact-side choice. The placement clock can differ
from the native solver rate. The original static shared-object index stays
in the receipt because its bounds apply only to the first pose.

The bake keys absolute XYZ in metres. It linearly interpolates sampled
positions and unwrapped camera yaw and pitch. It uses separate native cameras
for each contiguous shot, constant zoom per shot and a step on each object's
last key before a cut. Repeated camera poses remain keyed while object time
can advance. An in-between key sample is an authored interpolation and has
no guarantee of physical contact accuracy. Scene lights and material rows
are preserved. The receipt lists displaced request inspection settings in
`source_inspection_not_applied`. Choose preview lighting separately.

The default accepts a placement origin with one metre-scale world-pose
channel per bound mesh, fixed scale and rotation, stable assets, draw order,
stock material slots 0–5, lights and a flat scene. Changing meshes, material
edits, varying zoom within one shot, procedural or
simulation attachments and unbound custom presets require another path.
Use pinned rendering for deforming observations. Dense keys must fit the
native limits of 128 samples per track, 64 tracks and 16 cameras. This
importer uses three position tracks per bound object and three camera
tracks per shot. See [rotating meshes](#bake-translating-and-rotating-meshes)
for opt-in rotation tracks.

To compare a movie against the sealed motion, render the complete range
using [studio motion preview](#studio-lighting-on-an-authored-timeline)
with `--scene product/scene.json` and `--step 1`. Use the absolute first
and last frames from `scene_timeline.range`. Save the returned receipt
path and its SHA-256 independently at delivery. Then run

```sh
python3 -B tools/bake_scene_frames.py verify "$SOURCE" --frames-pin "$PIN" \
  --out product --bake-pin "$BAKE_PIN" --preview "$PREVIEW_JSON" "$PREVIEW_PIN"
```

Verification regenerates the expected scene and receipt from pinned inputs
and checks the actual scene and mesh bytes. The optional preview check
also compares native transform and camera readback at every sample, checks
the movie digest, decodes it and verifies exact timestamps. This checks
the trusted preview receipt without re-rendering. It does not certify a
new simulation or compare arbitrary lighting setups. Editing a key or
reformatting the scene invalidates the original bake identity. Keep a
pristine copy for comparison and plan a new preview for the edited scene.

### Bake translating and rotating meshes

For changing orientation, use the opt-in `--euler-xyz` flag with a current
headless build. For example, given a sealed range with a presentation clock
and a measured 55° field of view, run

```sh
python3 -B tools/bake_scene_frames.py bake "$SOURCE" --frames-pin "$PIN" \
  --euler-xyz --fov-y 55 --out rotating > rotating-proof.json
```

Use the same `verify` and `--preview` commands as above with the new output
and pin. The receipt selects the rotation policy during verification.
Translation-only bakes keep their existing scene and receipt bytes.
Keep `scene.json`, `bake.json` and `assets/` together. A reader without the
new property descriptors cannot load these animated scenes. Check native
preflight before sending the project to another renderer. The immediately
preceding headless build refused the file with a generic camera rig error.

For every changing mesh the bake writes three additional authored degree
tracks named `object/transform/euler_x`, `object/transform/euler_y` and
`object/transform/euler_z`. The angles are absolute. The renderer applies X,
then Y, then Z around the mesh pivot. Author all three angles together with
all three position channels. Keep the group free of motion-path or simulation
owners. Use step or linear interpolation. Signed turns are preserved, so 350°
to 370° passes through 360°, while 350° to 10° passes through 180°. Object
keys step at shot boundaries. The bake never guesses additional revolutions
or an intermediate quaternion trajectory.

The importer also accepts a sealed single-body principal-frame recording
with a matching binding, unit scale, mesh origin, tick-aligned signed
`orientation_wxyz` and center-of-mass samples. It checks that the projected
mesh transform maps the source center and principal basis to the recorded
pose. Only the projected mesh-origin transform is keyed. Raw body samples
remain in `source.origin.states`, indexed by each frame's `sample_index`.
There is no second pivot or center correction. Changes to scale, geometry
or material still fail admission. A key edit makes the original receipt
stale and requires a new preview for the edited derivative.

## Local animation motion preview

In the native **Render** workspace, open **Preview range**. Set inclusive
**In** and **Out** by typing whole frame numbers or using the playhead
buttons. Set **Step** to the number of authored frames between samples.
**Pin playhead** adds or removes that frame from the sample plan.
**Ambient fill** supplies temporary RGB lighting for a spectral-only scene.
Click **Plan** to read duration, rate, sample count and estimated frame
storage before **Start**. Progress reports rendering, encoding and verification.
**Open clip** opens the verified candidate, or the accepted clip when no
candidate is present. **Accept** and **Discard** apply to the current
candidate. Reopening the panel refreshes the saved review beside the scene.

The editor and MCP use the same local planner and review owner as the CLI
below. The saved scene must match the open document for planning, starting or
accepting. Preview jobs leave the scene and the single-frame Render settings
and results intact. They require Python 3.11+, FFmpeg with H.264 support,
ffprobe, and the matching native headless helper. Preview retains its
accepted and candidate media in a scene-specific `.optic-preview-*` directory.


Use the local Direct Light preview to review framing, camera motion and moving
objects from a saved authored timeline. It outputs a small MP4 and a JSON
receipt for review. The default samples sharp poses with one Direct Light pass.
Use the Lens and Physical shutter still routes for depth of field and optical
motion blur.

Build `ray-tracing-render-headless` and point `--cli` to the resulting native
binary. The review tool uses Python 3.11+, FFmpeg and ffprobe. Use a fresh review
directory with an existing parent.

```sh
python3 -B tools/animation_preview.py plan --scene scene.json \
  --first 1 --last 47 --step 3 --pin 24 > preview-plan.json
python3 -B tools/animation_preview.py render --plan preview-plan.json \
  --cli /path/to/ray_tracing_render_headless --review shot-preview
python3 -B tools/animation_preview.py status --review shot-preview
python3 -B tools/animation_preview.py accept --review shot-preview --job CANDIDATE_ID
```

`plan` reports exact rational playback rate and duration, rendered sample count,
estimated native frame bytes and the frame map. In and Out are inclusive
absolute authored frame addresses. The image for frame `f` starts at
`(f - In) / fps` in the clip. The planner adds the last frame, explicit event
pins, and both sides of any cut inside the range. Each sample holds for its
declared number of playback frames. The encoder emits every playback slot at
the authored rate and the verifier checks the full decode and exact timestamps.

The default is 256 × 144, a three-frame sample step and H.264 with `libx264`.
Set even `--width` and `--height` to match the intended aspect.
`--ambient 0.65` can supply temporary RGB ambient fill for a spectral-only
scene. The optional `--encoder mpeg4` is an explicit format choice. Encoder
admission runs before rendering. The default supports nonnegative authored frame addresses, inline
primitives and self-contained authored motion, including authored camera rigs and shot
edits. For portable runtime meshes, use a studio profile as described below.

#### Studio lighting on an authored timeline

Use one saved runtime scene for the whole clip. Under
`extensions.ray_tracing.authoring`, give `scene_timeline` and `camera_rig`
the same rate and range. Camera shots start at offsets relative to that
range. Track keys use absolute frame addresses. For a moving mesh or box,
target `object/<object_id>` with all three enabled scalar channels
`object/transform/position_x`, `object/transform/position_y` and
`object/transform/position_z`. Values are absolute scene coordinates.
Use `camera/position` (vec3), `camera/yaw` and `camera/pitch` (radians)
on the selected camera ID. Unwrap yaw across ±π before linear interpolation.
See [native channels](../src/animation/README.md#d1-retained-object-position-authoring)
and [a two-camera example](../tests/integration/test_animation_preview_studio.py).

For a 20-frame scene starting at zero, run from the checkout with a built CLI
and a fresh review directory. This example loads the supplied cove lights.

```sh
python3 -B - <<'PY' > studio.json
import json
from pathlib import Path
cove = json.loads(Path("tests/fixtures/studio_environment/cove.json").read_text())
print(json.dumps(dict(studio_environment=cove, studio_exposure_ev=1.25,
                      studio_shadow_mode="stable_chord")))
PY
python3 -B tools/animation_preview.py plan --scene scene.json --first 0 --last 19 \
  --step 1 --width 320 --height 180 --studio-profile studio.json \
  --studio-passes 4 > studio-plan.json
python3 -B tools/animation_preview.py render --plan studio-plan.json \
  --cli /path/to/ray_tracing_render_headless --review studio-preview
```

The profile is an inspection object containing only `studio_environment`,
`studio_shadow_mode`, `studio_exposure_ev`, `studio_card_gain`, `studio_spheres`
or `studio_pixel_budget`. Use `{}` for stock studio settings. See
[Fast RGB glass inspection](#fast-rgb-glass-inspection) for admission,
cost and lighting approximations. Keep camera controls in the scene. Omit
`--ambient`. Each sampled address gets native preflight and one sharp Direct
Light render with 1–4 passes of that pose. These passes add spatial samples.
The camera clock can interpolate between keys independently of object time.
A larger `--step` repeats encoded playback slots between evaluated poses.
Use `--step 1` to see every authored frame.

Studio plans also accept `mesh_asset_instance` with
`extensions.line_drawing.runtime_mesh_path` relative to the scene under
`assets/`. Use self-contained `mesh_asset_runtime_v1` JSON without symlinks
or parent traversal. The local JSON reader limits each document, including
the complete receipt, to 4 MiB. Keep all inputs outside the review directory.
Each distinct mesh path is copied once. Scene, profile or mesh edits require
a new plan. Simulation attachments, V3 optical checks and final shutter
handoffs use separate workflows.

The motion receipt records camera, light, animated transforms, object centers,
sampled primary hit estimates with audit stride, studio budget and frame hashes.
Native `evaluated_scene_source` 2 indicates the compatibility lighting route
when the scene has no authored light timeline. Object source 3 identifies
scene timeline transforms on that route. The clip uses the authored frame
clock and carries no solver timestamps. Use the verified MP4 for editorial
review and keep its sibling receipt with the editable sources.

#### Managing review results

Review directories keep one accepted result, one current candidate, and any
older accepted results explicitly kept for comparison or held by a handoff. After a
successful render, each result contains `preview.mp4` and `preview.json`. The
receipt binds the original saved scene hash, exact plan, selected native frame
hashes, renderer/configuration identity and verified video. Native frames,
encoder staging, snapshots and defaults are removed before publication. A new
verified candidate replaces the previous candidate. Accept replaces the prior
accepted result and removes the prior one unless it has a keep or a handoff.
Discard uses the same explicit job-ID guard.

```sh
python3 -B tools/animation_preview.py discard --review shot-preview --job CANDIDATE_ID
```

The owner serializes writers and commits the review pointer before retiring
a replaced result. With no active writer, `status` also finishes interrupted
cleanup. A scene change marks the clip stale and acceptance requires a fresh
plan. A rendering or encoding failure leaves the previous review available.
Status reports retained bytes, and mutations report bytes retired from working
storage or superseded results. These commands affect only the selected preview
review directory.

### Manage preview storage

In **Render → Preview range**, select motion, optical checks, or transition.
The storage row shows the size of the selected accepted result. Click the
result label to cycle through older retained results. **Keep** preserves it
across revisions. Use it before opening a clip that another app needs to keep
playing. optiC cannot track when an external player closes. Use **Release keep**
when finished, then **Plan prune** and **Confirm prune**. The confirmation
reports the selected result's size and applies to that job only.

The same commands are available on the motion, optics and transition helpers.
For example, for a motion review:

```sh
python3 -B tools/animation_preview.py inventory --review shot-preview
python3 -B tools/animation_preview.py keep --review shot-preview --job JOB_ID
python3 -B tools/animation_preview.py unkeep --review shot-preview --job JOB_ID
python3 -B tools/animation_preview.py prune-plan --review shot-preview --job JOB_ID
python3 -B tools/animation_preview.py prune --review shot-preview --job JOB_ID
```

`inventory` and `prune-plan` are read-only. They show exact retained bytes,
approval slot, keep state and handoff references. Prune rechecks those guards
and reports actual bytes deleted. A live render or handoff check holds the
review lock. Untracked directories and the saved scene, final render inputs,
and older render output roots are outside the deletion scope.

### Marked V3 optical checks

Plan a motion range with one or more **Pin playhead** marks. Open
**Optical checks** from the same panel. Choose **All marks** or seek to a
pinned frame and select **At playhead**. Choose **Shutter Off**, **Physical**,
or **Off + Physical**. Both modes use the saved V3 lens and focus track.
An empty duration field uses the saved shutter duration (1/48 s on older
scenes). Set a positive fraction such as `1/24` to override it for the preview.
**Saved align**, **Center align** and **Open align** select exposure alignment.

**Quick** uses 24 spp for Off and 12 × 2 for Physical. **Fine** uses 96 spp
for Off and 24 × 4 for Physical. The resolution and aspect come from the
motion plan. A single-mark rerender can replace that row in a compatible
comparison, keeping the other rows at their verified original quality.
Compatibility includes the same motion plan, crop, shutter, modes,
renderer and runtime configuration.

Use **Open sheet** for the verified PNG. Rows follow ascending authored frame
order. In a paired sheet Off is on the left and Physical is on the right.
The native panel lists the retained frame order. The headless and MCP inputs
also support the same explicit pixel crop for every column and row.

```sh
python3 -B tools/animation_preview_optics.py render --plan preview-plan.json \
  --cli /path/to/ray_tracing_render_headless --review optical-preview \
  --mode both --quality quick --duration 1/24
python3 -B tools/animation_preview_optics.py render --plan preview-plan.json \
  --cli /path/to/ray_tracing_render_headless --review optical-preview \
  --mode both --quality fine --duration 1/24 --frame 24
python3 -B tools/animation_preview_optics.py accept --review optical-preview --job CANDIDATE_ID
```

Optical acceptance has its own accepted result and candidate. The review
retains `comparison.png` and `preview.json` with the exact plan, effective
samples, lens and exposure timing for each row. Native still images,
temporary scene copies and verified linear films retire after the
comparison verifies. Physical preflights each selected frame. The error
identifies the frame if the shutter interval crosses a cut, extends past the
authored coverage or fails another native exposure check.

### Transition clips and final handoff

In **Optical checks**, choose **Transition clip** and seek to a pinned frame.
The desktop clip takes up to two frames on either side within the planned
range. The optical mode, quality, duration and alignment controls apply to
the clip. In a paired clip Off is on the left and Physical is on the right.
The CLI can change the extent and sample step. Sparse samples hold on the
authored playback grid. The marked frame and endpoints remain sampled.

```sh
python3 -B tools/animation_preview_transition.py render --plan preview-plan.json \
  --cli /path/to/ray_tracing_render_headless --review transition-preview \
  --mark 24 --before 4 --after 4 --step 2 --duration 1/24
python3 -B tools/animation_preview_transition.py accept --review transition-preview --job CANDIDATE_ID
```

Transition review keeps a verified MP4 and receipt under its own accepted and
candidate slots. It retires native images, linear films and encoding staging
after verifying the video. In, Out, exact rational duration and the source
frame map are recorded. Physical preflights the sampled apertures before
rendering. A refused frame is reported at its original authored address.

**Check final plan** reads the accepted motion and optical reviews. Select
Off or Physical in the optical controls to check that mode. The combined
comparison uses the saved shutter mode for this check. The readback binds the
exact accepted range and rational frame rate, the camera and shot edit, lens
and focus track, aspect and reviewed shutter duration and alignment. It
reports which marked frames have optical evidence. The CLI can additionally
check an intended range, resolution and shutter settings, then export a
frozen scene, configuration and exact native request definitions.

```sh
python3 -B tools/animation_preview_handoff.py export \
  --motion-review shot-preview --optical-review optical-preview \
  --mode physical --width 640 --height 360 --strata 24 --spp 4 --output final-draft
python3 -B tools/animation_preview_handoff.py verify --handoff final-draft
python3 -B tools/animation_preview_handoff.py seal --handoff final-draft \
  --cli /path/to/ray_tracing_render_headless --output final-seals
```

Physical export supplies native schedules split at shot boundaries and at
the existing shutter sequence capacity. The `seal` step reruns the accepted
review checks and uses native preflight for every final aperture. An exposure
crossing a cut or outside the source coverage blocks sealing. The seals
carry the handoff digest and can enter the existing
[foreground worker delivery workflow](v3_physical_shutter.md#portable-worker-delivery).

For Shutter Off, export with `--mode off` and explicit dimensions. The saved
V3 profile supplies the sample budget unless `--off-spp` is provided.
`animation_preview_handoff.py frame --handoff final-draft --frame 24` emits a
verified ordinary V3 still request with the exact authored camera and frame.
Use the frozen handoff folder as the runtime program root for that request.
Preparing, verifying or sealing a handoff creates no final image and submits
no job. A changed scene, replaced accepted review or modified native request
fails readback before the next preparation step.

New handoff exports hold the two accepted job IDs. Replacing a review archives
held media and requires a fresh handoff. Keep the draft at its export path
until you explicitly release it:

```sh
python3 -B tools/animation_preview_handoff.py release --handoff final-draft
```

Release the draft when abandoning it, when Shutter Off requests have all been
prepared, or when you have verified the standalone Physical seal. This releases
preview retention without removing the draft or seal. Drafts exported by older
builds can be covered by **Keep** on the referenced results before pruning.

## Request Schema

The request root must declare:

```json
{
  "schema_version": "ray_tracing_agent_render_request_v1",
  "run_id": "example_run",
  "scene": {
    "runtime_scene_path": "scene_runtime.json"
  },
  "volume": {
    "enabled": false,
    "source_kind": "auto",
    "source_path": "scene_bundle.json",
    "visible": true,
    "affects_lighting": true,
    "debug_overlay": false
  },
  "render": {
    "start_frame": 0,
    "frame_count": 1,
    "width": 640,
    "height": 360,
    "normalized_t": 0.0,
    "temporal_frames": 1,
    "integrator_3d": "direct_light",
    "denoise_enabled": true
  },
  "resources": {
    "cpu_percent": 50,
    "max_workers": 2,
    "reserve_cpu_count": 1
  },
  "inspection": {
    "preset": "glass_preview",
    "camera_zoom": 0.95,
    "camera_position": { "x": -3.8, "y": -7.2, "z": 2.2 },
    "camera_look_at": { "x": -0.2, "y": 0.8, "z": 1.2 },
    "environment_light_mode": "ambient",
    "ambient_strength": 0.25,
    "environment_preset": "sky",
    "background_brightness": 0.35,
    "background_color": { "r": 0.90, "g": 0.95, "b": 1.00 },
    "light_intensity": 2.6,
    "light_radius": 0.10,
    "forward_decay": 220.0,
    "volume_scatter_gain": 3.0,
    "volume_step_scale": 1.0,
    "secondary_diffuse_samples_3d": 8,
    "transmission_samples_3d": 4,
    "object_audit_enabled": true,
    "object_audit_max_dimension": 160,
    "volume_tint": { "r": 0.35, "g": 0.65, "b": 1.80 }
  },
  "output": {
    "root": "ray_tracing",
    "overwrite": false
  },
  "progress": {
    "summary_path": "ray_tracing/render_summary.json",
    "progress_path": "ray_tracing/render_progress.json"
  }
}
```

The optional `resources` object controls native `3D` tile scheduler concurrency
for headless renders:

- `cpu_percent`: `1..100`, caps worker threads to an approximate percentage of
  detected host CPUs. `50` on a 2-vCPU VPS resolves to one render worker.
- `max_workers`: explicitly selects a render-worker ceiling, after CPU-percent,
  CPU-reservation and available-job limits, up to the scheduler maximum of 12.
  Omitted or nonpositive native limits retain the established four-worker default.
  A request for 12 on an eight-CPU host resolves to at most eight workers.
  Headless progress reporting does not reserve an interactive-preview CPU.
- `reserve_cpu_count`: subtracts host CPUs before resolving the worker cap, so
  colocated services keep explicit headroom.

Completed native tiled render summaries report
`temporal_tile_scheduler_requested_workers` (zero when no explicit native limit
or no pool was created),
`temporal_tile_scheduler_actual_workers`, `temporal_tile_scheduler_host_cpu_count`
and `temporal_tile_scheduler_wall_ms`. Actual workers means the successfully created pool size, not average busy CPUs.
Counts are maxima across rendered frames; wall milliseconds sum across frame scheduler invocations and include setup,
worker dispatch/wait and final resolve. These are not whole-command timings or
photon-preparation timings. Existing frame-dataflow `total_tile_ms` counts overlapping
worker intervals and is not CPU time; it must not be added to wall time.
Existing rendered/skipped pixel-sample counters describe delivered sampling.
Whole-process peak memory and CPU utilization require an external process
measurement. Untiled paths leave scheduler-only counters at zero; pool counts also remain zero
when there are no tile jobs and no pool is created.

When `resources` is omitted, direct local CLI runs keep legacy behavior. The
packaged Linux worker wrapper sets `CODEWORK_RAY_TRACING_DEFAULT_CPU_PERCENT=50`
unless the environment already provides another value, so older worker jobs get
a conservative VPS-safe default after the worker package is refreshed. Explicit
request JSON takes precedence over package environment defaults.

Supported `volume.source_kind` values:
- `auto`
- `manifest`
- `scene_bundle`

`volume.visible=false` keeps the configured volume source available for
sidecar-driven imports such as `scene_bundle.json.water_source`, but skips
attaching the visible VF3D volume body to the native `3D` render scene. This is
the preferred WTR water-surface review mode when the water heightfield should
render as a native mesh without the surrounding volumetric slab/box.
- `raw_vf3d`
- `vf3d`
- `pack`
- `none`

Supported `render.integrator_3d` values:
- `direct_light`
- `diffuse_bounce`
- `material`
- `emission_transparency`
- `disney`
- `disney_v2`

Optional `render.denoise_enabled` overrides the runtime animation setting for
that detached request. It is intended for apples-to-apples denoise ablations,
for example rendering the same `disney_v2` scene with `temporal_frames=12`
once with denoise off and once with denoise on.

Relative paths resolve from the request file directory.

## Visual Matrix Runner

Use the visual matrix runner when a proof needs multiple comparable headless
cells, copied summaries, PNG frames, contact sheets, and amplified difference
metrics:

```bash
make -C /Users/calebsv/Desktop/CodeWork/ray_tracing \
  build/toolchains/clang/arm64/tools/cli/ray_tracing_render_headless

/Users/calebsv/Desktop/CodeWork/ray_tracing/tests/integration/run_ray_tracing_visual_matrix.py \
  --manifest /Users/calebsv/Desktop/CodeWork/ray_tracing/tests/fixtures/disney_v2_visual_matrix/transparent_interior_stack/matrix_manifest.json \
  --group disney_v2_denoise_ablation
```

The first Disney v2 D2.18b canonical matrix fixtures live under:

```text
ray_tracing/tests/fixtures/disney_v2_visual_matrix/
  primitive_glass_corridor/
  transparent_interior_stack/
  mirror_glossy_preservation/
  high_noise_emitter/
```

Each matrix writes a private review package by default under:

```text
_private_workspace_artifacts/agent_runs/ray_tracing/disney_v2_visual_matrix/<matrix_id>/matrix_review/
```

Generated packages include:

- `matrix_report.json`
- `index.md`
- `matrix_contact_sheet.png`
- `frames/<cell>.png`
- `requests/*.json`
- `summaries/summary_<cell>.json`
- `comparisons/<comparison_id>/diff_metrics.json`
- `comparisons/<comparison_id>/side_by_side_*.png`

The D2.18b fixture manifests use `render.denoise_enabled=false` and `true`
with the same `temporal_frames=12` budget so the resulting diff is the
Disney-v2 edge-safe final resolve only, not a temporal-sample-count change.

For caustic-readiness work, use the glass-sphere probe:

```bash
make -C ray_tracing test-ray-tracing-caustic-probe-matrix
```

The fixture lives under
`ray_tracing/tests/fixtures/caustic_probe_glass_sphere/`. Its Disney v2 request
uses the high-fidelity `asset_sphere_256x128` glass mesh and runs the Disney v2
caustic policy with `inspection.caustic_mode = "analytic"`. The summary
readback records the request mode, sidecar strength, sidecar sample count,
contributing sample count, and sidecar radiance totals. Direct-light and
emission-transparency requests remain baseline measurements and do not enable
the Disney v2 caustic path.

Optional `inspection` fields are headless-only tuning overrides. They do not
change the persisted runtime scene:

- `camera_zoom`
- `camera_position`
- `camera_look_at`
- `environment_light_mode`
- `ambient_strength`
- `environment_preset`
- `background_brightness`
- `background_color`
- `top_fill_strength`
- `environment_brightness`
- `light_intensity`
- `light_radius`
- `forward_decay`
- `volume_density_scale` (`density_scale` alias)
- `volume_density_gamma` (`density_gamma` alias)
- `volume_scatter_gain`
- `volume_absorption_gain` (`absorption_gain` alias)
- `volume_opacity_clamp` (`opacity_clamp` alias)
- `volume_step_scale`
- `preset`
- `secondary_diffuse_samples_3d`
- `transmission_samples_3d`
- `object_audit_enabled`
- `object_audit_max_dimension`
- `volume_tint`
- `volume_albedo` / `volume_albedo_tint`

Preferred environment-light override contract:
- `environment_light_mode = "off"` disables the extra environment fill lane
- `environment_light_mode = "top_fill"` uses `top_fill_strength`
- `environment_light_mode = "ambient"` uses `ambient_strength`
- `environment_preset = "sky" | "warm_sky" | "neutral"` selects the resolved
  background gradient before `background_color` tinting
- `background_brightness` (`0.0..4.0`) explicitly controls background/miss
  radiance. When omitted, it is derived from `ambient_strength` for
  compatibility with existing ambient requests.
- `background_color` accepts `{ "r": ..., "g": ..., "b": ... }` or
  `[r, g, b]` with channels clamped to `0.0..1.0`
- `environment_brightness` still maps directly to the persisted
  `0..255` environment brightness value and should be treated as a lower-level
  compatibility override rather than the first-choice authored request field

The headless summary writes a resolved `environment_lighting` object with:
- `mode`
- `preset`
- `ambient_strength`
- `background_brightness`
- `background_brightness_source`
- `background_color`
- `background_top_color`
- `background_bottom_color`
- `ambient_surface_fill_contributes`
- `background_miss_contributes`
- `top_fill_contributes`

## Current Behavior

`--preflight`:

1. parses the request schema
2. applies the runtime scene through the existing bridge
3. optionally validates and attaches the configured VF3D volume source and
   `scene_bundle.json.water_source` water-surface sidecar
4. resolves the native 3D route
5. prepares a native 3D frame in memory
6. writes `ray_tracing_headless_summary_v1`

`--render` runs the same readiness path and then writes BMP frames to:

```text
<output.root>/frames/frame_%04d.bmp
```

Frame filenames use the requested absolute render frame index. For example, a
single-frame request with `render.start_frame = 17` writes
`frames/frame_0017.bmp`.

When `progress.progress_path` is set, the render CLI now also writes a
`ray_tracing_render_progress_v1` JSON file with stage transitions such as
`loading_settings`, `applying_runtime_scene`, `runtime_scene_applied`,
`attaching_volume`, `resolving_native_route`, `preparing_native_frame`,
`bvh_ready`, `object_audit`, `object_audit_ready`, `preflight_ready`,
`rendering_frame`, `writing_frame`, and `completed`.

Headless object-audit summaries are enabled by default but capped by
`inspection.object_audit_max_dimension`, which defaults to `160` pixels on the
longest side. The audit still records per-object primary hit counts, but uses a
downsampled primary-ray pass and scales hit counts by the audit stride so large
worker renders do not perform a full-resolution diagnostic ray pass before the
first frame. Set `inspection.object_audit_enabled` to `false` to skip this
diagnostic pass entirely for production-only runs.

The frame index starts at `render.start_frame` and writes `render.frame_count`
frames. The summary reports:

- `rendered_frames`
- `frames_rendered`
- `outputs.frame_dir`
- `outputs.first_frame_path`
- `outputs.last_frame_path`
- `render.has_denoise_enabled_override`
- `render.denoise_enabled`
- `denoise.has_request_override`
- `denoise.enabled`
- `denoise.applied`
- `volume_visible`
- `volume_summary_built`
- `volume_summary.density_non_zero_cell_count`
- `water_surface_source_found`
- `water_surface_loaded`
- `water_surface_mesh_attached`
- `water_surface.frame_selection_dynamic`
- `water_surface.selected_first_frame_path`
- `water_surface.selected_last_frame_path`
- `water_surface.triangle_count`
- `water_surface.grid_w`
- `water_surface.grid_d`
- `water_surface.wet_columns`
- `water_surface.surface_min_y`
- `water_surface.surface_max_y`
- `water_surface.material.ior`
- `water_surface.material.absorption_distance_m`
- `water_surface.material.absorption_rgb`
- `water_surface.payload.applied`
- `water_surface.payload.ior`
- `water_surface.payload.absorption_distance_m`
- `water_surface.payload.transparency`
- `water_surface.payload.tint_rgb`
- `render_stats.hit_pixels`
- `render_stats.visible_pixels`
- `render_stats.nonzero_pixels`
- `render_stats.max_radiance`
- `render_stats.max_rgb`
- `render_stats.emissive_area_candidate_count`
- `render_stats.emissive_area_selected_candidate_count`
- `render_stats.emissive_area_visibility_ray_count`
- `render_stats.emissive_area_primary_sample_count`
- `render_stats.emissive_area_recursive_sample_count`
- `render_stats.emissive_area_full_scan_fallback_count`
- `render_stats.mirror_dominant_pixels`
- `render_stats.mirror_base_attenuated_pixels`
- `render_stats.mirror_reflection_hit_pixels`
- `render_stats.mirror_emitter_reflection_pixels`
- `render_stats.mirror_geometry_reflection_pixels`
- `render_stats.max_mirror_dominance`
- `render_stats.max_mirror_specular_reflection_radiance`
- `render_stats.max_mirror_base_radiance_before_attenuation`
- `render_stats.max_mirror_base_radiance_after_attenuation`
- `render_stats.total_mirror_specular_reflection_radiance`
- `render_stats.total_mirror_base_radiance_before_attenuation`
- `render_stats.total_mirror_base_radiance_after_attenuation`
- `render_stats.denoise_temporal_frame_count`
- `render_stats.denoise_raw_pixel_count`
- `render_stats.denoise_reconstructed_pixel_count`
- `render_stats.denoise_stable_interior_sample_count`
- `render_stats.denoise_rejected_edge_sample_count`
- `render_stats.denoise_preserved_transparent_pixel_count`
- `render_stats.denoise_preserved_mirror_glossy_pixel_count`
- `render_stats.denoise_skipped_unstable_temporal_pixel_count`
- `render_stats.denoise_skipped_invalid_surface_pixel_count`
- `render_stats.denoise_raw_radiance_luma_total`
- `render_stats.denoise_reconstructed_radiance_luma_total`
- `render_stats.denoise_radiance_luma_delta`
- `object_audit_summary.enabled`
- `object_audit_summary.width`
- `object_audit_summary.height`
- `object_audit_summary.sample_count`
- `object_audit_summary.full_resolution_pixel_count`
- `object_audit[*].object_id`
- `object_audit[*].material_id`
- `object_audit[*].alpha`
- `object_audit[*].reflectivity`
- `object_audit[*].roughness`
- `object_audit[*].emissive_strength`
- `object_audit[*].texture_id`
- `object_audit[*].texture_strength`
- `object_audit[*].texture_scale`
- `object_audit[*].texture_offset_u`
- `object_audit[*].texture_offset_v`
- `object_audit[*].texture_seed`
- `object_audit[*].texture_pattern_mode`
- `object_audit[*].texture_coverage`
- `object_audit[*].texture_grain`
- `object_audit[*].texture_edge_softness`
- `object_audit[*].texture_contrast`
- `object_audit[*].texture_flow`
- `object_audit[*].texture_color_depth`
- `object_audit[*].texture_surface_damage`
- `object_audit[*].packed_color`
- `object_audit[*].primitive_count`
- `object_audit[*].triangle_count`
- `object_audit[*].primary_hit_pixels`
- `object_audit[*].center_screen`
- `inspection.camera_zoom`
- `inspection.camera_position`
- `inspection.camera_look_at`
- `inspection.environment_brightness`
- `inspection.light_intensity`
- `inspection.light_radius`
- `inspection.forward_decay`
- `inspection.volume_scatter_gain`
- `inspection.volume_step_scale`
- `inspection.preset`
- `inspection.secondary_diffuse_samples_3d`
- `inspection.transmission_samples_3d`
- `inspection.caustic_mode` (`disney_v2` only; `analytic` default, `off`,
  `transport` for explicit caustic cache transport)
- `inspection.caustic_transport_engine` (`exploratory_lens_transport` default;
  `photon_map` selects the explicit photon population/query route)
- `inspection.caustic_product_mode` (`off`, reference modes, or explicit
  `production`/`photon_map`)
- `inspection.caustic_photon_consumer` (`direct_map` or `cache_bridge`)
  - `direct_map` evaluates the surface photon map at each actual opaque receiver
    hit using the already resolved material's diffuse BSDF. Primary, transmitted
    and reflected receivers share this response; arriving path throughput is
    applied by the enclosing transport owner. It neither deposits nor samples the
    surface bucket bridge, and the host does not add a selected transmitted
    receiver a second time.
  - `cache_bridge` retains the explicit bucket-centroid reconstruction path.
    It is an approximation distinct from actual-hit direct-map evaluation.
  - Receiver accounting sums count query calls; they are not integrated power
    or final camera-pixel radiance. Compare emitted/stored photon flux separately
    from receiver BSDF response and display-encoded image differences.
- `inspection.caustic_photon_render_prep_population_enabled`
- `inspection.caustic_photon_render_contribution_enabled`
- `inspection.caustic_photon_surface_diagnostics_enabled` (default false;
  writes per-frame landing and reconstructed-query JSONL)
- `inspection.caustic_photon_sample_budget`
  - Surface-only maps support up to 1,048,576 emitted photons and records;
    the owned volume/beam route remains limited to 262,144. Progress exposes
    `photon_budget.requested/effective/limit/limited`. Post-frame photon runtime
    reports emitted count, record capacities/storage bytes, capacity rejections
    and prepared support-neighbor limit in `budget`. These record-storage bytes
    exclude other process memory. Compare requested/effective/emitted counts;
    larger requests are explicitly capped.
  - `k_nearest` uses population-derived sample-centered supports. The explicit
    gather-neighbor setting tunes other gather estimators. Gather max radius is
    normalized to be at least query radius. See
    [bounded quality qualification](photon_quality_presets.md) for measured limits.
- `inspection.caustic_photon_max_path_depth`
- `inspection.caustic_photon_surface_query_radius`
- `inspection.caustic_photon_surface_gather_max_radius`
- `inspection.caustic_photon_surface_gather_neighbors`
- `inspection.caustic_photon_surface_radiance_scale`
- `inspection.caustic_photon_surface_allow_active_medium_receiver` (default
  false; opt in for an opaque receiver reached beneath a single open water
  interface)
- `inspection.caustic_sidecar_enabled` (`disney_v2` legacy alias)
- `inspection.caustic_sidecar_strength` (`disney_v2` only)
- `inspection.volume_tint`

For transparent/glass preview work, `emission_transparency` now supports
bounded per-run sampling budgets through:

- `inspection.preset = "glass_preview"`
- `inspection.secondary_diffuse_samples_3d`
- `inspection.transmission_samples_3d`

Use low preview values such as `4/4` or `8/4` for quick validation, then raise
them for slower review or long-review renders when you want cleaner
transmission.

`glass_preview` defaults the run to `emission_transparency` when
`render.integrator_3d` is omitted, and stamps a low-cost preview budget of
`secondary_diffuse_samples_3d = 8` and `transmission_samples_3d = 4`. Explicit
integrator or sample overrides still win.

`glass_review` defaults the run to `emission_transparency` when
`render.integrator_3d` is omitted, and stamps a slower inspection budget of
`secondary_diffuse_samples_3d = 24` and `transmission_samples_3d = 12`.
Explicit integrator or sample overrides still win.

When the target surface is the live visualizer site rather than local docs:

- convert BMP frame outputs to PNG during visualizer staging
- prefer `skills/codework-visualizer-drop/scripts/stage_visualizer_run.py`
  with BMP-to-PNG normalization instead of ad hoc manual copies
- prefer `ray_tracing/tools/publish_render_outputs.sh --mode visualizer`
  or `--mode both` when you want one higher-level command
- prefer `ray_tracing/tools/publish_latest_render_run.sh` when publishing the
  most recent finished run and the default "last frame is the hero frame"
  policy is acceptable
- keep `drop_id` strict:
  `<program>--<job_type>--<YYYYMMDDTHHMMSSZ>--<nonce>`
- if VPS import reports one success plus one failure, check for a stale invalid
  remote staged drop before assuming the new publish failed
- remove stale staged drops with
  `skills/codework-visualizer-drop/scripts/cleanup_remote_visualizer_drop.sh`
  before rerunning the importer when needed

The headless summary now also emits `object_audit`, which inventories the live
runtime `sceneSettings` slots plus built primitive/triangle counts and a
sampled estimate of geometric first hits within the camera ray interval.
Older CLI builds counted geometry in front of the near plane. A zero
`primary_hit_pixels` count can miss small features between samples.
A positive count does not establish visible shading or a hit at the aim.
Check the audit limits, sample stride and resolved shade probes.

The summary also emits diagnostic `timing_breakdown` fields for headless
capacity proofs. Top-level fields separate runtime-scene application, duplicate
scene preflight, native `3D` frame preparation, optional object audit, render
trace, frame analysis/write, optional video encode, and total run time. Nested
`mesh_asset_loader` fields cover runtime-scene read/parse, mesh runtime
document load, cached document copy, cache hit/miss counts, loaded asset bytes,
vertices, and triangles. Nested `scene_builder` fields cover primitive seeding,
mesh append reserve/expansion, BVH rebuild wall time, mesh instance counts, and
expected/appended triangle counts. Treat these fields as diagnostic timing
telemetry for local/private performance proofing, not as promotion gates.

For static file-backed runtime mesh startup proofing, prepared acceleration
summaries also expose persistent BLAS/BVH cache counters:
`blas_persistent_cache_hits`, misses, writes, invalidations, refreshes, read
milliseconds, and write milliseconds. The startup timing matrix mirrors those
as `mesh_local_blas_persistent_cache_read` and
`mesh_local_blas_persistent_cache_write` stages.

The `bvh_summary` object includes diagnostic build microtiming fields for
high-triangle capacity work: allocation, centroid build, inclusive tree build,
range-bounds scans, sort/partition work, node append, final stats, unaccounted
build overhead, range/sort/node call counts, and maximum range sizes. These are
for local performance diagnosis and should not be used as route promotion
criteria.

## Render-Cost and Temporal-Pruning Diagnostics

Use these environment gates when a headless run is meant to explain ray count,
per-ray cost, or temporal-subpass work. Keep baseline beauty renders free of
diagnostic envs unless the comparison explicitly calls for them.

Current default-on render-cost policies:

- pure `tlas_blas` native `3D` renders skip the legacy flattened-BVH build by
  default. Use `RAY_TRACING_NATIVE3D_DISABLE_DEFAULT_TLAS_BVH_SKIP=1` only for
  rollback/parity checks.
- Disney v2 reflected-transmission first-subpass no-hit reuse is default-on.
  Use `RAY_TRACING_DISNEY_V2_REFLECTED_FIRST_SUBPASS_NO_HIT_REUSE_PROBE=0` to
  force old full-trace behavior for regression checks.

Current opt-in diagnostics and candidates:

- `RAY_TRACING_RENDER_TRACE_COST_LEDGER=1` writes the render trace cost ledger
  into the headless summary. Use it for ray-class, material-family,
  direct-light visibility, transmission, and Disney v2 path-cost attribution.
- `RAY_TRACING_FRAME_DATAFLOW_STATE_LEDGER=1` writes frame-dataflow and
  ownership diagnostics into the headless summary. Use it for startup,
  scheduler, scratch, TLAS/BLAS, and frame-lifetime accounting.
- `RAY_TRACING_NATIVE_3D_TEMPORAL_RISK_EARLY_STOP=1` enables the R4 per-pixel
  temporal risk early-stop candidate. It is not a default launcher or desktop
  package setting. The representative textured-glass operator-scene proof did
  not justify promotion, so keep this as an operator/debug option unless a
  future narrower policy earns a new proof.
- `RAY_TRACING_NATIVE_3D_TEMPORAL_BUDGET_HEATMAP=1` emits the temporal budget
  heatmap for threshold review. Pair it with the risk early-stop env when the
  goal is to see which pixels were pruned, held by transparent/material risk,
  held by light/edge risk, or kept as high-budget glass/receiver regions.
- `RAY_TRACING_DIRECT_LIGHT_CLEAR_VISIBLE_DECISION_SAMPLE_PROBE=1` enables the
  stricter all-clear direct-light visibility decision probe. It is useful for
  attribution and ray-count study, but it is not a timing win on the restored
  transparent stack and should stay off for default beauty runs.
- `RAY_TRACING_DISNEY_V2_REFLECTED_TRANSMISSION_SAMPLE_CAP=<n>` is an
  experimental reflected-transmission cap override. The current proven safe
  reflected-transmission default is the guarded first-subpass no-hit reuse
  above, not a blind lower cap.

For tiled A/B reviews, run the exact same request and tile renderer settings
with only the candidate env changed. The promotion review should include:

- rendered pixel-subpass delta
- total ray and transmission/direct-light ray deltas
- max channel delta and count of pixels above small thresholds
- internal tile-line and 1-pixel tile-band changed-pixel density
- side-by-side and amplified-diff images
- the headless summary paths and candidate envs used

The current R4 status is intentionally conservative: high-quality synthetic
reviews showed useful subpass reduction and structurally clean tile borders,
but the representative textured-glass operator-scene proof had nontrivial drift
and no timing win. `RAY_TRACING_NATIVE_3D_TEMPORAL_RISK_EARLY_STOP=1` remains
opt-in only.

When a runtime-scene camera seed provides position but no authored orientation,
the native `3D` render path now auto-aims that camera toward the built scene
center. If the runtime scene provides authored camera orientation fields, those
values win. Supported authored fields are:

- `yaw`
- `rotation_z`
- `rotationZ`
- `transform.rotation.z`
- `look_pitch`
- `lookPitch`
- `pitch`
- `rotation_x`
- `rotationX`
- `transform.rotation.x`

For authored moving-camera scenes, prefer
`extensions.ray_tracing.authoring.camera_focus_target` in the source
LineDrawing request. When present, headless runtime-scene sampling keeps the
authored camera-path position/depth motion but recomputes yaw/pitch each sample
to keep the camera aimed at that target. This is a safer lane than hand-authoring
moving `rotation` / `lookPitch` values for each camera-path keyframe.

For multi-frame requests, the current interpolation samples normalized time
from `0.0` to `1.0` across the requested frame count. A single-frame request
uses `render.normalized_t`. Native `3D` direct-light requests now also honor
`render.temporal_frames` instead of silently collapsing back to one subpass.
When the runtime scene carries `extensions.ray_tracing.authoring.light_path`
and/or `camera_path`, headless multi-frame renders now preserve those sampled
authored positions across the render loop instead of collapsing back to the
first light point.

For transparent-surface review, prefer `render.integrator_3d =
emission_transparency`. `direct_light` remains the faster framing/motion tier,
but it is not the correct final readback for transmissive behavior through
transparent objects.

For PhysicsSim volume handoff, the validation flow now authors a room-style
LineDrawing emitter scene with floor, wall planes, a contrast prism, and one
fluid emitter prism, runs `physics_sim_headless --save-volume-frames`, points
RayTracing at the generated `scene_bundle.json`, and writes higher-resolution
BMP frames under:

```text
ray_tracing/build/agent_runs/physics_trio/volume_handoff_image_export/ray_tracing/frames/
```

The summary validates native `3D` route readiness, successful volume
attachment, nonzero VF3D density ingestion, selected first/last volume frame
paths, loaded first/last VF3D frame indices, and whether the final frame export
produced visible pixels. Manifest-backed and scene-bundle-backed rendering now
resolves VF3D or pack sources by requested render frame.

For PhysicsSim water-surface handoff, the validation flow runs
`physics_sim_headless --water-mode --save-volume-frames`, points RayTracing at
the generated `scene_bundle.json`, imports `water_source`, and appends the
selected PhysicsSim Y-up heightfield frame as native `3D` triangle geometry.
The render mesh maps PhysicsSim height `y` into RayTracing scene-up `z`, so the
water surface displays as a horizontal basin plane while preserving the
producer-side `surface_axis: "y"` contract. The current backend path is
headless only; editor controls and LineDrawing liquid-region authoring remain
follow-up work.

```text
ray_tracing/build/agent_runs/physics_trio/water_surface_handoff_image_export/ray_tracing/frames/
```

For single-frame water optics review, the WTR-5.3 validation flow runs
`physics_sim_headless --water-mode --water-review-ripples`, warms the basin for
18 frames, selects the final `water_surface_000017.json` sidecar through
`scene_bundle.json.water_source`, and renders one `emission_transparency` frame
with contrast geometry behind the imported water surface:

```text
ray_tracing/build/agent_runs/physics_trio/water_optics_review_single_frame/ray_tracing/frames/frame_0017.bmp
```

The test asserts that the review sidecar applied ripples, the selected
heightfield has non-flat finite heights/normals, the water material payload is
active, the camera visibly hits the generated `water_surface` object, and the
render traces through transparent water.

For larger-surface visual review, use
`make -C ray_tracing test-ray-tracing-render-headless-water-basin-surface-review`.
This fixture keeps the same PhysicsSim -> `scene_bundle.json.water_source` ->
RayTracing path, but the standalone Water Basin now resolves to a square X/Z
footprint so the imported surface frame is broad instead of a narrow strip. The
review run uses a lighter `32 x 32` water surface, deterministic review
ripples, a plain basin/floor/wall scene, and a closer camera to produce:

```text
ray_tracing/build/agent_runs/physics_trio/water_basin_surface_review_single_frame/ray_tracing/frames/frame_0011.bmp
```

This is still a headless backend optics/review fixture. The current producer
contract remains the PhysicsSim-authored Y-up heightfield, while the RayTracing
builder now remaps that imported heightfield into a Z-up rendered water sheet.

For moving-light multi-frame water optics review, use
`make -C ray_tracing test-ray-tracing-render-headless-water-moving-light-review`.
This WTR-5.4 fixture warms a standalone PhysicsSim Water Basin for `16` frames,
renders four consecutive RayTracing frames (`0008..0011`) through the generated
`scene_bundle.json.water_source`, and samples an authored
`extensions.ray_tracing.authoring.light_path` across normalized render time:

```text
ray_tracing/build/agent_runs/physics_trio/water_moving_light_review/ray_tracing/frames/frame_0008.bmp
ray_tracing/build/agent_runs/physics_trio/water_moving_light_review/ray_tracing/frames/frame_0011.bmp
```

The test asserts that the selected first/last water surface sidecars are both
loaded, the heightfield evolves between those frames, transparent-water
secondary hits remain active, and the rendered BMP sequence has measurable
frame-to-frame pixel deltas from the moving light over the rippled water
surface.

For long-motion sparse-frame review before object displacement work, use
`make -C ray_tracing test-ray-tracing-render-headless-water-long-motion-review`.
This WTR-5.5 fixture runs PhysicsSim Water mode for `201` frames with `4`
simulation steps per exported frame, samples frames `40, 80, 120, 160, 200`,
and renders full RayTracing basin BMP frames from `scene_bundle.json.water_source`:

```text
ray_tracing/build/agent_runs/physics_trio/water_long_motion_review/ray_tracing/frames/frame_0040.bmp
ray_tracing/build/agent_runs/physics_trio/water_long_motion_review/ray_tracing/frames/frame_0200.bmp
ray_tracing/build/agent_runs/physics_trio/water_long_motion_review/ray_tracing/frames/water_long_motion_contact_sheet.bmp
```

This target is a sparse full-RayTracing basin proof for large time separation:
it shades the actual simulated water surfaces with a moving light inside the
same basin-style render composition and asserts height/image deltas across
sparse frames. Full-length video/output throughput remains a later optimization.

For WTR-6 object-water review, use
`make -C ray_tracing test-ray-tracing-render-headless-water-object-coupling-review`.
This fixture runs PhysicsSim Water mode with `--water-object-fixture`, then
renders full RayTracing basin frames `0008`, `0018`, and `0027` through
`scene_bundle.json.water_source` with a visible block object in the basin:

```text
ray_tracing/build/agent_runs/physics_trio/water_object_coupling_review/ray_tracing/frames/frame_0008.bmp
ray_tracing/build/agent_runs/physics_trio/water_object_coupling_review/ray_tracing/frames/frame_0027.bmp
ray_tracing/build/agent_runs/physics_trio/water_object_coupling_review/ray_tracing/frames/water_object_coupling_review.mp4
```

The BMP sequence is the deterministic acceptance artifact. When local `ffmpeg`
is available, the test also encodes the MP4 review helper without replacing the
full RayTracing basin render path.

For WTR-6.4 longer object-water output, use
`make -C ray_tracing test-ray-tracing-render-headless-water-object-coupling-long-review`.
The target is profile-driven:

```bash
# Small validation profile; this is what the make target runs by default.
make -C ray_tracing test-ray-tracing-render-headless-water-object-coupling-long-review

# Expensive review profile requested for long visual inspection.
WTR6_LONG_PROFILE=full \
  make -C ray_tracing test-ray-tracing-render-headless-water-object-coupling-long-review
```

The default `smoke` profile warms up `8` PhysicsSim frames, renders `4`
RayTracing frames at stride `5`, and writes:

```text
ray_tracing/build/agent_runs/physics_trio/water_object_coupling_long_review_smoke/
```

The `full` profile warms up `200` PhysicsSim frames, selects `100` output
frames at stride `5` from the evolved Water Basin (`200..695`), uses a looped
overhead light path, and writes the full BMP/MP4 review under:

```text
ray_tracing/build/agent_runs/physics_trio/water_object_coupling_long_review/
```

Useful overrides:

- `WTR6_LONG_PROFILE=smoke|review|full`
- `WTR6_LONG_WARMUP_FRAMES=<n>`
- `WTR6_LONG_OUTPUT_FRAMES=<n>`
- `WTR6_LONG_FRAME_STRIDE=<n>`
- `WTR6_LONG_SIM_STEPS_PER_FRAME=<n>`
- `WTR6_LONG_GRID=<WxHxD>`
- `WTR6_LONG_WIDTH=<px>`
- `WTR6_LONG_HEIGHT=<px>`
- `WTR6_LONG_TEMPORAL_FRAMES=<n>`
- `WTR6_LONG_INTEGRATOR_3D=<emission_transparency|direct_light|disney_v2>`
- `WTR6_LONG_FPS=<n>`
- `WTR6_LONG_RIPPLE_AMPLITUDE=<meters>`

For WTR-6.6 cache-first preview-matrix planning, use the dry-run planner before
launching more PhysicsSim or RayTracing work:

```bash
python3 ray_tracing/tools/wtr66_preview_matrix_planner.py --overwrite
make -C ray_tracing test-ray-tracing-wtr66-preview-matrix-planner-dry-run
```

The default dry-run writes:

```text
ray_tracing/build/agent_runs/physics_trio/wtr66_preview_matrix_dry_run/
```

It creates `matrix_request.json`, `matrix_summary.json`, one planned
`cache_manifest.json`, named selected-frame lists such as `contact_short` and
`every_10`, plus direct-light and Disney-v2 temporal-2 render request sets over
the same planned PhysicsSim cache. It does not run PhysicsSim or RayTracing.

To execute the first local cache/job-runner validation boundary:

```bash
make -C ray_tracing test-ray-tracing-wtr66-preview-matrix-local-job-runner
```

That explicit gate writes:

```text
ray_tracing/build/agent_runs/physics_trio/wtr66_preview_matrix_local_job_runner/
```

It runs one local PhysicsSim water/object cache and submits direct-light plus
Disney-v2 temporal-2 one-frame jobs over the same selected frame set through
`ray_tracing_job_runner`, then validates job status, render summaries, water
mesh attachment, block visibility, secondary hits, and BMP outputs. The harness
prefers the current clang toolchain job-runner binary before the legacy
`build/<arch>` path to avoid stale local binaries.

The water summary reports whether a water source was found, whether the frame
loaded, whether mesh triangles were attached, requested/loaded first and last
frame indices, selected frame paths, grid dimensions, wet/dry/solid column
counts, surface height statistics, finite-normal status, material IOR and
absorption metadata, the resolved RayTracing water payload, and appended
triangle count. The source `material.absorption_rgb` values are absorption
coefficients; the resolved `payload.tint_rgb` values are the Beer-Lambert
transmittance tint used by the native `3D` material path. Per-render-frame
native `3D` preparation reloads the water heightfield for the requested
absolute render frame, so animated PhysicsSim sidecars can move with the
existing camera/light path sampling.

For WTR-6.7C worker-backed external-cache probes, nonzero render start frames
must keep their absolute frame identity. The repaired worker path publishes
`frame_0120.bmp` for `render.start_frame=120`, and RayTracing imports VF3D and
water-sidecar manifests by exact `frame_index` first. The Linux PC proof
`ray-tracing--wtr67c-cache-direct-probe--20260624T173200Z--wtr67crt05`
verified that frame `120` selected `frame_000120.vf3d` and
`water_surface_000120.json`. Treat this as a plumbing/readiness proof, not a
water-quality proof: before longer direct-light or Disney-v2 reviews, inspect
the PhysicsSim water sidecars and require meaningful temporal height deltas.

The current volume-handoff smoke uses an explicit oblique inspection camera:

- `camera_zoom: 0.95`
- `camera_position: { x: -3.8, y: -7.2, z: 2.2 }`
- `camera_look_at: { x: -0.2, y: 0.8, z: 1.2 }`
- `light_intensity: 2.6`
- `light_radius: 0.10`
- `forward_decay: 220.0`
- `volume_scatter_gain: 3.0`
- `volume_step_scale: 1.0`
- `volume_tint: { r: 0.35, g: 0.65, b: 1.80 }`

That keeps the render in a readable side/oblique room view instead of the old
overhead floor patch, while giving the VF3D plume a readable blue-biased cue
for inspection without changing the persisted runtime scene or default render
behavior.

Volume density reconstruction is now trilinear instead of nearest-cell, and
`inspection.volume_step_scale` can tighten or loosen the single-scatter march
step relative to the default `voxelSize * 0.5` step. Values below `1.0`
produce finer sampling at higher cost.

`volume.debug_overlay=true` renders direct in-scene density contribution for
diagnosis. It uses the request camera, volume source, surface clipping, density
remap, step scale, and albedo/tint controls, but bypasses light-dependent
single scattering so sparse volume structure is visible even when production
lighting washes it out. Summaries read back this request state as
`volume_summary.debug_overlay_enabled`.

The volume material remap controls are request/readback-only inspection
overrides for reinterpreting the same VF3D scalar cache without regenerating
the simulation:

- `volume_density_scale` multiplies sampled scalar density before scatter.
- `volume_density_gamma` applies the post-scale density curve; values below
  `1.0` lift low-density smoke while values above `1.0` concentrate it.
- `volume_scatter_gain` scales single-scatter brightness.
- `volume_absorption_gain` scales extinction independently from scatter.
- `volume_opacity_clamp` caps the remapped density before scatter/extinction.
- `volume_albedo` / `volume_albedo_tint` accepts `{ "r": ..., "g": ..., "b": ... }`
  or `[r, g, b]` and takes precedence over legacy `volume_tint` when both are
  present.

Defaults preserve the previous direct-density behavior: density scale `1.0`,
density gamma `1.0`, scatter gain `1.0`, absorption gain `1.0`, and an
effectively unbounded opacity clamp.

## Detached Runner

Detached requests preserve their CPU budget, denoising override, and video
output settings. Temporal jobs enable durable tile checkpoints by default.
An explicit `"checkpoint": {"enabled": false}` disables those checkpoints
when a long render favors output throughput; completed frames remain durable,
but an interrupted active frame must be rendered again. Disney adaptive tiles
initialize their retained state before the first tile checkpoint, including
those that have not yet received a sample.

The detached runner is the first Phase 1 execution adapter for long-running
headless work:

```bash
ray_tracing/build/arm64/tools/cli/ray_tracing_job_runner submit --request <request.json>
ray_tracing/build/arm64/tools/cli/ray_tracing_job_runner status --job-id <job_id>
ray_tracing/build/arm64/tools/cli/ray_tracing_job_runner cancel --job-id <job_id>
```

The first detached trio chain now reaches this runner through
`bin/run_trio_detached_job_chain.sh`, which waits on detached PhysicsSim output
and submits the RayTracing render automatically once `scene_bundle.json` is
available. That chain now supports named profiles (`preview`, `review`,
`long_review`, `overnight`) and emits both `chain_status.json` and a
top-level `chain_summary.json` manifest with monitoring cadence metadata and
artifact roots. The manifest now also includes
`monitoring.automation_recommendation`, which is the preferred Codex-side
source of truth for heartbeat scheduling decisions.

Phase 2 truth additions:

- `status` now reconciles stored job state with live PID liveness, the render
  progress file, and the presence of a completion summary
- `status` now also classifies a live job as `stalled` when the process remains
  alive but `updated_at_utc` stops moving past the runner stall threshold
  (currently 15 minutes); this is observational only and does not kill the job
- in-flight render stage changes now also refresh `job_status.json` directly,
  so a long-running detached job no longer leaves the top-level status file
  stuck at the launch stage while `render_progress.json` advances
- `job_status.json` now carries:
  - `stage`
  - `overwrite_policy`
  - `requested_start_frame`
  - `requested_frame_count`
  - `effective_start_frame`
  - `effective_frame_count`
  - `frame_index`
  - `frames_completed`
  - `submitted_at_utc`
  - `started_at_utc`
  - `finished_at_utc`
- `render_progress.json` now carries both `stage` and `state`
- `render_progress.json` and `job_status.json` now also carry:
  - `temporal_subpasses_started`
  - `temporal_subpasses_completed`
  - `temporal_subpasses_total`
  - `completed_tiles_in_subpass`
  - `total_tiles_in_subpass`
  - `elapsed_seconds`
  - `estimated_remaining_seconds`
  - `progress_ratio`
- long single-frame renders can now show real temporal-subpass movement while
  still in `rendering_frame`, instead of looking frozen until the frame
  finishes
- active temporal subpasses can now also expose tile-level movement inside the
  current subpass, so status readers can distinguish "slow but moving" from a
  truly stale worker
- interpret those fields carefully:
  - `temporal_subpasses_started` means the renderer has entered that subpass
  - `temporal_subpasses_completed` means the subpass has fully committed
  - `started > completed` is expected while the current subpass is still
    actively rendering
- `started=6`, `completed=5`, `total=6` means "final subpass active", not an
  automatic failure
- a `stalled` state means "alive but no progress timestamp movement past the
  threshold"; if progress resumes on a later `status` read, the runner can move
  the state back to `running`
- current long single-frame limitation: tile-level progress is now available,
  but there is still no bounce-level or per-ray convergence signal beyond the
  active subpass/tile counters
- `--resume` is contiguous-frame resume, not blind overwrite:
  - if no target frames exist, it behaves like a normal clean submit
  - if a structurally valid contiguous prefix exists, the runner stages a
    reduced effective frame window and preserves normalized-time sampling
    through a `sampling` block in the staged request
  - each completed BMP is published through a same-directory temporary file,
    structural BMP validation, durable file sync, atomic rename, and
    parent-directory sync before it counts as resumable evidence
  - corrupt completed-frame candidates or later frames beyond a missing gap
    are rejected as recovery-required rather than silently skipped
  - if all requested frames are valid, submit fails with an explicit
    "nothing to resume" error
  - if outputs already exist and neither `--overwrite` nor `--resume` is set,
    submit fails explicitly instead of silently clobbering or guessing
- recovery-critical request, progress, status, envelope, report, and completion
  metadata are also published atomically through the durable-write boundary
- a job whose recorded worker PID is dead without a valid result summary is
  reconciled as `interrupted`; its status exposes
  `durable_frames_completed`, `resume_from_frame`, and `resume_available`, with
  stage `resumable` only when a valid completed prefix can be continued
- the runner does not automatically restart interrupted jobs. An operator
  submits the recovery attempt explicitly with `--resume`
- every runner invocation first scans the selected persistent jobs root without
  starting work. Interrupted jobs publish
  `ray_tracing_recovery_descriptor.json` with exact request and recovery-anchor
  SHA-256 values for coordinator reconciliation
- `RAY_TRACING_FLEET_JOB=1` makes `--resume` require the coordinator-provided
  `RAY_TRACING_RECOVERY_DESCRIPTOR_PATH`,
  `RAY_TRACING_RESUME_AUTHORITY_PATH`, and
  `RAY_TRACING_RECOVERY_WORKER_ID`; ordinary local explicit resume remains
  available without pretending to hold a fleet lease
- a fleet authority token is consumed once before renderer spawn and binds the
  source job, worker, lease, request/checkpoint digests, expiry, and output
  generation. The worker and all durable render commits fail closed when the
  output fence is revoked or superseded
- multi-subpass native `3D` jobs now enable schema-2 tile-batch checkpoints
  under `<output.root>/checkpoints`. Every quiescent committed batch preserves
  exact tile accumulation, sample counts, and adaptive state behind immutable
  input, runtime, renderer, and sampling identities
- `--resume` restores the newest compatible complete generation. If that
  generation is corrupt or incomplete, restore falls back to the prior
  committed generation; acceleration structures are rebuilt from the bound
  inputs
- direct request authors can opt in with `checkpoint.enabled`,
  `checkpoint.resume`, an absolute `checkpoint.root`, and bounded cadence via
  `tile_batch_size`, `max_tile_batch_size`, and `max_interval_ms`; see
  `docs/temporal_subpass_checkpoints.md`
- detached submissions now use RayTracing worker protocol v1 by default. The
  runner negotiates the sibling `ray_tracing_worker_runtime`, hashes the
  canonical staged request and selected renderer executable, and then launches
  the worker with a durable `worker_request.json`
- restart-visible `job_status.json` includes `worker_protocol_version`,
  `execution_mode`, `request_sha256`, and `renderer_build_sha256`; these are
  rehydrated from durable client/request state even when the renderer updates
  the shared status file
- `job_runner status` emits that merged record directly. A concurrent renderer
  status replacement cannot remove the negotiated mode or protocol identity
  from the CLI response after the reader has recovered them
- protocol events are immutable JSON files under `worker_events/`, including
  progress, full-frame dirty-region notices, completed-frame checkpoint
  references for completed frames and temporal-subpass generations,
  completion, interruption, and cooperative cancellation
- `RAY_TRACING_WORKER_PROTOCOL_MODE=direct` is the explicit compatibility
  fallback. A missing worker executable may also fall back; a present worker
  that fails negotiation or digest validation fails closed
- see `docs/worker_protocol_v1.md` for the complete version-1 message and
  compatibility contract

Submit creates:

```text
ray_tracing/build/agent_runs/jobs/<job_id>/
  job_request.json
  job_status.json
  render_progress.json
  stdout.log
  stderr.log
  pid.txt
  result_summary.json
  worker_capabilities.json
  worker_request.json
  worker_client_state.json
  worker_cancel.json
  worker_events/
```

The `worker_*` paths are protocol-mode artifacts. `worker_cancel.json` exists
only after cancellation is requested, and the explicit direct fallback does
not create a worker request or event directory.

The staged `job_request.json` is canonicalized to absolute scene/volume/output
paths so detached execution does not break on rebased relative paths inside the
job directory.

Detached path policy:

- `--jobs-root` overrides must be absolute existing directories. Relative,
  missing, or traversal-containing override paths are rejected.
- `job_id` values from generated jobs and outer bundles are treated as one safe
  path segment before any job path is built.
- direct request `output.root` remains an explicit caller-selected artifact
  root, but detached submit requires it to resolve to an absolute non-root path
  before rendering starts.
- outer bundle jobs continue to default artifacts to
  `<job_root>/output/artifacts`.

Successful detached renders may still print informational fallback lines to
`stdout.log` when legacy scene or animation config files are absent. Those
messages are non-fatal for request-driven runtime-scene renders. Trust
`job_status.json.state`, `render_progress.json.state`, and
`result_summary.json.diagnostics` over raw stdout wording.

When using heartbeat follow-ups, delete the automation once the job reaches
`completed`, `failed`, or `cancelled`, so finished jobs do not keep waking the
thread on later visits.

## Validation

```bash
make -C ray_tracing ray-tracing-render-headless
make -C ray_tracing ray-tracing-job-runner
make -C ray_tracing test-ray-tracing-render-headless-preflight
make -C ray_tracing test-ray-tracing-render-headless-image-export
make -C ray_tracing test-ray-tracing-render-headless-volume-handoff
make -C ray_tracing test-ray-tracing-render-headless-water-surface-handoff
make -C ray_tracing test-ray-tracing-job-runner-smoke
make -C ray_tracing test-ray-tracing-job-runner-policy
```

## Managed STL scene authoring

For project-owned STL intake, per-instance shading, safe rebuilds and relocation
proof, use [Managed mesh assets](managed_mesh_assets.md). Keep the complete
project for source rebuildability; a runtime-only render export is a different
guarantee. Existing loose scenes keep their current behavior.

## Typed surface capability discovery

See [M6 graph and producer tools](surface_material_m6_contract.md). The headless
renderer exposes `--surface-capabilities` and `--validate-surface-graph <file>`;
normal scene preflight additionally checks graph/source/geometry combinations.
# Isolated preparation checks

Run fixed preparation gates with a fresh, task-owned `BUILD_DIR_BASE`, for example
`make BUILD_DIR_BASE=/absolute/task/output/build run-headless-smoke package-desktop-self-test`.
Generated worker headers, fixture requests/jobs, and the unsigned app bundle stay
under that root. The fixtures select only executable tools in its
`toolchains/clang/<architecture>/tools/cli` directory; they never fall back to
canonical or legacy binaries. Unsafe, overlapping, symlinked, or occupied fixture
roots refuse before replacement. Existing canonical packages and render evidence
are preserved.

For a job-scoped `RELEASE_ROOT`, package preparation defaults its build/staging
root to `<RELEASE_ROOT>.work/build`; the archive remains at the declared release
root. Worker staging refuses occupied package/sidecar paths. Retained release
preparation must bind the selected roots through its owner before resuming;
changing an approved candidate requires supported source reconciliation.

### Continuous V3 volume reconstruction

The optional `participating_volume_v1.reconstruction` selector admits `box`
(default), `continuous`, or `adaptive`. `phase_tolerance` controls bounded angular
caching in continuous modes. See [normalization, admission limits, storage and
verification](spectral_volume_reconstruction.md) before selecting these modes.

See [V3 balanced edge-aware convergence](spectral_sampling.md) for ordinary render, saved-scene and headless sampling controls.

### Camera rays per spectral photon map

Converge-mode spectral requests accept `camera_samples_per_map: 1|2|4|8` inside
`spectral.sampling`. Bundles above one require `camera_sequence: "progressive"`.
For example, `{"mode":"converge","camera_sequence":"progressive",
"camera_samples_per_map":4,"max_passes":32}` reuses each map for four camera
rays while retaining a 32-map cap. One remains the compatible default. Map
counts and camera-ray counts are reported separately; the convergence thresholds
and checkpoint schedule are unchanged. See [sampling](spectral_sampling.md).


### Ordinary V3 linear films and scattering diagnostics

Ordinary V3 final jobs export unexposed float64 XYZ component films by default,
with saved `surface_path_v1.linear_components: false` opt-out. The native editor
and headless path share the export and scattering-order report. See
[the format, exact recombination rule, storage cost, and qualification](spectral_linear_components.md).

### Timestamped Particle Sim density replay

The recorded-flow handoff renders one selected VF3D density frame per request.
Each file carries its native completed-step index, physical time and step duration.
The qualified 200 Hz particle clock uses two ticks per step. Exported samples
occur every 0.1 seconds with native step indices 0, 10, 20, …, 300 over 0–3 s.
The video uses 10 samples per second. Its ordinal frame 30 is native step 300.

The current Mie density qualification uses `frame_count=1` and
`temporal_frames=1`. The volume loader requires the requested exact frame index.
The density grid is spatially reconstructed from accepted particle positions;
this handoff supplies discrete time samples. Temporal exposure or interpolation
requires its own explicit scene/camera/volume clock mapping and conservation
checks.

## Compact mesh geometry for standalone stills

Pass `--compact-geometry` to the native executable for both preflight and
render of the same ordinary Disney V3 spectral mesh still. The option applies
only to the invocation. Record it with the request and executable hashes for
replay. Omitting it keeps the normal geometry path.

Use a single frame and temporal sample, mesh instances only, and native
two-level acceleration. Volumes, shutter requests, studio batches, photon
diagnostics, procedural solids and curves are outside this mode. An unsupported
representation fails instead of silently expanding the world. Check the exit
code and summary diagnostics before consuming output.

A successful summary includes `compact_geometry.policy` equal to
`indexed_world_v1`. Check `verified_prepares` for 1 at preflight and 2 at
render, and check `indexed_instances` and `world_faces` against the expected
scene. These counts describe the prepared scene, not totals across frames.
The renderer retains the source meshes through frame cleanup. Intersection
candidates use indexed vertices and reconstruct orientation on hits. Material
and UV evaluation use the selected world face. This trades additional hit
arithmetic for lower geometry storage. Texture residency, output storage and
process memory limits still apply.

Run `python3 -B tests/integration/test_compact_geometry.py "$CLI"` with the
local native executable to compare an emissive mesh and receiver on both paths.

## Full-width spectral film rows

For a single ordinary serial V3 spectral still, keep the full request and
scene unchanged. Add `--film-rows 17 32` to preflight and render for rows 17
through 31, counted from zero at the top of the original film. Each address
needs a fresh output root or isolated job directory. Pass the same options
and executable for all addresses. Combine with `--compact-geometry` only for
eligible mesh scenes. No environment switch selects rows.

Use positive film dimensions, one temporal frame, all samples, linear components,
no overwrite and at most one renderer worker. Do not enable denoising, tiling,
sequences, shutter, volumes, probe arrays, sample audits, adaptive grids,
caustic passes or optical capture. An optional path trace belongs to the row
containing its full-film pixel. The full film remains allocated. The option
divides sampling work, not scene preparation or memory requirements.

A row invocation writes a partial BMP and a partial linear component array.
The native summary schema is `optic_film_rows_v1`. Require `film_rows` with
original width, height, frame, inclusive begin, exclusive end, top_left origin
and samples equal to all. When compact mode is selected, also verify the
ordinary sibling compact_geometry record. Check the actual film worker count.
The film, camera and samples are in original coordinates. Output file heights
are end minus begin. Counters and completion refer only to this address.

Before assembly verify exact input, config, executable, summary and output
hashes for each address. Require complete coverage exactly once and matching
camera, film, light and sampling identities. Preserve all eleven XYZ triples
per pixel in top-down order. Read each BMP's declared pixel offset, signed
height and row stride. Never average strips or accept a partial result as a
complete frame. Assembly and distributed scheduling are separate operations.

Run `python3 -B tests/integration/test_spectral_film_rows.py "$CLI"` for
native dense and compact row equivalence against a complete film.
