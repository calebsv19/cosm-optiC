# optiC Agent Control

The native Render workspace can render ordinary matte scenes or a dispersive prism through Disney V3 Spectral.
For the frame controls, optical scene profile, VF3D attachment and repeatable test, see
[Render a spectral frame in the editor](headless_agent_render_cli.md#render-a-spectral-frame-in-the-editor).


This is the supported public agent-control guide for local `optiC`
(`ray_tracing`) workflows. It is intentionally smaller than the full renderer,
release, and worker system.

## Supported Local Surface

The live editor MCP also provides revision-guarded materials and presets through
the shared Materials inspector commands. See [materials MCP](materials_mcp.md)
for stable-ID inspection, typed edits, presets, shared history and persistence.
The bridge supports [live catalog updates](mcp_catalog_updates.md) that preserve
its connection and attached scene. Clients that cache tool definitions can use
`editor_catalog` and `editor_command` to discover and invoke current commands
through the same connection. See that guide for the initial-connection requirement.

Object inventory, base transforms, names, flags, box/plane creation, duplication
and removal use the same retained UI commands. See [object MCP](objects_mcp.md)
for revision guards, legacy preservation and save/reopen verification.

Static render-camera XYZ/yaw/pitch edits use the camera Inspector command. See
[camera MCP](camera_mcp.md) for world-unit conversion, animation refusals and
shared persistence.

Primary-light XYZ/intensity/radius and environment lighting/background edits
share the light Inspector, sliders and menu commands. See [lighting MCP](lighting_mcp.md)
for static/animation boundaries and legacy/attachment preservation.

The Render workspace and MCP also share local single-frame start, progress,
cancel and verified result controls. See [render MCP](render_mcp.md) for exclusive
context, job identity, unsaved-scene capture and result integrity semantics.

For animation review, start with [Preview Range](render_mcp.md#animation-preview-range).
Use Direct Light for camera and object motion, matched V3 stills for lens and
shutter checks, and a short V3 transition clip when timing needs playback.
The [headless guide](headless_agent_render_cli.md#manage-preview-storage) covers
what the app retains, how to keep a result across revisions, and how to prune it.

The File menu and MCP share guarded Open, Create and Save As commands. See
[scene lifecycle MCP](scene_lifecycle_mcp.md) for dirty-scene protection, new-file
publication, attachment continuity and the contained cross-directory dependency-copy boundaries.

Animation setup, camera/light and object channels, scalar keys, retiming,
interpolation, tangents and handles share the retained UI timeline commands. See
[animation MCP](animation_mcp.md) for units, guards and render-frame sampling.

For the end-to-end create/edit/render/Save As/reopen sequence, see
[complete MCP scene workflow](mcp_scene_workflow.md).

The initial supported agent surface is:

- build the headless render CLI
- validate a render request with `--preflight`
- render two BMP frames from the image-export fixture
- optionally run the material-preview CLI for fast surface-treatment checks
- read the JSON summary and generated images from the run directory

The local agent surface does not require a packaged `.app`, website access,
production registry writes, or remote worker jobs.

For the canonical demo pack selected by RT-R2, see `docs/AGENT_DEMO_PACK.md`.

## Setup Assumptions

Use the selected checkout root for the first-render example. Later reference sections use paths such as `make -C ray_tracing` and assume a parent directory containing a checkout named `ray_tracing`. Substitute the selected checkout’s actual path in those sections.

Required local dependencies are the same as the repo build:

- C compiler toolchain
- SDL2
- SDL2_ttf
- json-c
- FFmpeg only when video assembly is required

Generated outputs are ignored by git under roots such as `build/` and
`visual_artifacts/`.

## First Render Workflow

Start in the root of the checkout you want to render with. This example uses the two-frame image-export fixture for both preflight and render. It places the request, summaries and frames in a fresh temporary directory and prints its path. If you already have a verified renderer from this checkout, set `RAY_TRACING_HEADLESS_CLI` to its absolute path to reuse it. Otherwise the block builds the Clang CLI in the new directory.

```sh
(
set -eu
scratch=$(cd "${TMPDIR:-/tmp}" && pwd -P)
run=$(mktemp -d "$scratch/optic-first-render.XXXXXX")
echo "Run directory: $run"
cli=${RAY_TRACING_HEADLESS_CLI:-}
if [ -z "$cli" ]; then
    arch=$(uname -m)
    make -j4 BUILD_TOOLCHAIN=clang TARGET_ARCH="$arch" BUILD_DIR_BASE="$run/build" ray-tracing-render-headless
    cli="$run/build/toolchains/clang/$arch/tools/cli/ray_tracing_render_headless"
fi

python3 - "$run" <<'PYTHON'
import json
from pathlib import Path
import sys

run = Path(sys.argv[1])
fixture = Path("tests/fixtures/agent_render_image_export_request.json")
request = json.loads(fixture.read_text())
scene = fixture.parent / request["scene"]["runtime_scene_path"]
request["scene"]["runtime_scene_path"] = str(scene.resolve(strict=True))
request["output"] = {"root": str(run / "render"), "overwrite": False}
request["progress"] = {
    "summary_path": str(run / "render_summary.json"),
    "progress_path": str(run / "render_progress.json"),
}
(run / "request.json").write_text(json.dumps(request))
PYTHON
"$cli" --request "$run/request.json" --preflight --summary "$run/preflight.json"
"$cli" --request "$run/request.json" --render
)
```

Expect `frames_rendered: 2` in `render_summary.json` and two 160 × 96 BMPs under `render/frames/`: `frame_0000.bmp` and `frame_0001.bmp`. The copied request keeps the checkout’s scene and render settings. Its output paths belong to this run. After checking the results, retire this run’s disposable build directory when you have finished using its CLI.

## Make Targets

Use these routine local gates before broader tests:

```bash
make -C ray_tracing test-ray-tracing-render-headless-preflight
make -C ray_tracing test-ray-tracing-render-headless-image-export
```

For the baseline unattended visual proof:

```bash
make -C ray_tracing visual-artifact
```

That target renders and validates:

```text
ray_tracing/visual_artifacts/source_first_frame/frames/frame_0000.bmp
```

and writes:

```text
ray_tracing/visual_artifacts/source_first_frame/artifact_validation.json
```

## Material Preview Workflow

For material/readback questions where full lighting transport is unnecessary:

```bash
make -C ray_tracing ray-tracing-material-preview-headless
make -C ray_tracing test-ray-tracing-material-preview-headless
```

See `docs/headless_material_preview_cli.md` for the request schema and generated
preview-set publication helper.

## Canonical Demo Pack

Run the RT-R2 demo pack when the agent needs to prove and explain a complete
local demo:

```bash
make -C ray_tracing test-ray-tracing-render-headless-image-export
make -C ray_tracing test-ray-tracing-render-headless-mesh-asset-spheres
```

The selected canonical scene is
`ray_tracing/tests/fixtures/mesh_asset_runtime_spheres/`. It renders three
mesh-asset sphere instances and records route, BVH, object-audit, and BMP output
readback. `docs/AGENT_DEMO_PACK.md` lists the full pack, expected outputs, and
the optional local queue-bundle dry run.

## Worker Bundle Dry Run

The first local worker-package workflow is a dry local queue fixture, not a live
remote submit. The export command is repo-local. The queue validation command
uses the broader CodeWork workspace helper `bin/vps_worker_job_queue.py`; skip
that validation step in a standalone public clone unless that helper is present
beside the checkout.

```bash
python3 ray_tracing/tools/export_worker_queue_fixture.py \
  --fixture \
  --output-root ray_tracing/visual_artifacts/worker_queue_exports \
  --item-name ray-tracing-agent-local-fixture
python3 bin/vps_worker_job_queue.py \
  --queue-root ray_tracing/visual_artifacts/worker_queue_exports \
  validate \
  --item-name ray-tracing-agent-local-fixture
```

This validates local bundle shape only. Live upload, remote submit, worker
package refresh, and visualizer publication are separate operator-controlled
lanes.

## Failure Triage

- Missing CLI binary: rerun the matching `make -C ray_tracing ...` build target.
- Request parse failure: check `schema_version`, relative paths, and JSON syntax.
- Missing scene or mesh sidecar: resolve paths relative to the request file.
- Empty or invalid BMP: rerun the focused fixture target before broad tests.
- Existing output collision: use the request's documented overwrite behavior or
  clean only the generated output root you own.
- Long-running detached job confusion: trust `job_status.json`,
  `render_progress.json`, and `result_summary.json` over raw stdout text.

## Do Not Do In The First Agent Workflow

- edit renderer source
- edit `VERSION`
- build release artifacts
- sign, notarize, upload, deploy, or publish
- mutate `production_registry`
- edit website release metadata or `/agents/` manifests
- submit remote worker jobs
- rely on maintainer-local absolute paths as public instructions

Those actions belong to later release-readiness passes after the public local
contract is stable.

## Managed STL scene authoring

For project-owned STL intake, per-instance shading, safe rebuilds and relocation
proof, use [Managed mesh assets](managed_mesh_assets.md). Keep the complete
project for source rebuildability; a runtime-only render export is a different
guarantee. Existing loose scenes keep their current behavior.

Spatial object/camera/primary-light route authoring is documented in
[Spatial paths MCP](spatial_paths_mcp.md), including authored units, source restoration
and cached catalog dispatch.

[Motion plans and follower orientation MCP](motion_orientation_mcp.md) describes
shared movement intent, preview/restore, direction/axis/focus and up/roll controls.

Managed STL intake and inspection: [MCP workflow](managed_stl_mcp.md).

Optical material transport editing: [shared UI/MCP workflow](optical_response_mcp.md).

## October 12 — repeatable optical comparison matrices

The local MCP runner creates portable comparison projects with a sealed baseline,
saved cells, fixed-sequence native renders, verified hashes and a self-contained
labeled contact sheet. IOR, transmission, absorption distance and uniform
graph-backed frosted roughness use existing shared authoring commands. The
original clean scene and supported attachments are preserved and restored;
partial runs retain completed cells and refuse overwrites. Saved-cell verification
reopens and repeats renders with exact same-build image hashes. Legacy rendering
keeps automatic sampling. See [optical comparisons](optical_comparison_mcp.md).
The catalog adds `render_start_seeded`: 78 named commands plus two fixed tools,
80 total. App 0.18.0 and worker 0.11.0 remain unchanged. Resume of partial matrices,
measured optical calibration and production image-quality acceptance remain
separate. Stop at the bounded verified Main Edit checkpoint.

## October 12 — optical matrix partial-run recovery

New matrix runs use a v2 cell journal with sealed recipe, baseline, copied
resources and native executable identity. `--resume` uses existing MCP commands
to adopt completed unjournaled results, wait for an owned active render or retry
terminal attempts under fresh IDs. Completed cells and uncertain saved scenes
are preserved; source/build drift, unrelated active work and concurrent runners
refuse. Original scene/attachment restoration and explicit saved-cell verification
use the existing owner. Old v1 matrices remain verifiable. See
[optical comparisons](optical_comparison_mcp.md) for the sealed-baseline boundary.
No new native command/schema, renderer kernel or catalog change: 80 tools remain.
App/worker versions remain 0.18.0/0.11.0. Stop at the bounded recovery checkpoint;
partial sample accumulation, remote resume and measured calibration are separate.

When Save reports that the scene committed but directory sync failed, read the
active path, revision and dirty state before taking another action. The file
is visible and its durability is uncertain. A Save As that switched scenes
returns the new path and a warning in the command message. Its dependencies
stay with the new scene. A stale-baseline refusal preserves the externally
changed file and the current working edits.

[Import, scrub and save a ParticleSim density-grid recording](particle_recording.md).

## Optional editor event journal for Capture

Use a fresh directory per recording, owned by the current user with mode
0700. Use 1–80 ASCII letters, digits, underscores or hyphens for its name.

```sh
mkdir -m 700 "$PWD/studio1"
OPTIC_CAPTURE_DIR="$PWD/studio1" /absolute/path/to/editor
```

Set the variable on the native editor process before launch. The directory
name becomes the session ID. With no variable the writer is off. Use a local
private volume supporting hard links. Keep events private. Files contain
Unix microseconds, session, method, revision, selected identifiers, numeric
settings and render job IDs. Each completed file is published atomically as
optic-*.json with schema optic_capture_v1. Journaling is best effort.
Invalid directories and storage failures can leave gaps. Confirm coverage
after capture. Stopping or restarting the editor may interrupt a session.

The editor records successful agent changes to objects, camera pose,
materials, lighting, animation and scene operations from the method list
in src/editor/scene_editor_capture.h. Reads and rejected edits are excluded.
The native render controller separately records accepted starts, verified
finishes, cancellations and failures, including shutter jobs. Manual panel
changes outside those paths and detached jobs require separate markers.
Use Capture event_sync with optic_journal pointing to this session directory,
the same session_id and measured Unix-to-recording anchors.

To reproduce the journal checks with isolated fixture scenes, build the
[native acceptance binary](camera_mcp.md) and run the following from this
repository. The output directory must be new. This opens editor test windows.

```sh
python3 -B tests/integration/test_capture_events.py \
  --binary /absolute/path/to/scene_editor_workspace_visual_test \
  --output-root /absolute/path/to/new-capture-tests
```

## Frame the editor for a recording

Use `viewport_read` to inspect the Scene workspace's editor view. Call
`viewport_frame` with the current document revision. Example arguments for a
group of objects from `object_list` follow.

```json
{
  "expected_revision": 12,
  "object_ids": ["box_2", "box_3", "box_4"],
  "yaw_degrees": 161,
  "pitch_degrees": 68,
  "fill": 0.82,
  "transition_ms": 1500
}
```

Use an empty list for the entire scene or up to 32 different visible IDs.
Angles are editor orbit degrees. Yaw ranges from −180 to 180 and pitch from
−85 to 85. A pitch near zero looks down from above. Fill 0.25–0.95 targets
the projected bounds. Other objects may obscure a subject. Check a test
frame before recording. The command does not hide objects, change selection,
edit the render camera, add keys or advance the document revision.

Set transition_ms to zero for a cut or up to 5000 for an eased move. A
missing starting target gives an immediate fit. Poll `viewport_read` until
`viewport.moving` is false and check the final pose. Navigation, document
changes, workspace changes and resizing can interrupt motion. Another
framing command replaces the current move. An accepted command logs one
`viewport.frame` event when native journaling is enabled. This records a
request, not confirmation of a displayed frame.

The native workspace acceptance binary accepts `--viewport-framing` on a
disposable document with three visible subjects first, followed by context
geometry. It checks camera and document invariants and writes five PPMs.
Setting OPTIC_TEST_VIEWPORT_SEQUENCE=1 adds 144 deterministic renderer
samples at a playback rate of 24 fps. Allow around 2 GB of temporary space.
