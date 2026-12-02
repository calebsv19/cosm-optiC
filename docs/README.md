## Development entry — October 31, 2026

- [Main Edit: source lane, installed development-app identity and resume steps](main_edit_worktree.md)
- [Current behavior and qualification limits](current_truth.md)
- [Released desktop 0.21.0 / worker 0.15.0 attribution](release_versions.md)
- [Candidate future work and roadmap interpretation](future_intent.md)

- [Camera framework qualification and Linux portability limits](camera_framework_qualification.md)
- [Local V3 physical shutter stills](v3_physical_shutter.md)

- [Portable event plans, encoder admission and verified native queued recovery](camera_delivery_reliability.md)

The dated updates below retain their original scope and acceptance boundaries.

## October28 — curated uniform-scale assets

[Uniform-scale preparation and qualification](rigid_uniform_assets.md) now supports bracket0.55 and channel0.85/0.52 with native source certificates. Kinetic Machinery Spill qualifies only through tick587; energy fails588 and native continuation refuses1218. No15s/settled-aftermath claim.

- [Complex-bay deck-contact continuation](rigid_deck_contact_continuation.md) — qualified 30-second motion, unchanged gates and finite-deck limits.

- [Contact-placement repair](rigid_contact_placement_repair.md) — conserved free-group impacts, retained resting support and explicit remaining scene gates.
- [Tumbling impact diagnostic](rigid_tumbling_impact_diagnostic.md) — closed-pair angular-momentum failure and obstacle-room motion guard.
- [Gyroscopic rotation repair](rigid_gyroscopic_rotation.md) — conserved angular momentum, free tumbling, contact and compatibility qualification.
- [Non-cubic convex qualification](rigid_noncubic_qualification.md) — unequal-inertia upright prisms, elastic controls and exact playback.
- [32-body crossing and off-center impacts](rigid_crossing_qualification.md) — loaded crossing contact, angular response and unchanged settling gates.
- [32-body mixed-room qualification](rigid_capacity32_qualification.md) — simultaneous contacts, four-obstacle impacts and bounded result storage.

- [Full-capacity larger-room qualification](rigid_larger_room_qualification.md) — mixed contacts, settling and exact ten-second result times.

- [Rolling and torsional contact resistance](rigid_contact_resistance.md) — explicit collision-material lengths and energy/stopping qualification.

- [Analytical sphere and elastic mixed room](rigid_elastic_room_qualification.md) — bounded physics/playback proof and retained sphere settling limit.

- [Twelve-brick offset query repair](rigid_offset_query_repair.md) — separation certificate and unchanged settling qualification.

- [Twelve-brick capacity and qualification](rigid_twelve_brick_qualification.md) — centered pass, offset query boundary.

# optiC Docs Index

Start here for public repository documentation.

Main Edit rigid motion: [accepted result playback, exact time and source-frame mapping](rigid_result_playback.md).

Current versions: [source, desktop and worker status, proposed targets and release
attribution checks](release_versions.md) (verified October 31, 2026).

Rough-glass checkpoint: [qualified behavior, presets and limits](rough_glass_qualification.md).
Transport contract: [physical glass in Disney V2](physical_glass_transport.md).

Main Edit atmosphere development: [retained attachments, UI/MCP controls, timing and current limits](atmosphere_attachment.md).
Matched atmosphere previews: [evaluation scene and reproduction](atmosphere_evaluation.md).

Scene authoring baseline (September 26, 2026):
- [Current behavior and remaining U2.4 boundary](current_truth.md#september-26-scene-authoring-baseline)
- [Add, placement, transform and Inspector behavior](editor_workspace.md#u24-add-workflow-in-main-edit-development-slice)

Editor UI closeout and the next material lane (September 20, 2026):
- [Editor workspace behavior](editor_workspace.md)
- [Measured viewport/render material parity gaps](material_viewport_parity.md)
- [Cohesive surface material mapping plan](surface_material_mapping_plan.md)
- [M4 explicit UV assets and tangent transport](surface_material_m4_contract.md)
- [M5 filtering, color spaces and surface response](surface_material_m5_contract.md)
- [M3 retained surface documents and face regions](surface_material_m3_contract.md)

Public identity:
- packaged desktop product: `optiC`
- repository/program key: `ray_tracing`

Last audited: 2026-07-22.

Current public focus:
- dual-toolchain compiler-units rollout now starts at the runtime-scene import
  bridge, with explicit Clang-vs-`fisiCs` build/package selection
  and first-party unit annotations expressed through the portable
  `FISICS_DIM` / `FISICS_UNIT` macros from `<fisics/extensions.h>`
  and current sema coverage on:
  - `src/import/runtime_scene_bridge.c`
  - `src/import/runtime_scene_bridge_authoring.c`
  - `src/app/animation_fluid_scene.c`
  - `src/render/runtime_light_emitter_3d.c`
  - `src/render/runtime_volume_3d_sampling.c`
  - `src/render/runtime_native_3d_sampling.c`
  - `src/render/runtime_volume_3d.c`
  - `src/render/runtime_volume_3d_integrate.c`
  - `src/render/runtime_volume_3d_scatter.c`
  - `src/render/runtime_direct_light_3d.c`
  - `src/render/runtime_visibility_3d.c`
  - `src/render/runtime_camera_3d_rays.c`
  - `src/render/runtime_ray_3d.c`
- shipped native `3D` runtime ladder through `Disney`
- request-opt-in, default-off photon mapping now includes production estimator,
  physical path-weight/support, provenance filtering, finite volume-segment
  normalization, sparse beam-cache, authored light-radiometry, glass tint and
  absorption, and ordinary runtime-mesh lens integration. Stable PPM28-30
  contracts are included. The desktop Caustics selector retains the analytic
  and transport reference modes and adds `Photon Map (Experimental)`; its
  existing persisted settings now drive the photon render-prep lifecycle when
  selected. Diagnostic matrices, PVA expansion, and default promotion remain
  separate
- experimental `Disney v2` remains isolated behind `disney_v2` and now has
  bounded proof support for transparent camera-through accumulation,
  thin-walled/solid glass handling, medium-stack diagnostics, solid
  interior-return contribution, recursive per-vertex BSDF lobe resampling,
  recursive mirror/glossy reflection, ordinary emissive-material endpoint hits,
  primary and recursive emissive-area sampling, cached emissive-light
  candidates, Disney-v2-specific edge-safe denoise/temporal reconstruction,
  default analytic caustic sidecar contribution for the glass-sphere probe,
  and SU4 plane/prism/runtime-mesh mirror surface-unification visual proof;
  remaining promotion blockers are recursive emissive-area policy for larger
  emitter sets, BRDF-evaluated direct-light estimator quality, and repeated
  release-candidate threshold signoff
- Phase 4.1/4.2 headless-agent render request preflight CLI
- first headless PhysicsSim Water Basin sidecar bridge: RayTracing can import
  `scene_bundle.json.water_source`, select animated water heightfield frames,
  append native `3D` water-surface triangles, and report water diagnostics
- explicit environment-light request overrides for headless native `3D`
  renders:
  - mode: `off` / `top_fill` / `ambient`
  - strengths: `ambient_strength` and `top_fill_strength`
  - authored environment fields: `environment_preset`, `background_brightness`,
    and `background_color`
  - resolved headless `environment_lighting` summary fields explain whether
    ambient fill, background miss radiance, or top-fill can contribute
- headless render-cost diagnostics now document the current default/opt-in env
  policy for trace-cost ledgers, frame-dataflow ledgers, R4 temporal risk
  early-stop, temporal budget heatmaps, direct-light probes, and
  reflected-transmission probes
- native `3D` zero-thickness plane surfaces now shade from both camera sides:
  plane-generated triangles are marked `twoSided`, ray hits orient shading
  normals against the incoming ray, and solid rect-prism/runtime-mesh geometry
  keeps explicit single-sided triangle metadata
- deep-render start/resume and export workflow
- hardened worker-backed frame-range continuation workflow:
  seed -> `start_stage = ray_tracing` continuation -> optional publish
  backfill -> grouped visualizer inspection
- worker-backed RayTracing chunks can now preserve one shared animation
  sampling window across separate jobs through
  `--ray-sampling-frame-offset` / `--ray-sampling-frame-count` and
  `bin/plan_ray_tracing_frame_chunks.py`
- tiny trio worker proofs now also cover preferred-home-server routing with VPS
  fallback for cheap validation runs
- menu/editor control-surface truth for native `3D` scene and atmosphere selection
- Material-mode right-pane Active Face Preview for selected generated face groups,
  including alpha inspection, real face-aspect sizing, grounded texture sampling,
  and stable world-up orientation
- narrower native `3D` verification lanes for config persistence, prepared-render parity/scatter, and geometry contracts
- post-`I6` renderer-lane selection before VF3D / `physics_sim` ingestion

## Current State
- `../AGENTS.md`: repo-local start point for fresh agents.
- `docs/AGENT_CONTROL.md`: supported local agent workflow, safe commands,
  failure triage, and forbidden release/registry/remote actions.
- `docs/AGENT_DEMO_PACK.md`: canonical RT-R2 demo pack with stable fixtures,
  expected outputs, and the local queue-bundle dry run.
- `docs/current_truth.md`: current runtime contract and active boundaries.
- `docs/photon_mapping.md`: desktop/headless photon opt-in, retained reference
  caustic modes, implementation map, focused tests, and promotion boundaries.
- `docs/future_intent.md`: near-term renderer and workflow direction.
- `docs/headless_agent_render_cli.md`: `ray_tracing_agent_render_request_v1`
  request schema, preflight/render CLI command, PhysicsSim VF3D handoff,
  water-surface sidecar handoff, and the current render-cost/temporal-pruning
  diagnostic env policy.
- `docs/headless_continuation_visualizer_workflow.md`: operator workflow for
  seed render -> RayTracing-only continuation -> cancel/publish-backfill ->
  visualizer grouping, including shared sampling-window chunks for continuous
  camera/light motion across separate worker jobs.
- `docs/render_review_sets/README.md`: local repo-doc review sets from detached
  renders. These are not the live visualizer website lane.
- `docs/desktop_packaging.md`: `.app` packaging commands, launcher diagnostics, and release-readiness workflow.
- `docs/main_edit_worktree.md`: canonical/Main Edit lane roles, isolated
  development-app identity, and safe checkpoint, integration, and recycle
  gates.
- `docs/build_week_judge_guide.md`: no-rebuild installation, supported platform,
  packaged showcase flow, self-test, and source-level judge test for the OpenAI
  Build Week submission.
- `docs/memory_check_audit.md`: default-off fisiCs memory-check audit
  command, report interpretation, and latest clean RayTracing BVH harness
  summary.
- `docs/smooth_mesh_reflection_quality.md`: `RT-MIRROR-1` proof-first recursive
  mirror fidelity plan, imported STL tessellation versus smooth-normal policy,
  deterministic direct/reflected and nested-mirror fixtures, explicit
  reflection-quality budgeting, reconstruction gates, and large-mesh
  acceptance.

Live visualizer website publication is a separate pipeline:
- stage a `visualizer-run/v1` drop under
  `_private_workspace_artifacts/codework_visualizer_runs/<drop_id>/`
- upload/import it through `skills/codework-visualizer-drop/`
- or use `tools/publish_render_outputs.sh --mode visualizer|both` as the
  higher-level entrypoint
- or use `tools/publish_latest_render_run.sh` when the latest completed run and
  its last frame are the intended publish target

Current verification contract:
- `make -C ray_tracing toolchain-contract`
- `make -C ray_tracing dump-sema-runtime-scene-bridge`
- `make -C ray_tracing dump-sema-runtime-scene-bridge-authoring`
- `make -C ray_tracing dump-sema-animation-fluid-scene`
- `make -C ray_tracing dump-sema-runtime-light-emitter-3d`
- `make -C ray_tracing dump-sema-runtime-volume-3d-sampling`
- `make -C ray_tracing dump-sema-runtime-native-3d-sampling`
- `make -C ray_tracing dump-sema-runtime-volume-3d`
- `make -C ray_tracing dump-sema-runtime-volume-3d-integrate`
- `make -C ray_tracing dump-sema-runtime-volume-3d-scatter`
- `make -C ray_tracing dump-sema-runtime-direct-light-3d`
- `make -C ray_tracing dump-sema-runtime-visibility-3d`
- `make -C ray_tracing dump-sema-runtime-camera-3d-rays`
- `make -C ray_tracing dump-sema-runtime-ray-3d`
- `make -C ray_tracing clang-build`
- `make -C ray_tracing fisics-build`
- `make -C ray_tracing memory-check-audit`
- `make -C ray_tracing clean && make -C ray_tracing`
- `make -C ray_tracing test-stable`
- `make -C ray_tracing test-optic-build-week-showcase`
  - renders the packaged photon-free showcase and verifies its three imported
    mesh assets, TLAS/BLAS route, object visibility, and caustic-off state
- `make -C ray_tracing run-headless-smoke`
  - currently routes through `test-stable` rather than a separate runtime-only lane
- `make -C ray_tracing visual-harness`
  - build-only readiness gate, not an unattended execution surface
- `make -C ray_tracing visual-artifact`
  - unattended source-run first-frame proof; renders and validates
    `ray_tracing/visual_artifacts/source_first_frame/frames/frame_0000.bmp`
    and writes metrics beside it under the ignored `visual_artifacts/` root
- `make -C ray_tracing test-legacy`
- `make -C ray_tracing package-linux-worker-self-test`
- `make -C ray_tracing package-desktop-self-test`
- `make -C ray_tracing package-desktop-refresh`
- `make -C ray_tracing release-bundle-audit`
- Linux worker packaging now follows the Linux build-host architecture by
  default (`linux-x86_64` or `linux-aarch64`)
- Linux worker package self-test validates native ELF architecture and exact
  platform/capability parity across both worker manifests
- `WORKER_VERSION` independently owns worker artifact/runtime identity;
  `VERSION` remains the desktop/source package identity
- `docs/independent_worker_release.md` defines the read-only plan, compatibility
  contract, two typed decisions, host receipt set, and completion gate
- Linux PC worker refreshes must use a package whose manifest reports
  `platform=linux-x86_64`; do not treat an Apple Silicon Mac as limited to
  `linux-aarch64` worker artifacts when the x86_64 package/toolchain lane is
  selected

## Public Runtime Docs
- `README.md` (repo root): product/runtime overview and build/run flow.
- `AGENTS.md` (repo root): fresh-agent read order, safe local commands, and
  mutation boundaries.
- `docs/AGENT_CONTROL.md`: first local headless render workflow and agent
  operating rules.
- `docs/AGENT_DEMO_PACK.md`: selected demo scenes, commands, output roots, and
  worker-bundle dry-run contract.
- `docs/KEYBINDS.md`: current runtime keybind reference.

Public product-facing docs should treat `optiC` as the primary app name and
use `ray_tracing` where repo/runtime identifiers need to stay exact.

## Review Sets
- `docs/render_review_sets/disney_v2_d218_denoise_on_off_visual_proof/index.md`:
  repo-local Disney v2 denoise on/off visual proof.
- private visual-matrix outputs under
  `_private_workspace_artifacts/agent_runs/ray_tracing/disney_v2_visual_matrix/`
  now include primitive glass, transparent interior, mirror/glossy, high-noise
  emitter, imported-mesh pressure, skull-local, and SU4 mirror
  surface-unification matrices.

## Private Planning Docs
- Private scaffold plans and internal execution docs are in the workspace private docs bucket:
  - `../../docs/private_program_docs/ray_tracing/`

## Typed surface capability discovery

See [M6 graph and producer tools](surface_material_m6_contract.md). The headless
renderer exposes `--surface-capabilities` and `--validate-surface-graph <file>`;
normal scene preflight additionally checks graph/source/geometry combinations.

## Post-M6 material design

See the [audit-backed next-step plan](surface_material_post_m6_plan.md) and its
three independent source audits for the correctness, authoring, preparation and
composition roadmap. T0–T4 are adopted in Main Edit through `51cfb1f`; canonical
shared authored texture is 0.8.0. Cleanup `1f49771` addresses memory and diagnostic
acceptance; T5 is explicitly paused.
Source adoption is separate from installed product releases.

T0 hardens noise periodicity, material generation recovery, graph diagnostics and
control availability. See [T0 correctness and recovery](surface_material_t0_contract.md).

T1 delivers the common inspector, assignment commands and complete editing of the
existing graph. See [T1 material authoring](surface_material_t1_contract.md) for
workflow, preservation rules, constrained layout and native verification.

T2 adds immutable resource sharing, PNG cards/relink, portable bundles and reviewed
UV candidate adoption. See [T2 resource workflow](surface_material_t2_contract.md).

T3 combines image and procedural sources with explicit roughness and primitive
region outputs. See [T3 composition](surface_material_t3_contract.md) for the
opt-in schema, editor workflow, response policy and adoption status.

T4 preserves bounded ideal secondary texture detail and reduces measured preview
costs. See [T4 quality, performance and adoption](surface_material_t4_contract.md)
for frozen budgets, fresh checks and remaining conservative boundaries.

- [Local rigid simulation workflow](rigid_scene_workflow.md): explicit local prepare/run, retained selection, inspection and playback.

- [Rigid pillar scene qualification](rigid_scene_qualification.md): BR6 physical tolerances, static recovery, independent STL and local visual proof.
- [Resting dynamic blocks and impacts](rigid_resting_qualification.md): bounded stacking, finite-mass impact and coplanar-face repair.
- [Contact presentation proof](rigid_contact_presentation.md): pixel-level contact checks and correction of the initial gap diagnosis.
- [Six-brick structure](rigid_six_brick_qualification.md): stable dynamic support, heavy finite-mass impact, coupled recovery and ordinary render proof.

- [Six-brick upper-layer toppling and settling limits](rigid_toppling_qualification.md)

- [Support-position creep repair and separately labeled settling qualification](rigid_settling_qualification.md)

- [Unequal-mass six-brick qualification](rigid_unequal_mass_qualification.md) — stable tower, two impacts and final settling.

- [Top-heavy six-brick checkpoint](rigid_topheavy_qualification.md) — primary pass, offset settling failure retained.

- [Contact geometry and angular-drift repair](rigid_contact_settling_repair.md) — closes top-heavy offset settling under unchanged gates.

- [Exact bracket/arch compound-motion bridge](rigid_compound_bridge.md) — child-aware adapter, metadata and bounded motion qualification.

- [Dynamic bracket/arch compound pairs](rigid_compound_pairs.md) — six bounded two-body collision controls.

- [Bounded fast/thin diagnostic](rigid_fast_thin_diagnostic.md) — three accepted missed crossings; CCD unqualified.

- [Compound-cast donor qualification](rigid_compound_cast_donor.md) — retained misses found; initial-state/normal contract blockers remain.

- [Classified cast contract hardening](rigid_cast_contract_hardening.md) —46 cases; explicit initial states and certified face normals; staged adoption remains next.

- [Staged classified-sweep admission](rigid_sweep_admission.md) — retained misses safely refused; swept response remains next.

- [Retained swept-impact response](rigid_swept_response.md) — isolated face response and certified continuation.

- [Bounded resting continuation](rigid_resting_continuation.md) — retained zero-restitution impact, unchanged physical gates and rollback.

- [Isolated gravity-driven swept impact](rigid_gravity_sweep.md) — ballistic impact tick, work accounting and certified remaining time.

- [Gravity-driven rest/recontact](rigid_gravity_contact.md) — pressure certificate, real return events and atomic captured-state continuation.

- [Bounded friction-bearing flat-face support](rigid_friction_support.md).


October 25: [separately qualified support-edge tipping and angular resistance](rigid_angular_support.md) adds bounded authored box profiles; general sliding-edge/concave landing remains separate. Local complex-asset render proof now exists.


October25 successor: [sliding-to-edge transfer](rigid_sliding_edge.md) adds a separately bounded flat-face to moving-edge contact switch. The retained trajectory progresses through the switch; detachment/new-face landing remain separate. See the profile and internal evidence for final qualification counts.

- [Finite-edge departure and detached continuation](rigid_edge_departure.md)

- [Landing from retained detached motion](rigid_retained_landing.md)

October 27 successor: [receiver face qualification](rigid_receiver_face.md) and [complex STL collision status and priority](rigid_asset_collision_status.md).

[Native decomposition artifact intake and current wrench limitation](rigid_decomposition_intake.md).

[Latest wrench jaw diagnosis and atomic source/energy refusal](rigid_wrench_jaw_refusal.md): tick316 rejected, valid315-tick prefix retained; six full asset controls unchanged.

- [Exact rigid result duration and retained continuation](rigid_result_duration.md)

- [Native text fidelity and pixel mapping](text_fidelity.md)
