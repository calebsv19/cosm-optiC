## 2026-11-18 — Native V3 shutter workflow and sealed delivery

The Render panel and MCP can select Off, Physical or Held World and apply
per-job settings. Scene defaults survive Save and reopen. The desktop uses
the same native capture request as headless and verifies both display and
linear results. Foreground worker admission pins the renderer and transfers
index, time and sampling witnesses. Local delivery proves sparse restart,
archive readback and exact MP4 presentation timestamps. Linux PC equivalence
remains a qualification gate. [Desktop and worker usage](v3_physical_shutter.md#render-panel-and-mcp).

## 2026-11-18 — Recorded motion and participating media in the V3 shutter

Local headless shutter consumes an authenticated rigid result at exact ticks,
including a fixed recorded pose with a moving camera. Opt-in between-tick
reconstruction qualifies a covered contact-free aperture. Ordinary V3
integrates same-time surface and homogeneous volume caustics. The separate
recorded-field estimator consumes pinned VF3D and water heightfields, with
phase-table pins for Particle Sim Mie fields. Native plans and sparse seals
bind the source bytes and clock. See [local shutter usage](v3_physical_shutter.md).

## 2026-11-18 — V3 shutter mirror, glass and surface caustics

Local headless shutter admits translating plane mirrors and the ordinary V3
closed-mesh smooth-glass profile. A fresh surface photon map per exposure
sample covers evaluated glass and matte receivers. Linear XYZ is integrated
after camera-side gathering, and completed captures include native map and
power readback. Sparse sequences pin the glass mesh with the scene.
See [the authored optics workflow](v3_physical_shutter.md#mirrors-smooth-glass-and-surface-caustics).

## 2026-11-17 — Sparse V3 shutter sequences and Held world

Main Edit seals indexed captures and fills missing frames in any selected
order while verifying and reusing completed frames. Held world pins one
authored simulation time and evaluates the continuous camera across the
presentation aperture. This local route covers the authored matte profile.
See [the shutter sequence and Held world workflow](v3_physical_shutter.md).

## 2026-11-17 — Local V3 physical shutter stills

Main Edit adds opt-in physical shutter stills for self-contained authored matte
scenes. The headless route resolves exact exposure times, evaluates authored
camera and geometry for each sample, and integrates unexposed XYZ. The
completion receipt binds the linear film and display image to the resolved plan.
See [the Stage 1 command and admission contract](v3_physical_shutter.md).

## 2026-11-17 — Mie phase tables with VF3D density

The local spectral calibration renderer admits a shared Mie phase table with
a metric VF3D density field in box reconstruction mode. Uniform-density native
renders match the corresponding homogeneous Mie volume pixel for pixel.
Particle Sim's recorded-water-spray qualification adds varying local density,
grid refinement, time-bound frame identities and exact restart frames.
See [the density and phase contract](spectral_volume_reconstruction.md#mie-phase-tables-with-metric-density-fields).

## November 14 — current HDR retained; lower-budget workflow qualified

The user selected current signed HDR OIDN over guided restoration. A retrospective
budget comparison keeps that filter unchanged and identifies two independent
64-sample renders (128 total, two maps) as a balanced candidate on the two known
scenes: full XYZ error rises only 1.23–1.58% versus the accepted 256-sample HDR,
and all four pair/scene replicates pass the fixed budget screens. Single
64-sample renders fail the local 10% error cap in four of eight cases.
Beauty-only OIDN accumulation modes now accept two verified equal-budget batches;
component/variance-guided filters retain four. All 103 tests and actual CLI/raw/
overwrite/parity checks pass. No default or release change. Absolute glass-edge
preservation and unseen-scene generalization remain unqualified.
See [recipe, comparison and limits](spectral_denoise.md#november-14--accepted-hdr-choice-and-two-batch-budget).

## November 14 — fresh-reference guided HDR comparison

A separate experimental variance-guided detail-restoration tool now composes
with signed HDR OIDN using four equal independent raw batches. It uses image
statistics, not native albedo/normal guides. Eight new reference renders compare
the frozen candidate against the exact previous HDR baseline on two known scenes.
Guided XYZ RMSE reductions are 36.48% / 36.97%, versus HDR 39.30% / 39.90%.
All numeric gates pass. Glass-edge feature errors improve 18–21% but still fail
the preservation screen; the tungsten mixed-width screen improves to pass.
The guided image restores grain, and glint recovery is small. Keep current HDR
as the smoother option; neither automatic default promotion nor native guidance
is claimed. Ninety-nine tests, exact native replay and all fresh references pass.
See [usage, comparison and limits](spectral_denoise.md#november-14--variance-guided-hdr-detail-comparison).

## November 14 — recovered HDR qualification and opt-in job workflow

All 16 planned input/reference jobs now complete with unchanged samples and
quality criteria. Reproducing the reference slowdown identified launcher-inherited
low scheduling priority; the exact failed request completed in 505 s at normal
priority, with compared native output bytes unchanged. Subsequent references
completed in 609–706 s under the same 1,800 s limit.

Signed HDR OIDN reduces full-image XYZ RMSE by 39.42% (tungsten) and 39.67%
(changed-geometry/saturated LED). All frozen aggregate, grid, mean and color
gates pass. Feature screens remain failed for glints/edges and the tungsten
mixed glass/fog width. This supports an explicit experimental visual option,
not a feature-preserving or automatic native default.

The new `tools/spectral_render_denoise.py` offers one local command for native
preflight, raw rendering, verified HDR postprocess and completion recording.
It retains raw files, preserves caller configuration resolution, refuses existing
destinations and input drift, and terminates only its owned subprocess on timeout.
All 90 focused/inherited tests and an actual native workflow smoke pass. Native C,
installed apps, versions, packages and release/default behavior are unchanged.
See [HDR usage and measured limits](spectral_denoise.md).

## November 14 — explicit HDR still postprocess follow-up

Main Edit now supplies an opt-in postprocess command for a completed ordinary
V3 headless still, preserving native raw files and writing separate beauty,
difference, preview and hash-bound completion metadata. All 81 focused and
inherited regression tests pass; an actual native still and no-overwrite check
also pass. This is an experimental offline workflow, not a renderer default.

Saturated-color controls exposed retained negative-RGB specks in the original
HDR policy. An explicit signed-part filtering alternative passes four analytic
seeds (9.7–16.5% lower XYZ error), but broader rendered qualification remains
incomplete. The 384×288 campaign completed all eight input batches and one of
eight reference batches; the tungsten reference timed out at its fixed 1,800 s
limit. No full-reference quality gate or production-wide color claim is made.
The next evidence step is diagnosing reference cost and completing the frozen
independent reference set before considering native/default integration.
See [usage and qualification limits](spectral_denoise.md).

## November 14 — offline V3 denoise qualification

Main Edit adds a guarded immutable offline adapter comparing whole-beauty HDR
OIDN with a shared-XYZ, variance-guided component filter. Direct/glass-continuation
layers remain exact; common volume-child weights preserve energy ownership and
canonical recombination. Raw linear films and reconstruction stay unchanged.

Frozen tungsten selection and unchanged LED holdout pass the conservative
component setting, reducing independent regional XYZ RMSE by 11.7% and 10.5%.
Whole HDR reduces more error but exceeds strict preservation screens. The
component result retains visible grain; noisy raw feature screens and small
fixtures do not establish production-wide denoise quality. All 73 focused tests
pass. Keep this offline; higher-resolution/new-geometry and saturated-color
qualification precede ordinary-job/default integration. Native V3 denoise,
installed apps, packages and releases are unchanged.
See [offline denoise usage, evidence and limits](spectral_denoise.md).

## November 14 — bounded independent V3 still batches

Main Edit adds an offline bounded campaign and linear component accumulator for
ordinary V3 full-frame exports. Independent camera/map seeds, fixed per-map
budgets and camera-sample weighting preserve the estimator and canonical total.
Equal-budget batches export empirical variance of the mean; unequal budgets
retain exact weights without a variance claim. Completed jobs resume only under
exact identity; uncertain jobs and incompatible inputs refuse.

Two glass/full-fog source fixtures pass the independent batch comparison with
reconstruction fixed. Eighteen native jobs and 56 focused Python tests qualify
this bounded path, including real resume and unequal 8/128 weighting. Noise
reduction is measured against finite regional references. Rare-event confidence,
whole-frame absolute quality and portable timing remain unqualified. No V3
denoiser, renderer C/default, installed-app or release change is included.
See [independent still batches](spectral_batch_accumulation.md) for usage and limits.

## November 14 — diagnostic budget planner and combined full frames

## November 14 — joint cost and absolute spectral noise diagnostics

The offline absolute-budget planner measures a joint camera/photon cost grid and
reports exposure-scaled XYZ RMS with explicit seed uncertainty. It selects only
measured budgets and refuses insufficient or uncertainty-limited plans. The
bounded original-tungsten/held-out-LED qualification reduced regional variance
without reconstruction changes, but neither met the frozen 0.050 cleanup target;
the 0.010 still target also remains unmet. The independent full-frame joint cost
check passes LED but underpredicts tungsten by 26.5%, failing the 20% timing gate.
Conditional confidence, rare-event
coverage failure and per-job admission limits remain explicit. See
[joint cost and absolute-noise usage](spectral_error_diagnostics.md#joint-cost-and-absolute-noise-planning).
No renderer defaults, C estimator, denoising, installation or release change.

Independent crossed pilots now produce frozen camera/photon budget plans, with
ordinary-job execution and exact linear verification. The original and equal-area
altered-emitter fixtures have matched full-frame and independent regional proof
under both measured spectra. Reconstruction and renderer defaults stay fixed.
See [qualification and remaining timing/quality limits](spectral_estimator.md#november-14-independent-pilot-budget-planner-and-full-frame-qualification).

## November 14 — glint classes, MIS correction and budget balance

Added ordinary disjoint non-scattered indirect diagnostics and corrected a
surface/volume light-PDF mismatch in experimental angular policies. A 100-case
corrected regional matrix separates camera and photon-map noise: glass glint,
beam, haze and indirect color are mostly camera-driven at the tested budgets;
the focused floor needs both camera and map precision. Wider glass splitting
and global QMC do not justify default promotion. Analytic, normal/sanitized,
mixed-transport and headless checks pass within their scope. See
[the findings and next allocation boundary](spectral_estimator.md#november-14-glint-attribution-and-joint-sampling-budget-study).

## November 14 — rectangle solid-angle sampler qualification

Implemented explicit experimental `rectangle_mis` and an ordinary volume-light
ledger stratified by order and source-plane distance. Angular misses fall from
about56.6% to under0.01% in the fixed glass/full-fog fixture. Independent seed
comparisons retain regional, median and timing failures, so no default changes.
Direct/surface-indirect films are exact at matched samples; remaining glint
variance largely belongs to a different, non-scattered component. Analytic,
normal/sanitized, mixed-visible and headless checks pass within their scope.
See [the controls, results and next boundary](spectral_estimator.md#november-14-rectangle-solid-angle-proposal-and-light-diagnostics).

## November 14 — repeated-scatter light sampling ablation

Ordinary V3 accepts diagnostic `volume_direction_sampling: "light_only"` beside
`phase` and coupled `light_mis`. Two independent eight-seed groups per source at
matched CPU time show that removing the continuation mixture does not solve the
colored-patch variance failure. Coupled remains the stronger experimental
reference; neither is default-qualified. Exact unaffected-component isolation,
analytic/normal/sanitized transport and headless regressions pass. Camera, fog,
maps, reconstruction, thresholds and installed/released defaults are unchanged.
See [the ablation and remaining gates](spectral_estimator.md#november-14-angular-light-only-versus-coupled-continuation).

## November 13 — repeated-scatter angular light/direction MIS

Implemented explicit `volume_direction_sampling: "light_mis"` through ordinary
V3 saved profiles, with a bounded solid-angle light proposal, full-support phase
mixture, compensated continuation and matching direct/emitter-hit MIS PDFs.
Near-emitter repeated scattering explains the inspected colored-patch tails.
Independent energy/support, normal/focused-sanitizer transport, source scaling,
exact default replay and ordinary headless regressions pass. Colored-patch
variance improves in the fresh comparisons, but independent region and prior-seed
failures remain. No default, map, reconstruction, installed-app or release change.
See [the estimator contract and all qualification boundaries](spectral_estimator.md#november-13-repeated-scatter-angular-light-and-direction-mis).

## November 13 — continuation roulette and repeated fog scattering

Implemented explicit `continuation_roulette: "fog_survival"`, with compensated
95% survival after volume collisions. Independent equal-time tests improve the
fresh beam variance 27%/33% and pass all comparisons against the preceding
camera-exit policy. Colored-patch and prior tungsten beam gates still fail
against baseline; defaults stay unchanged. A repeated-scatter uniform-radiance
energy reference, analytic/mixed controls, focused sanitizers and ordinary
headless regressions pass. See [policy, evidence and remaining limits](spectral_estimator.md#november-13-continuation-roulette-after-fog-scattering).
No photon reconstruction, installed app or release change.

## November 13 — independent beam and equal-time allocation

Implemented explicit `split_camera_exit`: one additional unscattered camera-path
exit split, with four maximum branches including the fog split. At matched local
CPU time, floor/glint RMS improves 26–43%; tungsten beam and LED floor-edge gates
still fail. Defaults remain unchanged. New independent seeds, prior regressions,
exact tail replay, analytic and mixed glass controls, focused sanitizers and
headless smoke gates pass within their stated scopes. See the
[allocation and remaining gates](spectral_estimator.md#november-13-camera-exit-allocation-and-equal-time-qualification).
No reconstruction, installed-app or release change.

## November 12 — bounded fog/glass estimator qualification

Implemented independent ballistic/scattered segment splitting and bounded
internal-glass reflection/transmission splitting with full continuation state,
component ownership and branch-aware work admission. Fixed-camera measured
source tests reduce pooled floor/glint RMS by 43–70%, but a held-out tungsten
beam gate still fails. Defaults remain unchanged. Independent photon-only work
passes the 1cm ensemble precision gate at 262,144 photons/16 maps; single-map
variation and fixed-kernel bias remain. Analytic transport, focused sanitizers,
ordinary glass/opaque and native headless smoke gates pass. See the
[estimator contract and qualification limits](spectral_estimator.md).
This is Main Edit source/headless evidence; no installed app or release change.

## November 12 — bounded V3 sample attribution and sampler qualification

Ordinary saved V3 profiles support a bounded per-pixel top-sample audit and
selected-path replay without changing the rendered samples. The default hashed
sampler is preserved exactly. An explicit experimental distinct-dimension
camera sampler lowers floor-focus variance in the measured glass/fog fixture,
but fails glint, held-out beam and fine-volume precision gates; it is not promoted
to a quality default. All nine baseline mixed physical groups pass. See
[sampling diagnostics, controls and limits](spectral_error_diagnostics.md#camera-sampling-and-sample-attribution).
This is source/headless qualification, not installed-app or release adoption.

## November 10 — visible source and material response qualification

The ordinary V3 saved-scene route now has a reusable matched visible-spectrum
bench. Eight synthetic source spectra, including an incident-XYZ-matched
white pair, and selective diffuse reflectors were tested with fixed camera,
exposure and scene geometry. A directly shadowed target shows colored indirect
fill with zero direct contribution. The isolated selective amber response
distinguishes the white pair, while the neutral control remains close. All 23
fixed-budget visual cases and 48 independent transfer controls pass their
declared checks. Three tested seed replicas pass the display RMS gate;
broad blue retains visible grain and no general convergence claim is made.
See [visible spectral material response](spectral_material_response.md).
Renderer source and photon reconstruction are unchanged in this bench pass.

## November 10 — ordinary V3 integration and diagnostic ownership

Ordinary supported V3 scenes, native/editor jobs and local headless v2 requests
now share the qualified opaque GI core, default policy, scene-profile parser,
source/material adapters and owned diagnostic report. Generated-overlay Save
preserves retained optical profiles and V3 presets. The native panel exposes
scene transport and camera sample overrides; MCP provides guarded profile
read/set and ordinary V3 job controls. Lit native/headless RGBA replay, native
history/Save/fresh reopen, in-flight cancellation and diagnostic lifetime are
covered by repeatable tests. See the [backend boundaries and diagnostic guide](spectral_transport_backend.md).

RGB-authored source/material spectra remain labeled approximations. Glass
photon maps retain their separate route, with no added/double-counted opaque GI.
Admission limits, generic atmosphere/volume, nested media, checkpoint/resume,
temporal accumulation and remote execution remain explicit boundaries. This is
Main Edit source integration; installed apps and releases are unchanged.

## November 10 — ordinary spectral surface/volume path workflow (prior milestone)

Main Edit adds a local headless `surface_path_v1` route for spectral color
bleeding across planes, boxes and native triangle meshes, with one area or sky
source, per-object diffuse/GGX responses and an optional homogeneous scattering
box. Its quality profile enables the qualified transport together by default;
explicit depth/sample/display reductions are reported in the summary. See
[contract, limits and reproduction](spectral_surface_path.md).

Independent surface, angular, spectral and medium controls pass normal and
ASan/UBSan execution (Mac leak detection disabled). Fixed-budget room images are
visual evidence, not a convergence certificate. Existing photon reconstruction,
prism calibration, V2/Direct Light and editor defaults are unchanged. Saved
editor/general glass integration and nested media remain open. No installed
package, release or canonical adoption is implied.

## November 5 — V3 camera cost and live convergence

V3 reuses exact camera-ray spatial partitions and density integrals across
wavelengths, with bounded per-region storage and an explicit reference toggle.
Headless convergence now publishes live stage/pass/checkpoint snapshots through
the ordinary progress owner and an atomic spectral companion. See
[sampling progress](spectral_sampling.md#live-headless-convergence-progress) and
[camera reuse](spectral_volume_reconstruction.md#exact-camera-segment-reuse).
Continuous reconstruction now admits one validated closed convex mesh using
normalized face-visible kernels; see [convex mesh support](spectral_volume_reconstruction.md#convex-mesh-support).
Open/nonconvex or multiple intersecting meshes remain unsupported. No default
transport-mode change is made.

## November 4 — V3 density-dependent surface gather

V3 supports `surface_map.gather = "adaptive_scattered"` in headless requests and
saved scene profiles. In the editor, select Disney V3 Spectral, enable surface
photon deposition, and cycle Gather between Scene, Adaptive and Fixed. Receipts
record the effective mode and count of widened deposits. Sparse scattered
deposits can use up to twice the base radius; dense regions, unscattered caustics
and uncertain boundaries keep the base radius.

The native editor serializes access to each frame’s mutable continuous-volume
query cache. Repeated adaptive editor renders now return identical image hashes.
The public request checks cover fixed-gather parity, unchanged transport
ledgers, deterministic replay, invalid settings and a coincident-plane guard.
See the [surface and volume reconstruction contract](spectral_volume_reconstruction.md).

Spectral dielectric paths also use coordinate-precision boundary distances,
outgoing-side normal offsets and inclusive shared triangle edges. The prism
regression covers a nine-interface short-corner path and a three-interface
grazing exit. Native optimized and ASan/UBSan builds pass these cases.

## November 3 — V3 reconstruction query-cost qualification

Fixed deterministic angular targets now reuse bounded phase sums across coherent
rays. An 8192-entry spatial cache avoids repeated eight-node lookups, and small
rectangular domains use exact bounds lookup. The phase tolerance, occupied-domain
normalization, support sizes and unsupported-geometry refusals are unchanged.

Two matched 360x258 prism seeds improve from 206.2/201.9 to 116.0/111.7 CPU-seconds.
Under the same 450 CPU-second allowance, complete-pass budgeting fits three new
passes (331.8 seconds) versus two previous passes (408.1 seconds). Estimated
display noise decreases 18.4%; this is a small-sample scene-specific result, not
a general convergence or equal-consumed-time claim. Estimator storage adds 320 KiB.
Exact-mode signed film matches the prior implementation byte for byte.

Native boundary/phase/integration checks, deterministic query-order and cache
reuse checks, ASan/UBSan without leak detection, public spectral regressions,
worker admission, preflight/export and actual native editor rendering pass.
Continuous/adaptive reconstruction remains opt-in; installed/released behavior
and default selection are unchanged. See the [reconstruction contract](spectral_volume_reconstruction.md).

## November 3 — opt-in boundary-aware V3 volume reconstruction

Main Edit now implements fixed continuous and adaptive volume reconstruction in
the shared V3 renderer. Occupied-domain normalization conserves each admitted
kernel; full-span axis-aligned planes partition support. A bounded HG angular
cache falls back to original collision directions when the requested tolerance
cannot be guaranteed. Legacy box reconstruction remains the default.

Native integral, gap/mask, high-anisotropy, changed-camera, thick-ray and refusal
checks pass, including ASan/UBSan (without leak detection). Public request tests,
S3/S4/S5, serial/worker compatibility, headless preflight/image export and the
native editor Direct/Surface/Surface + Volume workflow pass. The editor test also
prepares the stored adaptive profile through ordinary scene rendering. No new
reconstruction UI picker or installed/released package is implied.

See [equations, supported boundaries, budgets and reproduction commands](spectral_volume_reconstruction.md).
Intersecting unsupported geometry is refused; broader geometry coverage and
performance qualification remain prerequisites for default adoption.

## October 31 — Linux camera leak checking completed

The exact released source `805c1c9` (`v0.22.0`, worker `0.16.0`) now passes all
seven camera framework sanitizer gates on native Linux with ASan/UBSan and leak
detection enabled. The compatible runner reports `TracerPid: 0`. A clean control
exits zero; a deliberate 123-byte leak is detected and exits nonzero before the
product tests run. No leak or sanitizer error was observed in these seven gates.
This closes the earlier ptrace execution blocker for this bounded suite; it is
not whole-application or long-render leak qualification. Installed packages,
activation and service state were not changed. Distributed recovery and abrupt
power-loss qualification remain outside this follow-up.
[Repeatable verification and environment requirements](camera_delivery_reliability.md#linux-leak-checking).

## October 31 — reliability release: desktop 0.22.0 / worker 0.16.0

Checkpoint `06d4e8a` is included in release `v0.22.0`, source `805c1c9`.
Portable retained-plan validation, explicit encoder admission and verified native
queued delivery/recovery are now shipped. Exact signed/notarized desktop
installation/startup, worker publication, Registry/snapshot and Linux PC long
activation/admission/service-canary readbacks pass. Source qualification includes
Mac strict ASan/UBSan and Linux strict normal/functional checks; Linux leak
checking remains blocked by the execution environment's ptrace restriction.
The unchanged Mac event plan passes Linux; MPEG-4 passes, while unavailable
H.264 fails preflight before work. Native queue recovery is distinct from
production fleet chunk recovery and hard power-loss pair reconciliation.
[Usage, numeric policy and continuation](camera_delivery_reliability.md).
[Exact release identities and boundaries](release_versions.md).

## October 31 — camera framework released: desktop 0.21.0 / worker 0.15.0

The camera checkpoint `5e1f27a` is released at `8be3d53`, tag `v0.21.0`.
Signed/notarized desktop publication, independent worker publication, public
metadata/readback, Registry CAS and signed snapshot all pass. The exact desktop
is installed and launches locally with a confirmed prior-app rollback. Worker
0.15.0 is active on Linux PC long; installed/runtime/coordinator identities,
service canary and independent readiness pass. See [release identities](release_versions.md).

The dated source-only entries below describe their original checkpoints; this
entry supersedes their release/version status. Numerical, source-adapter,
fractional-render and human visual acceptance limits remain in force. A saved
Mac-authored event proposal was refused by Linux's exact geometry re-derivation
check; its portability is not established by publication or service readiness.
A Linux-native successor passes the installed foreground camera canary: both
102-frame/24-FPS views have exact PTS, full decode and matching physical states,
with cuts, moving lead and Hold/orbit/Resume. Canary MPEG-4 delivery passes; host
H.264 and production queue/chunk recovery remain unqualified. See
[camera qualification](camera_framework_qualification.md).

## Camera framework source checkpoint preparation

The combined camera stages have a maintained `test-camera-framework` gate in the stable test lane and a sanitizer companion. [Qualification and render handoff](camera_framework_qualification.md) defines generic camera behavior, source-specific adapters, integer-render sampling, portable job acceptance and the separate Linux installed-worker canary. Source checkpointing does not update installed apps, worker runtimes or release versions.

## October 31: moving event dolly lead-in

Opt-in event intents now accept a radial dolly lead using existing M5 rest-to-rest limits, fixed future-event aim and exact arrival at the existing Hold orbit. The explicitly opened Events Target page exposes kind/scale; MCP owns full intent limits. Presentation-driven seeking/cuts, retained source guards, shared history and Save/reopen remain in the same owners. See [contract and limits](event_camera_planning.md#moving-dolly-lead-in). Contact-event discovery still requires an admitted physics event stream. Source development only; installed/release versions unchanged.

## October 31 — minimal event planner and recorded surface picking

Render now has an explicitly opened Events tab with Target/View/Review pages, recorded mesh surface focus/pivot picking, candidate guides and guarded Apply through the existing native/MCP document/history owner. A separate inspector shows presentation, simulation, active camera-motion and inspection clocks plus source phase navigation connected to the timeline. Events world geometry and its pick ray share the recorded affine mapping; closing the tab restores ordinary authoring. Native 1280×800/1024×720 UI, actual stdio draft/read/pick, stale guards, Undo/Redo/Save/reopen and camera/legacy playback regressions pass. See [event contract and UI/MCP limits](event_camera_planning.md). Source only; no solver, installed or release change.

## October 30 — event-aware camera placement implemented

Recorded rigid events now support COM/pair/bounds/source-point/side/world focus, separate pivots, FOV/margin/offset/view preferences, three hash-bound proposals, stationary event lead-in, target-aimed M5 Hold orbit and explicit endpoint/aim behavior on Resume. Native/MCP retained selection and atomic replan use shared history and Save/reopen; cuts do not retime a plan. Pure/sanitizer geometry, native source/framing/continuity/refusal checks and actual editor/MCP acceptance pass. See [contract and limits](event_camera_planning.md). Source only; no new physics, installation or release.

## October 30 — recorded volume sources and synchronized delivery complete

Stages 7–8 add pinned complete VF3D v1 Play/Hold/Resume and synchronized edited/angle/matrix video delivery. Native complete-field Hold, provenance/refusal tests, exact 3-second volume and 4.25-second collision comparisons, frame-folder reassembly and focused regressions pass. Automatic temporal diagnostics retain an explicit visual-review boundary. Stages 0–8 now have bounded working implementations; additional source families and framing/polish remain future work. Source only; no solver, installation or release change. See [source limits and delivery commands](sequence_sources_and_multiview.md).

## October 30 — inspection and authoring Stages 5–6 complete

Main Edit adds exact Hold-boundary recorded-target orbits with M5 timing, dependency locks and schema-7 provenance; native/MCP source, camera and shot editing uses shared history and Save/reopen. Separate clock readouts retain presentation, simulation, camera and inspection meanings. Full build, strict/sanitizer orbit gates, native frozen-state/partial-endpoint proof, real UI/MCP and exact 4.25-second output pass. Source only: no new physics, installation or release. See [contract and usage](inspection_sequence_authoring.md). Additional adapters and synchronized multiview remain Stages 7–8.

## October 30 — named cameras and shot clocks (Stages 3–4)

Main Edit adds a strict saved camera rig with stable identities, detached independent views and complete shot selection. Continuous, selected-time and explicit clip clocks derive from the saved schedule. Camera routes/aim use the existing path owner; body/source time remains unchanged by view selection. Snapshot schema 6 authenticates camera clock/pose/lens provenance, and native receipts expose it. [Contract and usage](camera_sequence.md). Source development only: no installation, release, new physics, orbit authoring or UI authoring.

## October 30 — sequence Stage 2 implemented and qualified

Main Edit adds saved play/hold/resume sequences over authenticated rigid results. Body geometry uses exact source ticks while the existing camera and authored lights use presentation time. Snapshot provenance, overlay save/reopen, native image receipts and constant rational video timing are enforced. Full application/headless build and focused regressions pass; 54 native samples compare 324 body poses exactly. Both 24 FPS and 30000/1001 FPS videos have exact PTS and duration. No new physics, named cameras, installed-app or release changes. [Usage and limits](sequence_playback.md). Stage 3 is independent named cameras.

## October 30 — sequence clock Stages 0–1

Main Edit adds a detached `ray_sequence_clock_v1` C contract/evaluator with exact
rational output duration, presentation/simulation/segment-local clocks, contiguous
play/hold mapping, exact source-tick admission and transactional refusal. Strict
C11 and ASan/UBSan each pass2757checks; an independent Fraction oracle passes2799
samples. Seven adjacent timing/route/orientation/timeline gates pass. No runtime
consumer, saved-scene schema, camera selection, video integration, UI or installed
app behavior is enabled. Stage2 source binding and evaluated-frame integration
are next. Source remains on0.20.0/worker0.14.0; no release action.
See [sequence clock contract](sequence_clock.md).

## October 30 — desktop 0.20.0 / worker 0.14.0 released and activated

Release source `2886958f96c86e49e53095fa4af6754b349c62c2`, tag `v0.20.0`,
passed signed/notarized desktop and independently versioned worker publication,
public readback, metadata, Registry CAS and signed-snapshot verification. The
separate ordinary read-only release check is terminal, valid and `current_exact`.
See [version and package attribution](release_versions.md).

The exact release desktop was installed and launched locally with a confirmed
rollback. Installed bytes, native process path and menu-window identity are
verified; unavailable image capture does not add screenshot or interaction proof.
Worker 0.14.0 versioned installation is verified on the home server and Linux PC.
The selected Linux PC long runtime additionally passes current-pointer activation,
loaded supervisor/coordinator identity, dispatch admission, a bounded native frame
canary and fresh readiness with no blockers. The independent fast-worker hold is
preserved. Other host/role runtime activation is not inferred from package presence.

Canonical and persistent Main Edit source are reconciled at app 0.20.0 / worker
0.14.0. This release consumes immutable Ball results; it adds no numerical solver
to optiC and does not extend the scene-specific physical or human visual acceptance
limits recorded below.

## October 29 — reviewed source checkpoint and release preparation

Human-authorized Main Edit engineering is checkpointed at `f53cc03`, with the
committed core_scene 1.11.0 module imported separately at `4236497` from shared
`c483c1ef44adc23a54b0a8f2eb2fc5f9422b256c` (module split
`a33d445ba672a4b6dcd9a0cda69bdf3a4de791cf`). Canonical release/documentation drift
is reconciled by `8efd5a0`; source labels are desktop 0.19.0 and worker 0.13.0.
These labels identify the existing release baseline, not a new package.

Fresh application/headless/probe builds, the aggregate C regression runner,
45 immutable-result consumer checks over all 181 source ticks, headless preflight
and image export, compound metadata and the non-fused constant-hold regression
pass. A test-only native harness with Vulkan validation enabled passes normal
and compact preview controls, interrupted Close, exact stepping, document
identity and host restoration. Its sole instrumentation enables validation;
the product source retains its ordinary validation policy.

All scenes, raw/lossless frames, videos, saved projects, installed apps and
immutable physical results are preserved. Ball numerical source is not adopted.
Kinetic Spill remains qualified only through tick 587, with its tick-588 energy
failure retained; the separate thirty-second bay proof does not generalize it.
Sparse/repeated-frame video cadence and hard camera cuts remain presentation
limits, independent of exact recorded poses. Human motion/visual acceptance is
not inferred from these tests.

New package versions, signing/notarization and finished-candidate verification
remain pending the selected desktop/worker artifact scope and ordinary release
preparation. Public publication, push/tag, Registry current/snapshot, installation,
Desktop refresh and deployment/worker rollout are excluded.

## October28 — curated uniform-scale assets

[Uniform-scale preparation and qualification](rigid_uniform_assets.md) now supports bracket0.55 and channel0.85/0.52 with native source certificates. Kinetic Machinery Spill qualifies only through tick587; energy fails588 and native continuation refuses1218. No15s/settled-aftermath claim.

## October 28 — complex-bay deck-contact continuation

The seven-body bay now completes 7,200 genuine ticks / 30 seconds with exact
normal/sanitized native replay and optiC playback. Measured contact witnesses
replace the physical profile's support-band approximation; physical limits and
rollback remain unchanged. The arch and both probes settle by the declared final
window; the bracket and U-channel leave the finite deck. See
[qualified continuation](rigid_deck_contact_continuation.md).

## October 28 — exact rigid recording duration

The local rigid result envelope is now 14,400 ticks / 60 seconds, with an explicit
record-and-replay budget up to 1800 seconds. Stored bundles have no automatic
expiry. The analytic full-minute control passes; the separately repaired bay now
completes 30 seconds under unchanged physical/rollback gates. See
[duration contracts and qualification](rigid_result_duration.md).

[Latest audited source-region compiler and bounded elastic jaw response](rigid_source_region_compilation.md): seven-child source-exact wrench; centered deep-jaw motion now passes the existing physical gates.

## October23 — bounded friction-bearing support continuation

[Latest wrench jaw diagnosis and atomic source/energy refusal](rigid_wrench_jaw_refusal.md): tick316 rejected, valid315-tick prefix retained; six full asset controls unchanged.

**Latest native collision boundary:** [existing decomposition artifact intake and U-channel/wrench results](rigid_decomposition_intake.md). Six controls pass; the deeper wrench jaw impact remains failed under unchanged gates. Main Edit qualification only.

**Current October 27 collision assessment:** [STL representations, qualified collisions and native intake gap](rigid_asset_collision_status.md); [receiver face successor](rigid_receiver_face.md). These Main Edit results do not imply installed or release adoption.

The retained friction refusal and tangential slide/stop controls now pass with certified flat-face impulses and support forces. Same physical gates and staged-state rollback; normal gravity and one static/dynamic pair. Rolling/torsion, tipping, rotating and general coupled contact remain separate. [Profile](rigid_friction_support.md).

## October23 — gravity-driven resting/recontact continuation

The retained gravity rest/return refusals now complete their impact and two
seconds of rest. Certified pressure reactions, real return events and a staged
contact/energy state preserve existing physical gates and rollback. Friction and
resistance remain refused. [Profile](rigid_gravity_contact.md).

## October23 — isolated gravity-driven swept impact tick

A bounded static/dynamic line profile now reaches actual ballistic contact,
responds at that pose and certifies the remaining quadratic gap. Explicit
work-energy accounting retains existing physical and rollback gates. Later
non-impact gravity integration is unchanged. [Profile](rigid_gravity_sweep.md).

## October23 — bounded resting swept-impact continuation

The retained zero-restitution refusal now advances with its original nonzero
post-impulse residual. A finite-interval supporting-plane certificate reuses the
existing coordinate allowance; larger closing/rotating motion still refuses
with complete rollback. [Profile and qualification](rigid_resting_continuation.md).

## October23 — retained swept-impact response and continuation

Isolated zero-gravity face impacts now advance to actual contact, reuse the
manifold solver and continue only with a conservative whole-compound separation
certificate. The three original thin-plate misses now respond; unsupported
continuation still rolls back atomically. [Profile and proof](rigid_swept_response.md).

## October22 — staged sweep admission closes retained missed crossings

Classified translation-only mesh sweeps now refuse endpoint-clear intervening
impacts atomically. Three retained plate misses become tick-zero safe refusals;
19 other diagnostic histories remain exact. No swept response solver is claimed.
[Scope, verification and remaining boundary](rigid_sweep_admission.md).

## October22 — classified cast contract and face normals hardened

New opt-in translation-only query passes46 normal/repeat/SAN cases, including
all eight retained donor blockers. Max normal error1.93e-16; impact error~0.1µm.
Initial states remain explicit; edge normals can be unresolved; rotation/invalid
motion refuse. Legacy41 results and existing CCD/manifold contracts remain exact.
[Implementation, limits and staged-integration boundary](rigid_cast_contract_hardening.md).
No runtime swept-path adoption, version change or installed/release effect.

## October22 — compound-cast donor finds retained misses; adoption blocked

41 read-only queries match normal/repeat/SAN:33 checks pass,8 remain blocked.
Initially separated plate misses are detected at about0.1µm spatial TOI error.
The wrapper loses initial-contact states; far-origin normals fail the declared
strict gate and rebasing alone is insufficient. No runtime repair or adoption.
[Evidence and concrete hardening boundary](rigid_compound_cast_donor.md).

## October22 — fast/thin diagnostic finds accepted missed crossings

Twenty-two controls classify5 contacts,2 clear motions,12 atomic safe refusals
and3 accepted thin-plate crossings missed between ticks. Normal/repeat/SAN agree
on140 snapshots. Source/collider and analytic sub-tick witnesses confirm the
defect; sealed optiC playback faithfully reproduces it. No runtime/guard repair.
[Diagnostic and next cast-donor boundary](rigid_fast_thin_diagnostic.md).

## October 22 — dynamic compound pairs qualified

Six aligned/spinning bracket/bracket, arch/arch and mixed pairs pass unchanged
physical gates; 2,886 exact normal/replay/SAN snapshots and 415,584 optiC source
vertices per build pass. Ten two-compound contact/rollback/refusal checks per
build pass. No runtime/shared/version change. [Evidence and limits](rigid_compound_pairs.md).

## October 22 — exact compound-motion bridge qualified

Pinned two-child bracket and three-child closed arch now run through child-aware
Ball admission/contact/recovery and authenticated optiC source-frame playback.
Nine cases / 3,849 exact normal-replay-SAN snapshots and 447,432 native source
vertices pass. Elastic support quietness remains failed; a separate dissipative
settling control passes. See [scope, evidence and limits](rigid_compound_bridge.md).
Development source only; no canonical adoption, installation or release.

## October22 — contact placement repaired for free collision groups

Free-group impulses now act at retained poses; static-envelope groups retain
qualified support stabilization. Five collision controls pass fixed momentum and
energy gates, including a mixed resting/free scene and a sphere negative control.
Closed-pair angular-momentum error is below8.76e-14kgm²/s. Existing quiet gates
pass;11172 qualified normal/SAN snapshots match and the32-body legacy crossing
trace is exact. The faster room still refuses its motion budget. The top-heavy
impact settles but fails the unchanged two-upper-brick toppling criterion(1/2),
so that full scene remains unqualified. Local source/tools only.
[Repair, evidence, reproduction and limits](rigid_contact_placement_repair.md).

## October 22 — tumbling impact qualification exposes contact placement defect

Three unequal-inertia tumbling pairs conserve energy and linear momentum but
fail total spin-plus-orbital angular momentum by 0.01246–0.02303 kg m²/s. An
independent COM-shift observer accounts for the jumps to roundoff. The 15-body
obstacle profile refuses tick128 at the unchanged motion budget. Qualification
is failed; free-rotation repair remains valid, and no numerical law was changed.
[Diagnostic, fixed controls and next repair](rigid_tumbling_impact_diagnostic.md).

## October 22 — gyroscopic rotation repaired locally

The native Ball scene owner now couples implicit-midpoint Euler momentum with
Cayley attitude updates for unequal inertia. Ten-second nonprincipal controls,
reversal and tumbling floor impacts pass; 19,693 normal/sanitizer snapshots agree.
The old 0.1597 kg m²/s drift is reduced to 5.31e-14 on the same two-second control.
The retained sphere/cube trajectory remains exact. This is local source/tool
qualification; the earlier video, installed apps and production are unchanged.
[Algorithm, qualification and limits](rigid_gyroscopic_rotation.md).

## October22 — non-cubic convex qualification and render

Six isolated controls and two32-body rooms qualify7688 exact normal/sanitizer
snapshots.15 non-cubic props react; exact2401-tick optiC playback passes. Arbitrary
free precession was an explicit numerical gap in that pre-repair qualification. [Qualification](rigid_noncubic_qualification.md).
The720p Disney V2 ten-second MP4 is verified at16FPS/160frames; full decode
passes, raw frames and successful scratch are retired.

## October 21 — crossing and off-center impacts qualified

Three 32-body ten-second cases pass unchanged physical gates. Both impact
arrangements have loaded crossing contact and two eccentric block strikes, then
settle; 7,203 normal/sanitizer snapshots and all native optiC playback ticks agree.
[Qualification and reproduction](rigid_crossing_qualification.md). This is local
Main Edit source/tool proof; installed and production adoption remain separate.

## October21 — 32-body development qualification

The retained Main Edit native workflow now supports32 bodies/496 pairs with
core_scene1.8.0 and bounded64MiB/4M-node result admission.22 dynamic bodies
settle after simultaneous contacts and all four static obstacles are struck.
[Proof, reproduction and remaining limits](rigid_capacity32_qualification.md).
Installed/canonical/production adoption remains separate.

## October21 — explicit rolling/torsional resistance

Main Edit collision bindings support optional resistance lengths in metres,
with core_scene development1.7.0 physical matching. Thirteen profiles match all
18,733 normal/sanitizer snapshots; independent energy/momentum and analytical
controls pass. The new2mm-material room settles all five dynamic bodies under
unchanged4–6s gates. Original zero-law trajectories remain exact. All4,323
native playback ticks/source vertices agree. See [parameters and qualification](rigid_contact_resistance.md).
Installed/canonical/production adoption remains separate.

## October 21 — sphere settling diagnostic resolved

The mixed-room sphere quiet-window failure is explained by continuing rolling
and later prop contacts. Both speed/spin limits hold from4.020833s; original4–6s
gate remains failed. Seven isolated controls pass normally/sanitized, including
analytical sliding, sustained rolling/spin and an at-rest/drop control. Original
1441-frame replay is exact in each build. No numerical repair or hidden damping;
explicit rolling/torsional resistance would be a separate model feature.
See [the diagnostic follow-up](rigid_elastic_room_qualification.md#follow-up-diagnostic--original-motion-explained).

## October 21 — analytical sphere and elastic room

Main Edit adds verified analytical sphere assets and an explicit zero-cutoff
elastic contact policy through Ball, shared core_scene development1.6.0 and
optiC result playback. Eleven primary cases pass with8,171 exact normal/sanitizer
snapshots. All four props react in both13-body elastic rooms; maximum energy
drift is0.018%. All4,323 room playback ticks/source vertices match. The gravity
room's four props pass4–6s rest gates, but the sphere briefly exceeds speed/spin
limits at the window start; that failure is retained despite rest by6s.
See [contracts, measurements and limits](rigid_elastic_room_qualification.md).
No installed/canonical/worker/release transition.

## October 21 — twelve-brick offset collision and settling qualified

The +2 cm strike now completes six seconds and passes all 84 physical checks
normally and sanitized. The stopped query was a separated pair with a measured
2.227 mm gap; the penetration adapter now permits its existing projection checks
to certify separation after a limited GJK search. Unresolved searches still
refuse. All three upper bricks overturn/fall; every brick settles within the
unchanged 4–6 s gates. Earlier twelve-brick controls and six-brick trajectories
remain exact. Native all-tick geometry, eight ray/material views and the offset
preview pass. No solver law, capacity, tolerance/window, shared API/version,
application VERSION, installed/worker or release transition was made.

## October21 — larger capacity and centered twelve-brick qualification

The local scene/result/playback path now admits16 bodies and120 pairs, with
120 constraints and8 distinct assets. A12-brick/floor/8kg-projectile scene passes
all164 physical checks normally and sanitized under the unchanged6s/4–6s gates.
All2882 snapshots agree; every brick settles. Native playback verifies all source
vertices plus11 ray/material views. Two32-frame/16FPS previews verify and their
raw frames are deleted. The additional2cm offset strike remains unqualified:
a convex query reaches its iteration limit at tick150; rollback preserves the
last accepted state. Next work is that query diagnosis, not a larger count.
Shared optional result consumer source is1.5.0 and requires recompilation.
Installed/canonical/worker/release state remains separate.

## October21 — top-heavy offset settling repaired and qualified

Native support witnesses now use contact depth plus slop instead of the legacy
25mm band, and accepted orientation uses contact-solved angular velocity. The
same six-second/4–6s gates pass for all top-heavy cases normally and sanitized
(194/194 each), plus bottom-heavy/equal-mass and six resting controls. No extra
damping, sleeping, window or tolerance change. Independent geometry/pose,
replay/portable and13-view native presentation checks pass. The initial
band-only bottom-offset regression is retained as failed evidence; the combined
repair passes it. Larger structures and installed/canonical/release adoption
remain separate. See [repair and proof](rigid_contact_settling_repair.md).

## October21 — top-heavy tower: primary pass, offset settling open

Reversed1.25/1.5/1.75/2/2.5/3kg ordering stays stable and passes the original
strike. Native recovery's64-sweep budget refused the heavy coupled load; a
bounded256-sweep scene allowance repairs completion without changing tolerances
or impulse laws. Offset4–6s settling still fails six gates (2.081mm drift,
0.04071m/s,0.19015rad/s,0.00280J). Normal/sanitizer/replay/portable and all-tick/
13-view presentation proof agree. Prior mass arrangement stays exactly unchanged.
Larger structures remain on hold pending focused rocking/contact diagnosis.
See [checkpoint and retained failure](rigid_topheavy_qualification.md).

## October 21 — unequal-mass tower stable, responsive and settled

Six distinct brick masses totaling12kg pass undisturbed and two finite-mass
strikes with unchanged4–6s settling gates. All194 physical checks per build,
4323 exact normal/sanitizer/replay/portable snapshots and13 selected native
render views pass. Runtime mass/inertia and gravity/floor momentum audits pass.
No numerical source, installed-app, version or release change. See
[unequal-mass qualification and scope](rigid_unequal_mass_qualification.md).

## October 21 — support creep repaired; separately labeled settling windows

Ball's native scene adapter now reconciles predicted linear drift with solved
velocity before full-solid recovery. The original and+2cm offset tower strikes
retain toppling and pass the unchanged quiet-state limits over seconds4–6.
All4323 normal/sanitizer/replay snapshots and native geometry/pixel proof agree.
The repaired offset's original3–5s check still fails because rocking lasts until
about3.3s; the later observation does not rewrite that failure. Native delivery
remains240Hz. See [repair, timestep evidence and settling limits](rigid_settling_qualification.md).
No installed-app, package, version, release, shared or remote change.

## October 20 — upper-layer toppling qualified; quiet-position settling remains open

A three-layer, six-dynamic-brick tower stays stable without a strike and loses
its upper layer under a finite 8 kg ballistic projectile. Both upper bricks
tilt past 60° and fall over 0.35 m, with contact-free ballistic intervals.
Normal/sanitizer/replay parity, source-mesh overlap, external linear momentum
and ordinary optiC pose/pixel checks pass. A +2 cm offset repeats the qualitative
effect. Final two-second support creep reaches 2.303 mm (offset: 3.655 mm), above
the existing 2 mm quiet-position gate despite negligible velocities. This slice
adds qualification and diagnostics; numerical runtime and installed apps do not
change. See [toppling proof and limits](rigid_toppling_qualification.md).

## October 20 — six-brick structure and heavy strike qualified

Two crossed layers of three fully dynamic bricks pass all 68 rest/impact checks
normally and under ASan/UBSan, with 2,402 exact snapshot pairs. Settling is below
1 mm; the broad finite-mass strike moves all six bricks by about 0.136–0.186 m.
Full source overlap stays below 0.501 mm. Coupled contact recovery, body-pair
normal-cache identity and a BLAS/world shared-edge remapping miss are repaired.
All ticks/vertices and sixteen selected pixel views pass ordinary native playback.
The structure largely remains stacked; this is not general toppling or pile proof.
See [six-brick qualification](rigid_six_brick_qualification.md). This supersedes
older entries saying six-brick work has not started; release/canonical adoption
remain separate.

## October 20 — contact presentation verified; initial gap diagnosis corrected

The previously reported apparent block separation was a visual-review mistake.
The retained image has continuous orange/blue contact, and six fresh frames are
byte-identical to their originals. A new request-driven native probe and Python
source-ray/RGB reference pass663,552 paired acceleration checks and105,570 reference
pixels, plus six injected-band negative controls. Physics and renderer runtime are
unchanged. The contact-presentation hold is resolved for this bounded local proof;
six-brick and installed delivery have not started. See
[contact presentation proof](rigid_contact_presentation.md). This supersedes the
open presentation note in the earlier resting-contact entry below.

## October 20 — resting dynamic blocks and impacts

The local rigid-scene lane qualifies six five-second resting/impact cases and an
independent finite-mass restitution oracle, with exact normal/sanitizer parity.
Ball reconstructs bounded coplanar imported-asset faces before contact clipping;
maximum accepted overlap is 0.912 mm under the unchanged 2 mm gate. optiC admits
all four base results and matches all 4,804 source poses/mesh samples. A rendered
contact presentation discrepancy remains open, so this is physical/result-geometry
proof, not visual acceptance or general tower qualification. See
[resting qualification](rigid_resting_qualification.md). No installed/release change.

## October 20 — BR4 normal rigid result consumer

Main Edit consumes caller-selected accepted BR3 bundles through shared core_scene
development1.4.0 admission, physical compatibility, exact rational sampling and
normal evaluated/native mesh paths. Source COM/principal mapping, exact quaternion
and result provenance, static-cache invalidation, hidden-instance presentation and
failed-load preservation are explicit. Rendering invokes no Ball physics. See
[rigid result playback](rigid_result_playback.md) for the binding, checked source
adoption, supported time mapping and limits. All181 retained source ticks match
preview/explicit frame poses; transformed vertices agree with an independent
reference within1.78e-15m. Forty-five native cases pass normally and with rigid
module ASan/UBSan instrumentation;16 surrounding regression groups pass. Source
and native proof do not establish installed UI or broader physical acceptance.
BR5 inspection and BR6 laptop/physical qualification remain next. App/worker
labels remain0.18.0/0.12.1 in Main Edit; released canonical0.19.0/0.13.0 is preserved.

## October 18 — desktop 0.19.0 / worker 0.13.0 release complete

Decision Two completed for source commit
`f2cf7472789775cbb2d0f9eb1499577c954c2317`, tag `v0.19.0`. The signed/notarized
macOS arm64 desktop package and independently versioned Linux x86_64 worker
package passed their selected publication and Registry checks. Website metadata,
public readback, production-current promotion, signed snapshot and terminal
verification are complete. Current registered versions are desktop **0.19.0**
and worker **0.13.0**. See [version attribution](release_versions.md) for package
hashes and the separate source, installation and runtime surfaces.

Versioned worker installation on the home server and Linux PC and the exact
loaded coordinator binding passed independent verification. This does not claim
a worker current-pointer rollout, workload dispatch readiness, desktop app
installation or motion/visual acceptance. Main Edit remains at its preserved
app0.18.0/worker0.12.1 development baseline. Earlier dated entries below describe
their original checkpoints and preparation state.

## October 18 — Decision 1 candidate preparation

The qualified Main Edit source/documentation checkpoint `060bc5b` is adopted into
canonical. Authorized Decision 1 has applied canonical candidate app **0.19.0**
and worker **0.13.0**. Registered releases remain desktop **0.18.0** and worker
**0.12.1**; Main Edit retains those development baseline labels until release
reconciliation. See [version status](release_versions.md) for the separate source,
release and runtime surfaces. Packaging/authentication is in progress; no Decision 2
publication or production-current transition is claimed.

## October 18 — current version reconciliation

Current source and registered desktop baseline: **0.18.0**. Current source and
registered independent headless worker baseline: **0.12.1**. Both source checkouts
already contain these labels. The next proposed release is desktop **0.19.0** and
worker **0.13.0**, pending Decision 1. See the [version status and release
checks](release_versions.md) for exact source identities and attribution rules.
Older dated entries below retain their historical version labels.

## October 18 — explicit wet water/glass contact

Opt-in `water_body_boundary_v1.optical_contact: "wet_container"` now validates
rectangular glass walls and prepares a small numerical overlap. Camera and photon
paths use a shared declared-pair medium policy: redundant container faces are null
membership changes, and the water boundary owns the physical water/glass event.
The default `separated` policy retains real air gaps. Source ownership, tolerances,
readback and unsupported shapes are documented in
[clear-water transport](clear_water_transport.md#explicit-watercontainer-contact).

Fresh builds, focused contact tests and surrounding regressions pass except the
previously reproduced emission/transparency adaptive-center failure (33/34 test
groups pass). Native Aquarium comparison keeps lighting, imported water heights,
material values and sampling fixed; only the copied fixture enables wet contact.
This is a transport repair, not acceptance of the final water appearance.
Canonical adoption, installed apps, worker packages and release remain separate.

## October 18 — medium-aware physical photon branch policy

Physical solid dielectric photon paths now use their resolved incident/destination
IOR pair for exact Fresnel branch selection as well as refraction. The separate
compatibility policy remains available. An unresolved physical solid interface
fails before lobe selection; photon flux receives no camera radiance eta-squared
factor. Per-hit policy records identify the pair used. See the
[water transport ownership and qualification map](clear_water_transport.md#ownership-and-editing-map).

Fresh contained headless/test builds and focused interface, medium, nested-path,
TIR and flux tests pass. Surrounding photon/caustic regressions pass; the broader
emission/transparency group retains a pre-existing
`runtime_emission_transparency_adaptive_center_preserved` failure, reproduced
with the pre-repair photon code. At that checkpoint wet-contact geometry was unimplemented; the subsequent
explicit-contact repair is described above. Full camera/photon rough-surface
estimator equivalence remains unimplemented. Aquarium
appearance and temporal acceptance remain separate. Source only; versions,
canonical adoption, installed apps, workers and release state are unchanged.

## October 18 — pixel-area camera sampling

Native multipass 3D rendering samples pixel area with a deterministic progressive
scrambled Sobol sequence, one spatial position per outer pass. Center references
and jittered-grid comparisons remain available; single-pass behavior stays at
center. Geometry, emitter, background and primary scatter queries share sampled
coordinates. Camera mode/revision joins checkpoint sampling identity. Area mode
keeps its full spatial budget pending area-aware adaptive qualification. No
material, UI, MCP or saved-scene schema change. See
[pixel-area sampling contract](pixel_area_camera_sampling.md). Source qualification
is separate from Aquarium, installed-app and release acceptance.

## October 18 — unified water top normals and optical footprint continuity

Unified closed-water tops reconstruct shared vertex normals from neighboring
prepared heights and interpolate them at hits through the existing smooth-mesh
path. Walls/bottom creases, geometry, medium boundaries and optical materials
retain their owners. Glass continuations now share the smooth normal-gradient
field for bounded neighboring-ray transport, with conservative fallbacks at
incompatible events. See [water surface smoothing](water_surface_smoothing.md).

Analytic/continuity/geometry tests, targeted normal-construction sanitizers and
nine affected regression groups pass. Matched512x384/16pass/16trans low-light
stills and selected64pass/64trans references qualify local glint behavior; flat
water and white-glass native controls remain exact. Optical observations identify
additional reflections between ripple crests. Generic material/caustic, temporal
and full Aquarium acceptance remain separate. Primary pixel-area sampling remains
a next quality boundary. Source only; no install, release, scene, UI or MCP change.

## October 18 — bounded rectangular-emitter consistency repair

Authored rectangles are visible to camera/reflection/transmission queries with
shared shape, sidedness and RGB; physical radiance is not multiplied by extra
cosine or distance falloff. Legacy intensity remains explicit. Opaque non-delta
receivers use a disjoint direct-only rectangle estimate, while camera, delta and
glass continuations receive emitter hits, preventing a new overlapping estimate.
Material-emitter proxies retain their existing geometry owner. See the
[emitter contract and qualification limits](light_emitter_transport.md).
Fresh local app/headless/test builds, focused optical/energy checks, 12 affected
regression groups and exact white-glass native control pass. Main Edit source
only; full Aquarium/glint convergence, generic MIS and release acceptance remain
separate. No versions, installed app, worker, scene, UI or MCP state change.

## October 18 — imported clear-water material repair

Imported water now resolves neutral interface color and separate bulk absorption,
without the hidden 0.92 diffuse/opaque mixture or an authored reflection floor.
IOR and microscopic roughness remain authored. Headless payload reports expose
absorption transmittance and diffuse weight separately. See the
[clear-water contract and qualification boundary](clear_water_transport.md).
Native import checks, focused material/transport regressions and a matched local
water-only comparison pass; full Aquarium, photon-enabled appearance and animation
acceptance remain separate. Main Edit source only; no installed-app or worker
release/activation is implied.

## October 17 — exact photon support search and runtime phase/reuse reporting

Photon support preparation uses a temporary balanced spatial index and bounded
neighbor heap. It retains every qualifying-neighbor count, the original distance
predicate and selected radius, record order, normalized kernels and photon flux.
The brute-force implementation remains the numeric/allocation fallback and test
oracle. Dense neighborhoods can still require substantial preparation; this does
not establish linear scaling or a general high-budget preset.

Headless photon preparation emits `photon_runtime_<frame>.json` after each rendered
frame. Reports include process-scope preparation/build/reuse counts, wall-time
phases, live surface-query counts and photon flux totals. Existing summary fields
remain compatible and explicitly identify their preflight snapshot and wall-time
units. Actual camera-gather timing is marked unavailable rather than inferred
from preparation probes or whole-frame time. No optical budget, four-worker
default, UI, MCP or scene-storage change. Source qualification and installed-app
adoption remain separate; versions are unchanged.

## October 16 — bounded BVH traversal work reduction

Traversal reuses successful child-box results only while their tested distance
limit remains unchanged; a closer hit triggers the original test again. Redundant
caller hit-record clears are removed while successful triangle records retain
complete initialization. Geometry, sampling, optical estimates and footprint
transport are unchanged. Fixed-scene native images, independent geometry oracles,
edge/tie/fallback checks, scoped sanitizers and surrounding regression groups pass.
Prepared-ray and material-cache experiments are not retained. This source-only
checkpoint leaves installed Desktop/worker delivery separate.

## October 16 — opt-in headless BVH traversal diagnostics

Headless rendering disables expensive per-node BVH counters by default. Set
`RAY_TRACING_BVH_TRACE_STATS=1` to collect them; `bvh_summary.trace_stats_enabled`
reports availability. Overflow/fallback safety counters remain active in both
modes. Sampling, geometry, optical paths and saved settings are unchanged.
See [headless diagnostics](headless_agent_render_cli.md). This source-only local
qualification does not refresh the installed Desktop app or a worker package.

## October 16 — explicit worker ceilings and lightweight scheduler cost reporting

Main Edit supports explicit native worker ceilings up to12 while retaining the
four-worker default ceiling, CPU budgets/reservations and job limits. Headless
progress no longer implies an interactive-preview CPU reservation; Desktop
initializers preserve preview policy. Native summaries report requested/created
pool/host CPU counts and scheduler wall time, with peak-count/summed-time frame
aggregation. Existing tile and sampled/skipped counters remain unchanged.

Fresh contained application/headless/test builds, policy/aggregation contracts,
eleven relevant regression groups and local native comparisons pass. On the
8-CPU laptop, requested4/8/12 resolves4/8/8: actual12 throughput is unqualified.
All27 candidate images match retained Main Edit baselines exactly, and two-frame
cross-worker controls pass. Shared-host measurements support retaining default4;
no universal speedup or isolated overhead bound is claimed. No renderer estimator,
optical depth, adaptive stopping, photon-map, UI or MCP policy was changed.
Installed Desktop app, original scenes/videos and glass freeze are preserved;
source qualification does not imply a Desktop refresh, version or worker release.
See [headless controls](headless_agent_render_cli.md).

## October 16 — shared opaque reflection footprints across smooth triangle normals

Main Edit carries smooth triangle normal variation through deterministic opaque
reflection and sampled-primary/recursive GGX footprints. The affine world-space
vertex-normal field is independent of object type and UV mapping. The sampled
GGX half-vector keeps its local sample coordinates in each neighboring normal
frame. Constant-normal mirrors retain their previous arithmetic; central rays,
PDF/throughput formulas, depth/roulette and existing glass footprint functions
are unchanged. Polished opaque eligibility remains roughness <=0.08; unsupported
normal response, curves, clamping, grazing/hemisphere failures, large normal
variation and sampler-frame discontinuities retain the conservative fallback.

Fresh contained application/headless builds, independent neighboring-hit/sampler
oracles, material tests and nine surrounding regression groups pass. Native
512-square/32-pass comparisons verify flat plane/imported triangle equivalence,
matching vertex normals, closed-prism front faces and restored smooth-sphere
detail. Fixed-sequence sampling/depth controls and exact replay are retained.
This is source qualification; the installed Desktop app, existing scenes/videos,
UI/runtime/MCP and immutable glass checkpoint remain preserved. No new version,
package, canonical adoption or release is implied. General rough/normal-mapped,
sharp-edge subpixel, concave focusing and arbitrary STL qualification remain open.

## October 16 — bounded smooth-reflection footprint repair

Sampled-primary and recursive GGX reflection continuations now transport coherent
texture footprints for eligible smooth constant-normal opaque mirrors. The
camera neighbors use the same sampled NDF half-vector; central rays, sampling,
PDF/weight formulas, depth and roulette policies remain unchanged. Unsupported
rough, curved, perturbed-normal, transmissive or invalid footprints keep the
conservative fallback. No unfiltered mip bypass or brightness compensation.

Fresh contained headless/test builds, real-sampler neighbor and fallback tests,
lighting/material regression groups and unchanged RT-MIRROR-1 acceptance pass.
The saved one/two/three-reflection comparison has twelve completed native controls,
including 512-square/32-pass stills, unchanged direct references and exact replay.
Selected native chains retain bounded footprints and varying filtered texture
color at later receivers. This is bounded smooth-planar qualification, not a
universal mirror, energy or infinite-depth convergence claim. The glass freeze
remains the parent; UI/MCP/scene formats, versions and installed app are unchanged.
See [footprint contract and qualification](reflection_footprint_probe.md).

## October 16 — per-bounce mirror footprint diagnosis

An opt-in selected-pixel observer records dedicated/sampled reflection receivers,
recursive ray footprints and actual base-color UV/mip choices. In the saved planar
three-mirror fixture, a bounded hit at mirror B spawns an unbounded recursive ray;
later targets select their texture-wide average. Observer-on/off and the retained
M1 image replay are byte exact. No rendering repair or installed-app refresh is
included. See [reflection footprint observation](reflection_footprint_probe.md).
The rough-glass source freeze remains the parent checkpoint; mirror differential
transport repair is the next separate boundary.

## October 16 — rough-glass repair qualification closed

The operator accepted the 512×512 fixed-roughness still quality and authorized a
local Main Edit source checkpoint of the unified glass, deeper-path and compensated
termination work. All retained functional source matches the qualified installed
renderer input. At 32 passes and 32 transmission samples, 16/16/32 versus 32/32/64
changes selected interior/rim raw linear means by at most 0.112%. Use 16/16/32 as
the working orb preset; animation temporal acceptance remains open. Existing
videos, scenes, UI, MCP and installed app bytes are preserved. See
[qualification and remaining limits](rough_glass_qualification.md).

This is a source freeze in the persistent Main Edit branch. App 0.18.0 and worker
0.11.0 are unchanged. Installed build metadata retains its original dirty-source
build identity; checkpointing does not rebuild or relabel that package. Canonical
adoption and public release are separate. The next proposed slice is polished
mirror detail and controlled one/two/three-reflection qualification, beginning
with existing mirror fidelity fixtures. No mirror estimator change is included.

## October 15 — compensated long glass paths

Explicit Disney V2 glass reflection/transmission now treats positive depth values
as roulette-free prefixes. Surviving tail samples receive reciprocal probability
weight; net refraction eta-squared scaling is excluded from survival importance.
A separate full-range stream avoids reusing fixed interface-sampling strata.
Scattering paths no longer stop at 128 boundaries; 128 consecutive straight/null
boundaries and integer overflow remain diagnostic safety failures. Zero lobe
values still disable them; opaque/diffuse, legacy, and general continuation retain
their existing policies. Defaults, saved values, UI and MCP schemas stay unchanged.
See [physical glass transport](physical_glass_transport.md) for scope and limits.

## October 15 — explicit deeper-path qualification support

Runtime diffuse/specular/transmission depth ranges extend to 64 while defaults
remain 3/3/8. Limits retain total-depth, next-lobe semantics. Explicitly deeper
profiles separate general continuation execution from the eight-entry diagnostic
history; historical profiles retain their execution guard. A fixed-size,
thread-local, opt-in termination observer distinguishes glass exits, lobe limits,
sample/medium failures, safety guards and observed general roulette outcomes at
up to 64 selected native pixels. It adds no RNG draws or material compensation.
Glass boundary and legacy primary-transmission safety policies remain distinct.

Fresh Clang application/test builds and fourteen selected regression groups pass,
including deep-limit boundaries, observer scope/thread isolation, physical glass,
roulette, configuration, native render bridge and UI menu contracts. Matched
native depth/seed convergence and local package proof are recorded separately;
support for deeper paths alone does not establish infinite-depth convergence.
See [physical glass transport](physical_glass_transport.md). Existing versions,
saved values, UI/MCP commands and canonical source remain unchanged.

## October 14 — unified physical glass transport

Explicit optical-response glass now uses one medium-aware Fresnel/GGX/Snell
boundary path for Disney V2 camera, reflection and sampled BSDF continuations.
The former smooth-only geometry bypass is removed. Equal indices are the analytic
straight-transmission limit for every roughness, while actual intersections,
medium transitions and absorption remain active. A transformed BLAS interval repair
prevents rejected entry candidates from hiding exit surfaces. New UI and MCP source
are unchanged; legacy material representation remains supported.

Focused physics and geometry tests, including a failing-before/passing-after mesh
exit regression, pass. Small native no-sphere/IOR 1 comparisons are exact at
roughness 0, 0.08, 0.3 and 1. Large matrices are deliberately outside this checkpoint.
See [physical glass transport](physical_glass_transport.md) for equations, estimator
ownership and the bounded verification scope. Packaging/runtime replay evidence is
recorded separately in the private checkpoint; no version or release change.

## October 14 — preview and catalog UI follow-ups

Preview Play/Pause, Loop/Bounce and Close use a dedicated shared control surface,
matching-release activation, F6 traversal and interrupted-gesture cancellation.
Native shared text/theme presentation covers preview diagnostics, frame and selected
marker readouts; normal/compact transport geometry stays inside the qualified
viewport. Timeline, scrubbing, camera evaluation and rendering remain application-owned.
Scene catalog rows expose distinguishing directory provenance with font-aware row
height and matching hit testing; paths, ordering, selection and save identity stay
unchanged. Existing resolved-path alias deduplication is preserved.

Fresh Clang application/native builds, six focused gates, aggregate regression and
three validation-enabled native acceptance modes pass, including preview interrupted
Close/step/document/host parity and surrounding editor controls/fields/save behavior.
See [preview and catalog contract](ui_preview_catalog.md). Operator and other-platform
acceptance remain separate. Versions stay app 0.18.0 and worker 0.11.0.

## October 14 — combined optical, atmosphere, MCP and shared UI checkpoint

The operator approved one coherent source checkpoint containing the retained
optical repairs, physical atmosphere transport, document and 80-tool MCP work,
and the shared UI rollout. The nine-prefix shared import at pin `1bf262d` is
checkpointed separately from application integration. Fresh Clang application,
headless and native builds, 11 focused gates including atmosphere sanitizers,
aggregate regression, 18 validation-enabled native groups, managed STL import,
MCP catalog reload and strict smoke-request checks pass. Optical snapshot isolation,
exact legacy pixels, UI/MCP history, File Save and fresh reopen retain their contracts.

The verified checkpoint is adopted into local canonical `main`; persistent Main
Edit stays available as the clean development lane. App VERSION 0.18.0 and worker
VERSION 0.11.0 remain unchanged. Committed-source development packaging is a distinct
verification gate; no public release or worker deployment is implied.

The main menu/settings, editor controls and fields, specialized panels and runtime
progress/timer HUD use the shared integration. Embedded timeline preview transport
buttons and diagnostic readouts still use local painting helpers; a small shared
presentation/control pass remains there. Canvas tools, scientific geometry and
simulation ownership remain intentional application responsibilities. Operator and
other-platform acceptance remain separate from local macOS qualification.

## October 14 — shared UI local package verification

The shared menu/settings, editor fields and specialized controls, and runtime HUD
rollout passes a fresh macOS arm64 Main Edit package build and self-test. Normal
packaged startup, numeric draft/commit, search, inspector cancellation, material
controls, File Save and fresh-process reopen were reviewed using isolated data.
A bounded two-frame native render exercised progress/timer HUD presentation and
returned to the menu. Rectangular controls and application-specific canvas tools
remain intentional. This is local development acceptance; canonical source
adoption, operator acceptance and other-platform qualification remain separate.
VERSION and WORKER_VERSION are unchanged. See [rollout contract](ui_fields_panels_runtime_hud.md).

## October 13 — shared fields, specialized panels and runtime HUD qualified

Retained Main Edit integrates shared draft editing/presentation for search and
numeric/inspector, atmosphere, material/mapping/resources, graph search, motion,
timeline and render-option owners. Menu numeric editing adopts the shared model.
Specialized actions register explicit keys and clipped bounds with native Vulkan
painting and rectangular geometry. Parsers, validation/ranges, commit/cancel,
document/history/save, canvas gestures and the80-tool MCP implementation remain.
Progress/timer HUD text uses shared presentation; narrow progress views stack details.
ETA, counters, computation/export and hidden-window polling remain authoritative.
Fresh Clang, five focused contracts, aggregate regression, nine native UI/domain
acceptance groups and22 actual2D/3D render-window stages pass. Validation is enabled
with zero warnings/errors. Source tests now clear key-repeat when reusing SDL event
unions, preserving every assertion. All3281 non-slice source paths,71 originals and
the sealed running renderer remain unchanged at application. Uncommitted Main Edit;
canonical/VERSION/Desktop/worker/release unchanged. Next: isolated package visual
review and installed/user/platform acceptance, then authorized source adoption.
[Shared field/panel/HUD contract](ui_fields_panels_runtime_hud.md).

## October 13 — editor shared controls and text qualified

Persistent Main Edit now integrates shared interaction for editor chrome, popup
menus, dirty-close choices and rename actions, plus shared editor typography and
rename/scene-path draft presentation. Existing rectangular geometry, document/save,
canvas and MCP owners remain. F6 enters chrome traversal; ordinary Tab retains
workspace switching. Native UTF-8/IME/overflow, gesture cancellation, rename
undo/redo, canvas navigation, failed path drafts, themes and compact sizing pass.
Native create/open/Save As, fresh reopen, dependency preservation, exact current
80-tool MCP catalog and direct-light/Disney results pass. Fresh Clang, five focused
contracts and aggregate regression pass; validation is enabled with zero diagnostics.
All3301 other baseline source paths were unchanged at apply;71 original scene/result
files and the sealed active renderer remain unchanged. Uncommitted Main Edit;
canonical, installed app, versions, worker and release are unchanged.
Next: remaining search/numeric/specialized panel owners and direct fixed text,
then runtime HUD containment and isolated package/installed review before adoption.
[Editor UI contract](ui_editor_shared_controls_text.md).

## October 13 — Main Edit shared menu/settings controls

Menu/settings buttons and tabs now use shared capture, focus, keyboard activation
and state styling with native Vulkan painting. Existing saving and draft owners
are retained; native save failure/retry and persisted keyboard Save readback pass.
Fresh Clang, seven focused targets, aggregate regression and isolated native menu
checks pass with zero validation diagnostics. The optical render and its sealed
package remain unchanged. This is uncommitted source in retained Main Edit.
See [control ownership, behavior and remaining scope](ui_menu_shared_controls.md).

## October 13 — Main Edit shared UI window foundation

The retained Main Edit source imports nine scoped UI/render dependencies at pin
`1bf262d`, adds shared render-window lifecycle/input observation, separates async
render completion from presentation, and repairs fullscreen CPU buffer sizing.
Fresh Clang, nine focused targets, aggregate regression and isolated native 2D/3D
window/export checks pass. This is an uncommitted Main Edit checkpoint; canonical,
released/installed packages and the running optical render retain their identities.
See [window foundation contracts and remaining scope](ui_window_foundation.md).

## October 13 — explicit glass receiver and null-interface repair

Transmitted opaque receivers in Disney V2 now use the arriving ray's view direction and the resolved material payload. Legacy receiver shading retains its previous estimator. Smooth, fully transmitting explicit IOR 1 glass with white interface tint and absorption is treated as a neutral boundary on Disney V2 camera and reflected/emitter queries when no volume is active. The trace keeps the original ray and differentials, preserving the receiver's filtering and stochastic inputs. Legacy glass, non-unit IOR, frost, partial transmission, tint, absorption, emission and authored normal response remain geometric hits.

The fixed-seed no-sphere/index-matched comparison is exact at 96x96, including a second seed with 16 temporal passes. This bounded result does not certify all glass, caustic or nested-medium transport. Saved comparison matrices retain their original renderer receipts and images; repaired proof is separate. Program and worker versions remain unchanged; Main Edit is uncommitted and canonical adoption/public release remain separate boundaries.

## October 11 — prepared optical snapshots and Disney V2 slice 2

The existing Main Edit now captures complete volume material/scattering tuning by
value in each prepared frame. Direct Light and Disney V2 queries read that
snapshot, including cell layout and sky budget. Static saved physical atmospheres
can use responsive asynchronous rendering; animated caches retain synchronous
selection. Disney V2 integrates existing extinction and single scattering along
camera, reflection, diffuse continuation, transmission and environment paths.
Physical profiles require caustics off and refuse unsupported integrators.
Omitted metadata and explicit legacy profiles preserve existing appearance.

The uncommitted source checkpoint remains on base `2a7a29f`; app `0.18.0` and
worker `0.11.0` are unchanged. Nine C groups, isolated native snapshot/global-edit
and concurrent-frame checks, exact legacy lookup pixels for both integrators,
analytic reflection/transmission path checks, final native UI/MCP/history and
save/fresh-reopen parity, typed request validation, headless
preflight and two-frame export pass. Saved/inspection physical-policy parity and
coefficient effects pass for both integrators. Direct Light BMP bytes exactly
match slice 1. Portable inputs are sealed and reverified after relocation/render.
See [physical smoke settings](physical_smoke_volume.md) for the supported contract.

Stop at this verified local source checkpoint. Canonical adoption, committing,
installed-app refresh, packages, workers and publication remain separate lanes.
Combined caustics, multiple scattering, measured calibration and production visual
acceptance remain open. This entry supersedes slice 1's synchronous/Direct-only
qualification boundary; the historical slice 1 evidence below remains retained.

## October 10 — saved physical atmosphere slice 1

Main Edit adds optional retained physical-smoke coefficients and sampling policy,
with Environment controls and the same MCP atmosphere commands, revision checks,
Undo/Redo and File Save. Missing optical metadata preserves legacy behavior;
explicit legacy selection keeps dormant coefficients. Field replacement preserves
placement and optics. See [saved physical settings](physical_smoke_volume.md).

Contained app/headless/native builds, codec plus ASan/UBSan, nine relevant C groups,
strict smoke-request validation, preflight and two-frame export passed. Isolated
native UI/real MCP/fresh reopen acceptance proves shared state and active-edit,
stale and typed refusals. Native Direct Light pixels match an independent prepared
frame exactly; headless saved settings match the existing inspection kernel and
legacy profiles match absent metadata exactly. Rendered coefficient effects,
unsupported/conflicting requests and sealed portable relocation are covered.

This is a verified **uncommitted Main Edit source checkpoint** on base `2a7a29f`.
VERSION remains 0.18.0; current source WORKER_VERSION remains 0.11.0. Canonical,
installed desktop and worker packages are separate. Physical saved atmospheres
use synchronous selection and require Direct Light with caustics off. Immutable
prepared optical snapshots, Disney V2 transport and visual/calibration acceptance
remain future work. A minor public release is recommended; approval is required
before any version bump or package/release action.

## October 9 — verified Main Edit reconciliation

The local source checkpoint preserves and commits physical-smoke Direct Light
optics, Disney V2 material-guided denoise, content-addressed mesh caching and
portable snapshot storage, plus bounded photon transport/diagnostic repairs.
Mesh-loader fixtures and retained-scene staging no longer place a 54 MiB asset
set on the platform stack. The standalone atmosphere-optics math remains a
numerical reference; no renderer or editor consumes that module yet.

Fresh contained app/headless/test builds, 23 affected C groups, 12 surrounding
regression groups, mesh-pack contracts, atmosphere math with ASan/UBSan, 10
workflow and three storage tests, strict smoke-request gates, photon preparation
with 15 negative cases, and ordinary native preflight/two-frame export pass.
The full unrelated suite and new GUI/Linux qualification were not run for this
source reconciliation. The Aquarium lane's ongoing four-sample visual comparison
remains separate from source acceptance.

VERSION remains 0.18.0 and Main Edit WORKER_VERSION remains 0.9.0. Released worker
0.10.2 is a separately qualified package; its denoise source matches this lane,
but that does not qualify the newer smoke/photon/storage changes remotely.
Canonical source and installed app are unchanged. A minor public release is
recommended for the accumulated features; approval is required before a bump.

Next renderer focus: connect the headless physical-optics contract to saved,
editable atmosphere settings and qualify Disney V2 transport; preserve legacy
scene appearance; verify sky/direct-light step invariance and visual presets;
then prove native simulation-cache playback/export. Physical smoke currently
requires Direct Light and caustics off. Multiple scattering, calibrated soot and
combined smoke/photon transport remain separate work.

## October 6, 2026 — content-addressed native mesh cache and snapshot storage

Main Edit now reuses native mesh packs by original-file SHA-256 plus schema/ABI
across relocated scene/job assets. Snapshot dependencies use independent APFS
clones. Native pack/loader tests and relocated native render parity pass; the
actual UV producer removes successful new intermediates while preserving exact
geometry and pre-existing evidence. See [storage contract](scene_asset_storage.md).
Existing scenes and old cache files remain untouched. Canonical source, public
version and worker distribution are separate from this local implementation.

# October 5, 2026 — bounded Fire render qualification

Main Edit completes exact per-ray incident-source preparation and an optional
visual-emission plane role, with a matching opt-in GrowthSim omnidirectional
point-source adapter. Frozen all-source BMPs and work totals match exactly;
two-repeat means improve 9.68% and 5.39%. Four-view receivers, a real-wall control,
smoke attachment, persistence and targeted native/units/headless checks pass.
See [qualification and limits](fire_render_qualification.md). This is local
source/CLI evidence; installed editor acceptance, calibrated fire physics and
larger flame/texture/performance work remain open. VERSION and packages are
unchanged, and existing scene-workflow edits are preserved.

# October 4, 2026 — Aurora completion and archive lifecycle

Main Edit adds `scene_workflow_delivery.py`: terminal completion verification,
all-frame hashes, complete MP4 decode, preserved preflight alias reconciliation,
and compact/full archive creation plus safe checksum-verified restore. Completed
render evidence is independent of creative approval and later draft revisions.
Aurora's real frozen render input is retained separately from baseline-r1.
Six delivery regressions, seven workflow tests and 21 prior project tests pass.
The real 200-frame1080p/24FPS movie decodes; all frame hashes are retained.
Archive restoration validates all82 retained files and renders frame100 from the
restored portable scene. The Linux PC media-renders archive is independently
checksum-verified against its intake; the project records
archived_verified_sources_retained. All200 original source frames remain. No source frame deletion or desktop refresh applies.
See docs/scene_workflow.md for supported CLI commands and remaining UI/PC-submit
boundaries. Canonical release0.18.0 remains separate from Main Edit's development
checkpoint; no VERSION, worker deployment or release mutation occurs here.

# October 3, 2026 — local scene workflow foundation

Main Edit adds the scene-only CLI lifecycle in `tools/scene_workflow.py` and
contained snapshot helper `tools/scene_workflow_bundle.py`. Editable projects,
immutable revisions, sampled/consecutive preview receipts, explicit approval
for final rendering and diagnostic/final export are available. The Physics Trio
project contract and scene-iteration latest-good policy remain separate.
Missing/external dependencies and changed hashes fail closed. No desktop UI,
MCP registration, remote submit, archive deletion or installed-app refresh is
part of this CLI addition. See [Scene workflow](scene_workflow.md).

Python compile and seven workflow regressions pass. Existing scene-project
contract/export/receipt regressions pass (21 tests). Native fixture lifecycle
and relocated fixture render pass; the Aurora baseline also renders from an
isolated package with unchanged scene/assets. Sampled frames 0/50/100/149/199
and consecutive 0/1/2 complete. These are engineering proofs; Aurora remains
a draft pending requested visual refinement.

# optiC Current Truth

## October 4 — retained atmosphere Main Edit workflow

The reconciled 0.18.0/worker 0.9.0 Main Edit adds static preset/import controls,
live agent MCP commands sharing UI history/File Save, deterministic playhead-bound
existing volume/water caches, and contained portable export. Environment defaults to the
normal geometric viewport with selectable atmosphere bounds, a density guide,
centre-based move/rotate/scale handles, physical size fields and the shared
timeline. First attachments fit visible geometry; replacements preserve placement
and appearance. Native scene-camera preview remains an optional manual diagnostic. Native UI/MCP,
Undo/Redo, File Save/fresh reopen, actual cache IDs/digests, placement, and exact
relocated render output pass. Ordinary bootstrap/lens-transport volume caches
support placement; photon-volume caches explicitly require identity placement.
See [atmosphere attachments](atmosphere_attachment.md) for usage and limits.

This is a local development workflow, not a new release. No PhysicsSim source,
CFD or solver work is included. One retained attachment is supported; water-only
editing, water placement, interpolated simulation frames and additional attachments
remain future extensions. Human complex-scene/performance acceptance and the full
unrelated renderer/material/worker suite remain separate. Installed package identity
is recorded independently in private work status.


## September 30 — stable orientation and shared playhead acceptance

Five bounded slices now provide deterministic transported route frames, the same
evaluated object pose across all five editor workspaces, editable start-up/end-roll
handles with undo and persistence, and explicit camera route/stable-focus modes
with full forward/up propagation into preview and final rendering. See
[movement paths](motion_paths.md) for controls, compatibility and limits.

Clang full rebuild, numerical/ASan/UBSan, native handle/undo/File Save/reopen,
combined three-object/camera/light seeking across five workspaces, camera projector
parity and headless target/roll image checks pass. Existing targeted timeline,
preview and picking regressions pass. The unrelated full renderer/material/worker
suite was not rerun. Human aircraft-scene acceptance remains separate. Automatic
banking, intermediate roll markers and closed-loop seam correction are deferred.
VERSION and WORKER_VERSION remain unchanged; no canonical adoption or release.

## M5.4–M5.6 source and behavior acceptance

M5 now has explicit retained planning for object, camera and light route followers.
Curved/corner limits, waypoint holds/fixed arrivals, Apply/Restore, dependency
revalidation, persistence, arbitrary seeking and combined rendering are integrated.
See [planned route timing](motion_plans.md) for use and boundaries.

Clang build, numerical/sanitizer gates, native prepare/reopen and unit/clock/cache
audit pass. Seven native/headless poses match exact independent baked renders;
six frozen legacy images remain unchanged. M2 restoration and M4 combined/trail
checks, timeline contracts and headless preflight/image export are retained gates.
The final Main Edit refresh/installed identity is recorded in private work status.
VERSION 0.17.0 and WORKER_VERSION 0.8.0 are unchanged; no canonical adoption or
publication is implied. Earlier dated checkpoints below are historical.


## M5.4 detached curved-route checkpoint

The curved-route adapter now verifies length/curvature bounds, explicit corner
stops, singular endpoint rest bounds, and conservative total acceleration limits.
XYZ sampling and numerical/sanitizer tests pass; see
[curved-route planning](motion_route_planning.md). M5.5 retained UI/persistence
integration and M5.6 final live acceptance remain active work. Installed Main
Edit remains M4 f2491a1 until that integration is verified.


## September 29 M5.3 detached scheduling checkpoint

Arrival/hold/departure scheduling now supports fixed-time anchors, preserved
waypoint speeds, zero-speed reversals, feasible slack distribution and explicit
conflict readback. Fixed-time profiles and deterministic seeking pass numerical
and sanitizer checks. See [scheduling contract](motion_timing_schedule.md).
This remains detached: existing saved scenes, runtime evaluation and installed
M4 app are unchanged. M5.4 curved/corner route bounds are the next separate slice;
M5 is not complete.


## M5 detached timing foundation (M5.1–M5.2)

The UI-free straight-route timing API is implemented with explicit speed,
acceleration, braking and endpoint-speed limits, signed traversal, deterministic
sampling and atomic refusal. It is not connected to scene evaluation or editing;
M1–M4 saved behavior and the installed M4 workflow remain unchanged. See the
[timing planner contract](motion_timing_planner.md). Arrival/hold/departure
scheduling, curved-route bounds and UI/persistence integration remain later M5
slices. This checkpoint does not complete M5.


## Camera/light path authoring usability increment

Render now groups Camera/Light and Path shape/Timing explicitly, presents compact
Move/Add/Delete path tools, and shows selected-point/tool guidance. Switching the
subject or task resets stale Add/Delete tools. Disabled controls reject input.
Shape mode hides unrelated object-animation controls. Existing path data and
sampling are unchanged. D-M2 reusable object paths are implemented; see
[Reusable object paths](motion_paths.md).
Clang build, timeline contracts and isolated native camera/light authoring,
undo/redo and save/reopen pass. Point add/delete and handle gesture/cancel tests, fresh-process reopen and
changed-path native/headless parity now pass. Deleting a point preserves surviving
rotation, depth and segment-handle alignment, including full-capacity paths.
D-M1/D-M2 automated acceptance is complete. The M2 restoration repair retains
prior enabled XYZ track identities across attachment, rebind and persistence;
detach leaves historical disabled keys off. Older bindings explicitly detach to
static because their prior source was not recorded. Point/path selection cancels
unfinished field edits. The user authorized continuing into M3 after clean source reconciliation. Its
first camera attachment slice is implemented: independent route translation,
retained legacy orientation/FOV, undo/detach and fresh reopening pass. The next
light attachment slice supports the existing animated light with independent
route timing and intensity, exact source restoration and native/headless parity.
Explicit cubic/quadratic legacy conversion and combined mesh/camera/light
follower verification now pass, including opt-in scene-focus composition,
independent timing, source restoration and exact baked-reference images.
Conversion refuses unsupported fits atomically under its documented sampled
tolerance/capacity limits. M3 implementation and automated acceptance are
complete. M4 adds explicit spatial handle modes, retained automatic temporal
policies, progress/speed feedback and editable derived XYZ trails. Combined
native/headless, persistence and compatibility acceptance passes; M5 is later. Human usability acceptance remains separate. See [Reusable movement paths](motion_paths.md).


## Final-render object timeline parity

The mesh acceleration path now retains the sampled position, rotation, scale and
pivot with each built mesh primitive. BLAS traversal uses that per-frame transform
instead of the original authored asset placement; prepared scene copies preserve
it. This fixes incorrect or missing animated meshes despite correct timeline
readbacks, while retaining acceleration. Image-level acceptance compares timeline
frames with explicitly positioned references, includes a frozen-object negative
control, and exercises consecutive frames in one process. The rendered fixture
passes at frames 0/20/60/80 and consecutive 20–22.

Save the scene and animation before rendering. Render start/count choose the
authored frame interval; export length does not stretch keys. Video export still
uses its configured FPS, which should match timeline FPS for matching duration.

## Animated viewport and direct key creation

Render Solid/Material caching now follows evaluated object transforms, fixing a
stationary viewport despite changing position readouts. Existing interactive
resolution reduction remains active; identical poses reuse cached surfaces.
Keys view supports right-click creation at the pointed frame without moving the
playhead, left-click selection, unchanged Shift-click multiselection, and hover
outlines/frame-value feedback. Right-click on an existing diamond only selects it.
Native acceptance checks rendered surface pixels independently of UI overlays.

## Object position key insertion repair

The XYZ inspector now inserts keys in time order instead of using an append-only
operation. Adding frame 80 before an existing frame 81 no longer produces a false
capacity error. Existing-frame updates and atomic XYZ commits are retained; real
capacity errors identify the full channel. Draft/apply/save labels are explicit,
and enabled Render/timeline buttons respond to hover and press, including selected
buttons. Native UI regression covers 81 -> 80 -> 40 -> update 80, interpolation,
undo/redo, save and fresh-process reopen, plus a truly full Z channel with no
partial XYZ mutation. Camera/light selection and targeted timeline contracts pass.

## Scene entry routing repair

The earlier D1 Render-only visibility repair did not fix normal Scene Editor
entry. Saved legacy path mode could display a Scene header with light controls
and suppress all mesh drawing. Entry now establishes Scene/Select and frames the
scene; mesh drawing no longer depends on the active authoring mode. Known bounds
remain visible when preview geometry is unavailable. Tab, View light shortcuts,
reset and Preview return use the current workspace routing. The menu no longer
exposes the obsolete editor-mode selector. Native entry/re-entry, object
move/hold/resume and fresh-process reopen, camera/light key-selection, foundation,
navigation, timeline and menu contracts pass. Normal packaged menu-to-editor entry
has also been visually checked against the retained user scene without editing it.
The full renderer stable suite was not rerun for this bounded UI repair. See the
[entry behavior and regression coverage](../src/editor/README.md#scene-entry-and-workspace-routing).


## September 27 object-authoring workflow repair

The D1 follow-up fixes Render mesh visibility after selecting a light channel,
synchronizes object track selection with the scene selection, and adds a grouped
XYZ draft/apply inspector plus an explicit scene/animation save action. Animate
object initializes a missing timeline; initial keys and evaluated object framing
are exposed. This repairs the earlier fixture-only usability checkpoint.
Native move/hold/resume, fresh-process reopen and camera/light selection gates
pass. The packaged UI has been exercised through Mesh 4 creation, XYZ keys,
light/object switching and scene save on a copy. The second packaged UI reopen
could not be completed because computer-use app targeting/relaunch stalled;
that proof remains separate from the passing native fresh-process reopen.

## September 27 timeline authoring and initial object position

Camera/light timeline checkpoint `c601453` was adopted into canonical main after
operator feedback confirmed usable playback and scrubbing. Main Edit continues
with D1 position animation for existing objects: retained XYZ channels, independent
key selection, move/hold/resume and matching evaluated geometry. See the
[source authoring guide](../src/editor/README.md#animate-an-existing-objects-position)
and [animation contract](../src/animation/README.md#d1-retained-object-position-authoring)
for scope, ownership and verification. This is development source; it does not
change released version identity or implement rotation, scale, emitters or clips.

## September 26 Scene authoring baseline

The retained Scene document now supports the first practical STL authoring path:
Add-owned native file selection or drop, explicit source units, managed compile,
one-command candidate adoption, selected scene-relative placement, transform,
Undo/Redo, Save/reopen and rendering from the saved scene. New imports preserve
the source STL and record the runtime recentering recipe. Large mesh preview
bounds support Frame Selected. The Inspector has two-press Delete with Cancel
and one-step Undo. The copied skull-scene native test verifies import, selection,
framing, move, Undo/Redo, delete confirmation, Save and reopen. The isolated
Main Edit package passes its bundled-helper import and code-signature tests;
the Desktop Main Edit app was refreshed for operator review. The operator
reported that the new placement is substantially better. This is a stable
baseline, not proof of the entire U2.4 contract: library placement, complete
installed file-picker walkthrough and UI/semantic-command parity remain open.
Foundation B named versions and cross-program document authority have not
started. See [Editor workspace](editor_workspace.md) for the visible workflow.

## September 24 ignored proof-history archival

The 30.806 GB logical `build/editor_ui_recovery/` history was moved off the
laptop after a checksum-verified copy into Linux PC cold-archive batch
`ray-main-edit-editor-ui-recovery-20260924a` (`generated-runs`). The retained
archive payload SHA-256 is
`48ca9fcf71c04816e63a5beb998c96b78e7584ee88c9c49f44dc439fa82d363c`.
Historical references to that build path now identify paths inside the archive;
they are not claims of laptop-local retention.

The remaining ignored Main Edit `build/` products were archived separately as
`ray-main-edit-remaining-build-products-20260924a` in `generated-runs` and then
removed locally after checksum readback. Its restore archive SHA-256 is
`2767b786a3c5750a021994a7cca4f6b6e4c21f42b8cc6f6d0de477b578813384`.

## September 24 canonical build-evidence archival

Completed surface-material adoption outputs formerly under
`build/surface_material_t{0,2,3,4}_adoption/` and
`build/surface_material_t4_cleanup_adoption/` are retained in Linux PC cold
archive batch `ray-canonical-surface-material-adoption-evidence-20260924a`
under `generated-runs`. Historical `build/...` paths below identify paths
inside those restore archives rather than current laptop-local files.

The old `build/release/` and `build/release-authenticated/` trees are retained
separately in cold-archive batch
`ray-canonical-historical-release-builds-20260924a` under `release-artifacts`.
This was storage archival only; it did not publish, promote, or change the
current release.

## September 22 T4 adopted and cleanup implemented

Main Edit adopted T4 `51cfb1f` and cleanup `1f49771`. Bounded ideal reflection and
refraction retain texture footprints; measured preview optimization preserves
exact pixels and geometry. Cleanup shares protected geometry between preview
qualities, repairs the nested-transmission test oracle, and synchronizes parallel
diagnostic records. The original five-case performance matrix passes after the
memory fix; the fresh Main Edit 1M repeat also passes (RSS +2.09%, allowance +5%).
The full emission unit group and focused parallel ledger checks pass.

See the [T4 contract](surface_material_t4_contract.md#t4-cleanup-and-stop-before-t5)
for evidence, adoption verification and historical failures. The 14 separate
adaptive-scatter assertions are now resolved by a test-only convergence-fixture
correction; the complete affected suite passes. This is not a full-unit-suite
green claim. T5 is paused. The 64-instance limit,
conservative unsupported secondary footprints, installed-build refresh and
hands-on acceptance remain separate.

## September 22 T3 composition adopted

T3 is implemented and adopted in Main Edit: image/procedural composition, typed
image inputs, RMS roughness mixing, per-channel primitive face overrides, and
one final normal-or-height response. The inspector exposes graph/resources and
supported chart/region controls. See the [T3 contract](surface_material_t3_contract.md)
for boundaries and fresh Main Edit evidence. Canonical and vendored shared core
are 0.8.0. Implementation is `fab3972`; `808b2b6` corrects the variance reference
check for a one-code-value float32/double quantization difference. T0–T3 source
adoption is complete. T4 secondary texture detail and measured preview costs are
now also adopted; see the current entry above. Installed release and human
hands-on acceptance remain separate.

## September 22 T2 resources and preparation

T2 adds shared immutable image/program preparation, project-relative pinned PNGs,
Sources resource cards with relink and repair, portable bundles, and reviewed
generated-UV candidates with undoable adoption. A 100-object fixture shares one
image decode and one program bake; warm loads, transforms and preview frames
produce no new decodes. See the [T2 contract](surface_material_t2_contract.md) for
budgets, measured timings, portability scope and native evidence. Main Edit adopted T1/T2 through `3819af1` by clean fast-forward and
passes fresh authoring, resources, portable candidate, recovery and editor/headless
checks under `build/surface_material_t2_adoption/`. T0–T2 source adoption is
complete; installed release and human hands-on acceptance are separate.

## September 22 T1 material authoring

T1 adds the common Assignment header and stable inspector sections, transactional
New/Assign/Duplicate/Replace, all seven existing graph node kinds, named connections
and output wiring. It preserves source/provenance through undo and save/reopen,
including historical source-ID collision protection after reopening. Numeric drafts
retain rejected values; source and mapping reset independently; Material preview
mode survives edits. Constrained panes scroll and hidden controls are inert.
See the [T1 contract](surface_material_t1_contract.md) for exact scope, native
acceptance and supported geometry/resource boundaries. T2 now adds resource ownership,
file assignment/relinking and preparation efficiency; mixed composition remains T3. The original source checkpoint is `d7f948e`;
Main Edit adoption and fresh verification are complete through `3819af1`. These are source changes, not a packaged release or
hands-on acceptance.

## September 21 T0 hardening checkpoint

T0 corrects shared noise lattice wrapping, stages all material tables before
publication, defines early last-good versus late empty runtime recovery, and
preserves retained documents through failed restore. Graph diagnostics identify
object/node/property and stable reason; incompatible graph mapping controls are
gated. See the [T0 contract](surface_material_t0_contract.md) for compatibility,
failure policy and independent/native verification. Shared authored texture is
0.7.1. Main Edit adopted the hardened history by clean fast-forward and passes
fresh retained M3–M6 workflows and T0 recovery checks. T1 follows this checkpoint; T2–T5 remain planned,
and hands-on acceptance remains separate from scripted native proof.

## September 21 post-M6 independent audit (historical findings)

Three independent architecture, authoring and runtime audits found additional
work before Main Edit adoption. A compiled-library probe reproduces a noise-period
seam/negative-coordinate defect. Material preparation has a non-transactional
failure hazard identified in control flow; visible mixed-state corruption has not
been reproduced. Authoring gaps include the fragmented inspector, graph-incompatible
mapping controls and missing image-resource/create-material workflows.

The [post-M6 plan](surface_material_post_m6_plan.md) prioritizes correctness/failure
handling, common authoring, resource preparation, composition and measured rendering
quality/performance. Its slices are proposed and not implemented by this audit.
Earlier milestone receipts remain valid for their stated tests and scope; they do
not establish that the new findings are resolved.

## September 21 surface-material M6 source checkpoint

The isolated lane completes the bounded M0–M6 implementation. M6 adds typed
procedural graphs, object-rest/world 3D noise and independently filtered triplanar
checker sources, retained inspector parameter/connection commands, deterministic
planar/box UV tools, and agent/Sculpts producer adoption. Executable capability
reporting and preflight reject unsupported combinations. See the
[M6 contract](surface_material_m6_contract.md) for node types, filtering policy,
source compatibility, producer commands and validation.

Four native rest/world cases retain source/provenance through real inspector
edits, undo/redo, duplication, save and fresh-process reopen. Forty-eight samples
per case match ray/preview color within 2.1e-14; flattened/TLAS renders match.
Shared unit/sanitizer checks, 13 negative preflights, generated-UV compilation and
deterministic Sculpts-to-optiC rendering pass. This is source/test evidence;
hands-on and installed-build acceptance remain separate.

The new shared API is core_authored_texture 0.7.0. App 0.16.0 and worker 0.7.1
are unchanged. M6 graphs are exclusive procedural sources, not a universal
shader language or an extension of M5's image-sampling combinations. Broader
image/graph/region composition, general unwrap/atlas tools, transported secondary
differentials and faster attributed preview remain follow-up work. Main Edit
integration is the next adoption gate. Earlier sections are historical.

## September 21 surface-material M5 source checkpoint

The isolated lane completes M0–M5. Explicit `optic.surface_sampling_v1` materials
share prepared mip filtering, declared linear/sRGB/data encodings, RMS roughness,
chart-aligned normal maps and meter-scaled height response between viewport and
ray shading. Primary rays and viewport pixels supply footprints. Required UV
meshes now use the full editor loader, fixing the large-asset preview skip.
See the [M5 contract](surface_material_m5_contract.md) for the exact capability,
resource limits, failure policies and tests.

Eleven UV/material cases, three planar/curved cases, 12 negative preflights,
shared sanitizer tests, M0–M4 regressions and eight frozen legacy fixtures pass.
Material-value parity is within 2.3e-16 in the UV fixtures. Full-quality Material
orbit measures 38–58 ms for the small UV cases, 102 ms for the 8,192-triangle
exact-LOD mesh, and 91–193 ms for the plane/sphere/cylinder fixtures on the tested
Apple Silicon host. Sampling state does not rebuild during orbit. These are
bounded fixture measurements, not a general real-time guarantee.

This first capability supports one object chart with a brick/solid stack and
optional pinned image channels. Broader M3 graph/region/manifest combinations
remain on their existing paths. Grazing footprints use conservative isotropic
mips; secondary offset rays currently use chart averages. General anisotropic
BRDFs, secondary differential transport and attribute-aware mesh reduction remain
follow-up work. M6 is next for typed graph/source/producer tools. Main Edit
adoption, installed builds and publication remain separate. Application 0.16.0
and worker 0.7.1 are unchanged; authored texture shared source advances to 0.6.0.
Earlier dated sections describe their historical checkpoint state.

## September 21 surface-material M4 source checkpoint

The isolated surface-material lane completes M0–M4. Explicit named per-corner UVs
and tangent frames now survive triangle OBJ compilation, runtime/packed storage,
asset/acceleration caches, transformed ray hits and material preview. UV assets
and supported mapped geometry-field programs use exact source-triangle LOD to
preserve attributes in both preview modes. This supersedes the M3 mapped
solid-graph preview restriction below. See the [M4 contract](surface_material_m4_contract.md)
for schema, import limits, editing, tests and the full-detail cost tradeoff.

M5 filtering, color spaces, basis-correct normal/bump and measured performance are
next. Main Edit adoption, installed builds and publication remain separate.
VERSION 0.16.0 and WORKER_VERSION 0.7.1 are unchanged; shared source dependencies
advance to mesh asset 0.7.0, mesh compile 0.8.0, mesh preview 0.6.0 and authored
texture 0.5.0. Earlier dated sections describe their checkpoint state.

## September 21 surface-material M3 source checkpoint

The isolated surface-material lane now completes M0–M3: common planar/axial
mapping, retained source edits, named mapping references, reversible primitive
face regions and normal-save graph/provenance preservation. M3 native round trips
and six-face renderer parity pass, with M1/M2 and frozen legacy regressions.
See the [M3 contract](surface_material_m3_contract.md) for supported document
adapters and evidence commands. Solid-graph mapping remains renderer-only with
an explicit unavailable preview; arbitrary mesh regions and authored UV assets
are not included. Main Edit adoption, installed builds and publication remain
separate. Desktop/worker versions and shared core 0.4.0 are unchanged.

## September 20 UI source closeout

The current source includes the compact document bar and pane headers, shared
viewport display selector, geometry-based Scene/Material picking, compact object
list, themed panel hierarchy, material disclosure inspector, and undoable object
rename. Material display adds a cached procedural/studio approximation; it is
not final-render mapping parity. The eight-case diagnostic exposes physical
coordinate/seed differences and missing viewport face overrides. See
[Editor workspace](editor_workspace.md), [parity evidence](material_viewport_parity.md)
and [next surface-mapping lane](surface_material_mapping_plan.md).

The operator authorized committing this work and fast-forwarding main without a
version update. VERSION remains 0.16.0; WORKER_VERSION remains 0.7.1. This is source
closeout, not a package release or a claim that all E2–E7 functionality is done.
Earlier dated checkpoint/adoption statements below are historical.


## Document bar and pane header reorganization

Main Edit replaces three global toolbar rows with File/Edit/View and document
identity above a pane-local workspace selector. Scene transform tools and
Material In scene/Object controls live in the center header; Add lives with the
Scene list. Pane separators are visible and feedback moves to the bottom.
See [Editor workspace](editor_workspace.md) for commands, limits and source
verification under `build/editor_ui_recovery/menu-reorg-final/`. No package refresh
or canonical adoption is included in this source pass.

## U2.3 selection, Scene list and Inspector checkpoint

The Scene tab now lists retained document objects, including hidden objects,
with readable fallback names, type labels and separate View/Lock controls.
Assets remains the secondary tab. Search accepts names, stable IDs and types;
indices are no longer user-facing identities. Rows retain clipped hitboxes and
visible-row rendering with the existing kit_ui scrolling helpers. New row and
sticky-identity text storage remains valid throughout the render frame.

A sticky Inspector header shows the name, readable type and hidden/locked state.
Details exposes the stable ID and the single-selection limit. Transform,
Material, Geometry / Surface and Visibility sections appear where applicable;
there are no inert Rendering/Advanced property groups. Hidden geometry must be
shown before geometry/transform inspection; its identity, flags and stable-ID
rename remain available through document readback/commands. Multi-selection,
multi-edit, temporary isolation and new Rendering properties are not implemented.

Selection in a retained runtime document is stored by object_id. Runtime indices
are resolved adapters; legacy non-document scenes retain their existing tracker.
Outliner and viewport selection converge on that identity, which survives
filtering, document rehydration and workspace changes. Hiding an object retains
selection with runtime_index=-1; deleting it clears selection on readback.
Document close resets selection. Material focus cannot fall back to another
runtime slot while a hidden object is selected.

Existing flags.visible and flags.locked are persisted without a schema migration.
Absent flags default to visible/unlocked. A changed flag is one retained command;
identical values are no-ops. Unknown fields, including unknown flags, survive.
Visibility excludes objects consistently from primitive, mesh and curve imports,
so it affects viewport picking and final rendering, not opacity alone. Hidden
objects remain in the Scene list and can be shown again. This corrects the older
primitive bridge behavior that merely reduced opacity.

Locked objects remain selectable and inspectable. Retained transform, rename,
material assignment, duplicate/remove and shading mutations reject them; the
object/material editing facades and selected-object motion controls also enforce
locks. Visibility requires unlocking first; unlock, Undo and Redo remain allowed.
Locks are editor protections, not file permissions or protection against another
program rewriting the scene. Unrelated Add/import remains available.

`scene_editor_document_objects.c` owns document object readback and flag/name
commands through the existing private transaction seam. The focused
`scene_editor_object_commands.c` exposes revision-checked select/rename/visibility/
lock execution and semantic selection/revision/dirty/history readback. No public
CLI/MCP transport or second history system is added. Shared kit_ui/font/render
contracts are reused; no shared API, adoption minimum or VERSION changes.

Evidence is retained under ignored `build/editor_ui_recovery/u23-closeout/`.
Acceptance includes actual row selection/lock clicks, stable-ID selection parity,
rename, lock rejection, primitive-hide index remapping, hidden selection across
Material/Scene, no-op/stale commands, Undo, flag Save/fresh reopen, existing
transform/material/Add/import behavior, window-size captures and headless render
comparison for a hidden mesh. Focused editor, mesh-loader and curve material
regression gates supplement native acceptance. Screenshots are source GUI proof;
operator visual acceptance and installed-package acceptance remain separate.

This checkpoint stops before U2.4. The existing U2.2 Local-axis mathematics and
numeric label-dragging gaps remain. No packaging, Desktop refresh, canonical main
adoption, release or Registry operation is part of U2.3.

Last updated: 2026-09-19

## September 19 U2.2 transform ergonomics checkpoint

The Scene tool row now exposes Move, Rotate and Scale alongside World/Local
orientation state and an explicit Snap toggle. Keyboard access is mnemonic for
this editor: `Q` Select, `W` Move, `R` Rotate, `E` Scale and `F` Frame selected.
The complete binding and focus rules are recorded in `docs/KEYBINDS.md`.

Snapping is opt-in and quantizes Move to 0.1 scene units, Rotate to 15 degrees
and Scale to 0.1 factors. Scale adds an `All` handle that previews and commits
all three components in one document command. Active gestures show a compact
measurement beside the grabbed handle while retaining the bottom status line.
World/Local is currently explicit presentation/tool state; local-axis basis math
is reserved for the next transform extension and is not claimed by this checkpoint.

Inspector fields retain click-to-type exact entry and now add copy/paste plus
double-click reset (0 for position/rotation, 1 for scale). Each completed drag or
reset is one undoable command; Escape and existing context-change cancellation
remain exact. Label-drag numeric scrubbing is still open and is not claimed here.
The native copied-scene acceptance covers shortcut selection, visible transform
state, snapped rotation, uniform-scale preview/commit/undo, existing XYZ gestures,
Save/fresh reopen and final headless rendering.

## September 19 U1.3 transform usability checkpoint

The Scene header keeps an explicit `Gizmo: Move | Rotate | Scale` control and a
separate persistent `Op` readout. During a drag it reports the axis and signed
scene-space distance, signed degrees, or scale factor; idle text explains the
active tool. Inspector groups use Position (scene space, meters), Rotation
(degrees), and Scale (unitless factor). During preview the inspector explicitly
shows the transform before the drag; release updates the absolute values.
Selected shaded geometry and its outline remain primary against softer wires.
The Transform handles control now controls these gizmos as well.

Move, Rotate and Scale share the retained transaction boundary: preview changes
only copied presentation geometry, release commits one command, and Escape,
focus loss, mode/workspace changes, resize and stale document context cancel.
Undo/Redo and Save/fresh-process reopen use the existing document path. Undo's
conservative dirty-state behavior is unchanged. Rotation edits Euler XYZ
components; nearly edge-on rings use linear drag. Scale is per-axis with a
positive minimum of 1e-6. Uniform scaling and snapping are not included.
The importer currently admits meters; authored movement and its guide respect
world_scale. This does not add other unit schemas.

Existing kit projection, shading, mesh/primitive math and document commands are
reused. Focused app-local handles, copied preview and feedback modules separate
presentation from gesture state. No shared API or version changes are needed.
The Gizmo/Op separation follows Sculpts' established interaction semantics.

Native evidence is retained in ignored
`build/editor_ui_recovery/u13-final-verified/`: dense idle/active captures,
committed inspector captures, mesh and primitive preview checks, existing Move
regressions, XYZ Rotate/Scale transactions, pretransformed mesh checks,
non-default world scale, and fresh-process committed/cancelled snapshot reopen.
Focused foundation, pane, navigation, viewport bridge, pick/scroll, outline,
shading and startup discovery gates also pass. Full test-stable and hands-on
operator acceptance are separate. Development packaging is checked separately;
this pass does not refresh Desktop, adopt canonical main, or enter U2.

## Historical: September 19 U1.1/U1.2 source verification

Selected-object shading/outline, labeled hover/active axes and transactional live
movement are source-verified. Pointer motion does not mutate the document; release
is one command, cancellation is exact, and fresh-process saved-move acceptance
passes. Wire scene context and the existing editor workflow remain covered.
See `docs/editor_workspace.md` for proof paths and limits. This slice stops at a
Main Edit source checkpoint; Desktop remains at `bf9811d`, canonical at `752d12b`,
and version `0.16.0`. New hands-on acceptance and packaging remain separate.

## September 16 Main Edit cross-workspace scene reference

The retained Main Edit source now renders a wire reference for primitive and
imported-mesh objects in Scene, Surface, Atmos / Water, and Render. Materials
keeps a selected-object preview with wire context for other objects. The four
Bounds/Wire/Solid/Material buttons appear only in Materials and affect its
selected-object preview; entering Materials preserves scene placement until
Frame selected is explicitly requested. A copied-scene native UI acceptance
passes workspace switching, selection/revision preservation, save/reopen and
render. The open review app and installed app have not been refreshed, and
operator visual acceptance remains open.

## September 16 Main Edit object-move checkpoint

Main Edit adds a selected-object XYZ move gizmo in the Scene workspace. A drag
previews translated bounds and commits one undoable retained-document transform
on release; Escape cancels. Copied-scene native acceptance checks history,
save/reopen and render. This is not yet operator visual acceptance, canonical
adoption, or an installed-app update. Atmos / Water remains inspection-only.

## September 12 editor usability correction

Main Edit now has explicit close decisions, Escape cancellation, a selected-object
material entry/return path, and Add/import setup. Native dirty-save, failed-save,
leave-without-saving, fresh-reopen and existing editor/viewport checks pass. The
separate copied-scene review is prepared; operator acceptance remains open. See
`docs/editor_workspace.md` for the current receipt and boundaries. Installed apps,
canonical source and release versions remain unchanged.

## Historical: September 11 UI recovery after operator review

The first E1 layout was rejected; its acceptance claim is superseded. Main Edit
now has compact workspace selection, visible framing and global history controls,
contextual/import/shading inspector sections, a height-filling outliner and optional
diagnostics. Inspector focus release and wheel-event coordinate routing were
corrected. Native interaction and document round-trip checks pass, and a separate
development review app has been inspected on the desktop. See
`docs/editor_workspace.md` for evidence and limits. E1 operator visual acceptance
remains open; installed app, canonical source and release versions are unchanged.

## Historical: 2026-09-11 E0/E1 first review handoff

Main Edit now provides five workspace profiles, searchable named objects,
Objects/Library tabs, clipped scrollable sidebars, responsive viewport expansion,
and source-unit/import controls without a selected object. The complete isolated
native import/select/edit/undo/redo/material/save/fresh-process-reopen/render
acceptance passes, including recorded millimeter scale, invalid-draft rejection,
unknown-field preservation and toolbar clipping pixels.

See `docs/editor_workspace.md` for current edit-family ownership, reproduction and
review limits. E0/E1 implementation is ready for operator visual acceptance; later
preset/graph features are not claimed. Broad stable remains at the prior 495
failures, with the same 47 explicit FAIL lines. Canonical main remains at the
foundation baseline; this is local development with unchanged versions and no
installed-app replacement.

## 2026-09-11 Earlier foundation checkpoint and first Scene workspace slice

Existing retained-document Foundation A work was checkpointed and local canonical
main and Main Edit were aligned at `752d12b`. Subsequent development in Main Edit
adds window-wide modes/actions, document feedback, viewport expansion/restoration
and layout reset. The inspector keeps its existing document command owner.
See `docs/editor_workspace.md` for behavior, verification and open acceptance.

Clang build, focused foundation/pane/bridge and headless export checks pass.
An isolated native source test passes inspector edit/undo/redo/save/reopen and
layout state preservation. It does not establish installed-app acceptance, the
complete import/material loop, or broad green: the pre-slice stable suite reports
495 failures. This is development source; no version or package refresh occurred.

## 2026-09-06 Mirror Reflection Fidelity

The Main Edit reflection pass adds a failure-catching raw subject-pixel contract,
complementary dedicated/sampled mirror weights, a shared app-local GGX sampler
for first and deeper sampled bounces, consistent geometric-side checks, bounded
legacy mirror tint, and recursive local-light attenuation. Rough-continuation
sample counts no longer drop silently with triangle count. Exposure, tone mapping,
and reconstruction settings are unchanged. See
`tests/fixtures/rt_mirror_1_recursive_fidelity/README.md` for compatibility notes,
reproduction commands, and the camera-path versus photon-transport boundary.
This is local source work; installed Desktop refresh and live visual acceptance
remain separate from automated proof.

## 2026-09-06 Menu Stability Refinements

The Main Edit follow-up retains automatic saving and labels the exit action
Close. Checked saves use the existing atomic file-write helper and expose write
failures. Legacy text fields capture shortcuts, Start Frame parsing is checked,
left-button captures survive other-button releases, and focus loss ends splitter
capture. Long numeric drafts share their drawing/click origin. Slider rows and
scene-list space account for their controls, with real-font layout regression
coverage. See `docs/menu_controls.md` for behavior and verification details.
Desktop replacement and live visual acceptance remain separate steps.

## 2026-09-05 Main Edit Menu Controls

The Main Edit source adds double-click numeric editing with a caret and selection,
shared scrollbar presentation/interaction, relative nudge arrows, and field-specific
adjustment rules. Frame dimensions remain even; large integer sliders use steps of
five while typed integers keep their precision. Render Info is compact and expandable,
and the scene list reserves room for lower controls. Menu buttons adopt the existing
shared rounded-surface primitive. See `docs/menu_controls.md` for exact behavior,
reuse decisions, and focused test coverage.

This is a local development checkpoint at unchanged application/worker versions.
The running Desktop Main Edit app is being used for a render and must remain
untouched. Package self-test is separate from Desktop refresh and live visual
acceptance; canonical adoption and artifact retention follow the visual review.

## 2026-09-04 Main Edit Readiness

The retained Main Edit lane now reconciles the portable fisiCs units checkpoint
with canonical documentation drift. Fresh Clang builds, all 13 semantic dumps,
and the selected headless/render proofs pass. The C test-group audit passes
74 of 80 groups; the six remaining failures reproduce on the preceding
canonical source and remain explicit baseline exceptions. See
`docs/main_edit_worktree.md` for the exact checkpoint, verification limits, and
artifact-retention boundary. Application and worker versions remain `0.16.0`
and `0.7.1`; this is local source readiness, not a new release.

## 2026-08-27 Persistent Main Edit Pilot

- RayTracing is the reference pilot for the CodeWork Persistent Main-Edit
  Worktree Contract (`MEW1`).
- Canonical source and the functional Main Edit lane are distinct Git
  worktrees. The Main Edit lane has a separate `optiC Main Edit.app`, bundle
  identifier, runtime/log namespaces, development distribution root, and
  embedded source/binary identity.
- Main Edit package, self-test, and visual proof do not grant source adoption,
  version, public package, Registry, publication, deployment, or activation
  authority.
- `docs/main_edit_worktree.md` is the operator runbook. Its status snapshot is
  evidence only; agents must re-read both worktrees before any edit,
  integration, or recycle operation.

## 2026-08-13 Native Z-Up Compound Scene Ingestion

- The absent-by-default local `scene.compound_scene_ingestion_path` route now
  consumes both the explicitly named frozen `legacy_y_up_v1` handoff/room
  format and the authoritative `right_handed_z_up_meters` producer v2 format.
  The v2 readers are linked into the normal headless renderer, validate all
  provenance and digests before mutation, and apply the native identity basis
  atomically while binding Ball body IDs to existing RayTracing object/mesh
  identities. The base scene and saved scene remain unchanged.
- `make test-ray-tracing-fresh-compound-collision-event-proof` regenerates two
  native Z-up Ball Bounce exports, then renders them through the normal local
  request path. Producer evidence selects body/body ticks `400/401/618/619`
  and body/wall ticks `96/97/115/116`; the review render adds a declared
  96-tick approach/departure context without editing producer coordinates or
  transforms. Both source meshes are visible, contained within the exact
  six-plane producer room to the declared solver tolerance, and deterministic
  on repeat.
- `make test-ray-tracing-compound-scene-z-up-comparison-proof` compares the frozen
  legacy mapping with native identity ingestion at the shared collision ticks.
  It verifies an identical physical six-plane room and records the expected
  source-mesh geometry and pixel deltas caused by removing the legacy
  post-bake frame workaround. Legacy output is a compatibility reference, not
  the native acceptance oracle.
- Every proof frame renders both bound source meshes and five presentation
  planes and retains the coordinate-appropriate sixth collision plane as the
  camera opening. Collision mechanics remain Ball Bounce-owned. The proof is
  local and promotion-ineligible and does not alter RayTracing defaults,
  workers, packages, or releases.

## 2026-08-02 Water-Body Compatibility Repair

- The water-surface importer now has one canonical
  `water_body_boundary_v1` parser. It accepts both the established static
  `heightfield_volume` contract, which retains its declared legacy-shell
  requirement, and the already-unified `dynamic_heightfield_volume` contract,
  which may intentionally omit a legacy shell.
- Dynamic unified water still fails closed if an undeclared primitive occupies
  its reserved scene-object slot, and duplicate unified water objects are
  rejected transactionally. The compatibility repair changes loader
  acceptance only; it does not rewrite saved scenes or alter their camera,
  light, material, medium, water, sampling, or photon semantics.
- The immutable accepted aquarium request at SHA-256
  `1d96b3d1021a2e2aee4e70cb0730542422f64dedd48a3d78583080c952e80563`
  now passes native-3D preflight with a closed dynamic water body: one
  connected component, zero boundary/nonmanifold edges, material parity, and
  no legacy-shell suppression. Packaging and worker activation remain a
  separate release boundary.

## 2026-08-01 Consolidated Release Identities

- Canonical GitHub and local `main` are aligned at the lossless water/photon
  integration checkpoint `79c3f4064a74cf73f506977957fc4c3b2f58fb17`.
- The next desktop/source identity is `0.11.0`.
- The next worker identity is `0.5.4`. Worker `0.5.3` remains immutable and
  bound to historical release commit `5149153f2770502f06ee541acd7d375711451caf`;
  its package bytes must not be relabeled for the consolidated source.
- These source version declarations do not prove package creation,
  authentication, host distribution, installed runtime, coordinator
  projection, Registry-current promotion, or render-submission readiness.

## Program Identity
- Repository directory: `ray_tracing/`
- Public product name: `optiC`
- Internal/repo/runtime identifiers still use `ray_tracing` and `RayTracing`
  in launcher, log, binary, and source-level contracts where required
- The compiler-units rollout now has its first explicit RayTracing customer
  lane:
  - dual-toolchain `clang-build` / `fisics-build`
  - first-party unit annotations use the portable `FISICS_DIM` /
    `FISICS_UNIT` macros from `<fisics/extensions.h>`; ordinary Clang builds
    no longer suppress unknown-attribute or C23-attribute diagnostics
  - explicit `PACKAGE_TOOLCHAIN` package source selection
  - sema targets on:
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
  - current honest units boundary covers:
    - runtime-scene object positions and primitive dimensions
    - authoring path coordinates, light/camera seed positions, focus target,
      scene bounds, and construction-plane offset
    - fluid-manifest world-fit camera placement, default orbit extents, and
      import placement interpolation into world space
    - emitter radius, falloff distance, and hit-distance attenuation checks
    - volume bounds clip distances and world-position-to-voxel normalization
    - volume grid voxel size, bounds extents, and timestep metadata
    - volume transmittance march-step and segment-length semantics
    - volume single-scatter light-path distance and sample-step semantics
    - direct-light light-path distance and attenuation-falloff semantics
    - visibility segment-distance, light-distance, and target-distance semantics
    - camera near-plane and projected camera-depth semantics
    - ray offset epsilon and first-hit distance semantics
  - support-only sema coverage now also records:
    - native `3D` unitless subpass/jitter sampling in
      `src/render/runtime_native_3d_sampling.c`
  - `extensions.ray_tracing.authoring.light_settings.radius` was checked and
    intentionally left on its existing renderer-local scalar contract
- Primary runtime entry:
  - `src/app/animation.c` (`main()` delegates through `ray_tracing_app_main(...)`)
  - wrapper shell: `include/ray_tracing/ray_tracing_app_main.h`, `src/app/ray_tracing_app_main.c`

## Desktop Folder And File Picker Contract

- Desktop picker requests use an explicit begin/poll/cancel lifecycle. Menu and
  editor render loops continue polling SDL events and drawing their heartbeat
  frames while the host chooser is open; no UI caller waits synchronously for
  the chooser subprocess.
- Picker defaults are always normalized before the macOS AppleScript request.
  Relative configuration paths resolve against an absolute
  `RAY_TRACING_RUNTIME_DIR` when available, otherwise the process working
  directory. File paths and missing leaf components fall back to the nearest
  existing absolute directory. If no safe directory can be resolved, the
  chooser opens without a `default location` clause.
- Selection is transactional: active settings or material bindings change only
  after a terminal selected result. Pending, cancellation, host-tool
  unavailability, subprocess failure, and output overflow preserve the existing
  value. A second request is rejected while the owning UI surface already has
  a chooser open, app input is held modal while repaint/window events continue,
  and shutdown explicitly cancels its owned request. Authored-texture file
  selection also revalidates the focused runtime object identity before apply;
  stale or changed targets reject the completed selection without mutation.
- The synchronous `RayTracing_FolderPicker_Select` and
  `RayTracing_FilePicker_Select` compatibility functions remain for non-UI
  tooling and tests. Desktop UI code must use the asynchronous lifecycle.

## Desktop HiDPI Default And Readback

- Native `3D` render scale `0` means automatic HiDPI: use drawable pixels when
  the display exposes more pixels than the logical window, otherwise use the
  logical size.
- Automatic HiDPI is the code and packaged fresh-state default. Missing or
  invalid `renderScale3D` state resolves to that policy; `1x` remains an
  explicit logical-resolution choice.
- The Vulkan desktop host logs logical size, drawable size, and resolved DPI
  scale whenever those dimensions change. Desktop async work consumes those
  resolved drawable dimensions.
- Initial render-context binding queries the window's drawable size immediately
  instead of waiting for the first frame-begin call. Deep Render can snapshot
  its host/render/tile dimensions before that later call.
- Async Deep Render logs its resolved logical, drawable, host, render,
  configured-tile, and resolved-tile dimensions when each frame starts.
- Desktop tile size is expressed in logical display points. A configured
  `16`-point tile therefore resolves to `32` render pixels on a `2x` drawable,
  preserving the intended on-screen tile footprint instead of shrinking it by
  half. Explicit headless tile sizes remain render-pixel values.
- Headless workers remain display-neutral. Agent/remote render requests carry
  explicit pixel `width` and `height`; they do not infer Retina state from the
  worker host.

## Main-Edit Vulkan Runtime Adoption (Candidate)

- The isolated `main-edit` worktree refreshes its managed
  `third_party/codework_shared` subtree to `vk_runtime 0.6.0` and
  `vk_renderer 1.3.3`. Its build links both modules while preserving the
  existing `vk_shared_device` and `vk_renderer` compatibility surface.
- `vk_shared_device` remains the RayTracing process-global presentation adapter.
  At initialization it rejects a renderer device unless its compatibility
  handles mirror the underlying `VkRuntime` instance, physical device, logical
  device, graphics queue, and present queue. RayTracing still owns renderer
  policy, scene/BVH/integrator work, tile scheduling, and export semantics.
- Standalone Scene Editor and Preview Session instances acquire that shared
  device only when no owner exists and release it only when they acquired it.
  Animation refreshes the active logical size before rebinding its render
  context, so drawable resize/recreation retains the existing presentation
  behavior.
- The focused lifecycle contract proves validation-clean initialization,
  runtime/renderer handle identity, initial draw/readback, resize and
  recreation, capture, and HiDPI drawable scaling. The static host contract
  keeps the application hosts on the shared-device compatibility path.
- Local Main Edit evidence is intentionally separate from release truth: the
  isolated app opened its normal menu, presented a live native-`3D` animation,
  and durably wrote sequential `frame_0000.bmp` through `frame_0003.bmp` at the
  active 1100x892 Vulkan drawable extent. The candidate is checkpointed only
  on the isolated `codex/ray-tracing-main-edit` branch; it is neither
  canonical-main adoption nor a shipped/package release claim.
- Runtime compute, residency, timing workloads, CPU ray-tracing algorithms,
  worker execution, version changes, and release/promotion actions remain out
  of scope for this presentation adoption.

## Shared Complex-Mesh Preview Adoption

- The managed shared subtree includes `core_mesh_preview` `0.5.0` coherent
  indexed LOD construction.
- RayTracing prepares those bounded LODs in a separate editor-only store after
  runtime mesh loading; the runtime loader's value-copy ABI remains unchanged.
- The retained loader still declines runtime mesh documents above its 1 MiB
  editor budget. For those skipped records, the editor-only store now performs
  one transient document load, builds the same fixed shared coherent LOD, copies
  only the runtime contract and instance transform, and frees the full document.
  Large preview geometry therefore does not enter final-render geometry or BVH
  ownership and is not retained as a full source document by the editor.
- Preview presentation is now decided per mesh object. When a coherent LOD is
  unavailable, the store retains validated local bounds from the runtime
  contract or preview sidecar and both retained Wire and Solid/Shaded Preview
  draw the same 12-edge AABB after the authored pivot, scale, XYZ rotation, and
  translation. The Preview HUD reports aggregate AABB fallback count and the
  object list labels affected objects individually.
- The bounds proxy is deliberately truthful: if neither a validated runtime
  document nor a validated preview sidecar supplies authoritative bounds, the
  object remains `mesh skipped` instead of receiving an invented unit box.
  This presentation fallback does not change evaluated frame identity,
  transforms, final/headless geometry, materials, acceleration, or BVHs.
- RayTracing owns Bounds/Wire/Solid/Material mode meaning and quality
  invalidation. Zoom, pan, projection, appearance, hover, and selection do not
  demote the established geometry tier; geometry and view-direction changes may.
- Object and Material editor viewports expose the four modes directly. Bounds
  draws diagnostic cages only; Wire derives unique boundary, silhouette, and
  sharp-feature lines from the coherent indexed LOD; Solid submits an opaque
  neutral native GPU triangle mesh; Material submits the same geometry with
  the RayTracing object color. Selection and hover stay separate bounds
  overlays, and non-Bounds picking tests real projected triangles.
- GPU preview resources are cached per Vulkan frame slot and keyed by geometry,
  transform, projection, and appearance. The fixed 18,000-triangle editor LOD
  is not rebuilt or demoted by zoom, pan, hover, selection, or display-mode
  changes.
- Native GPU/depth rendering, normals, materials, light sampling, camera,
  overlays, picking, cache policy, final geometry, and BVHs remain RayTracing
  authority. The real local 171k-triangle skull scene passes through the same
  1 MiB-limited loader path, is recovered as an 18,000-triangle editor LOD, and
  remains available to the native renderer and real-triangle picker. Native
  screenshot capture was unavailable in the proving session, so hands-on
  packaged visual acceptance remains the next proof boundary.

## Stable Worker Routing Truth

The local scene-project request writer now binds a valid promoted PhysicsSim
active VF3D manifest into the native volume request before a local render.
The CR-S3 compute-runtime proof consumed dynamic frames 0 through 2 and
reported `volume_attached=true`, `volume_summary_built=true`, three rendered
frames, and `diagnostics=ok`. This is local source-built proof only; it does not
change the historical remote worker evidence below.

- the current proven trio worker lane supports preferred-home-server routing
  with fallback still enabled
- a fresh forced-Linux-PC lean trio proof now completes through the normal VPS
  worker status and visualizer publish path after lean result handoff hardening:
  - `ray-tracing--trio-headless-worker--20260604T163741Z--leanpc01`
  - claimed by `linuxpc` at `2026-06-04T16:38:35Z`
  - `start_stage=physics_sim`, one PhysicsSim frame, one RayTracing frame,
    `volume.enabled=false`
  - the submitted package set had to use the VPS registry-pinned
    `ray_tracing_headless_worker@0.1.0` declaration
  - manifest:
    `https://visualizer.calebsv.tech/artifacts/ray-tracing/ray-tracing--trio-headless-worker--20260604T163741Z--leanpc01/manifest.json`
- a fresh tiny trio proof now completes end to end after the VPS remote upload
  ceiling was raised:
  - `ray-tracing--trio-headless-worker--20260526T012119Z--homeserverlimitfixc`
- a fresh mixed tiny queue proof confirms fallback behavior:
  - `ray-tracing--trio-headless-worker--20260526T013518Z--quickmixtrio1`
    completed on the VPS local dispatcher
  - in the same wave, BehaviorSim and BallBounceSim had already consumed the
    single homeserver worker slot
- current operational reading:
  - homeserver preference is active
  - trio should still complete when the homeserver is busy instead of waiting
    indefinitely

## Current Shipped State
- Legacy `2D` rendering and editor flows remain present.
- Linux GUI package status:
  - public optiC `0.6.1` includes the
    `optiC-0.6.1-linux-x86_64-desktop-stable.tar.gz` GUI package, separate from
    the Linux headless worker/CLI artifact;
  - its release proof covered deterministic archive metadata, package
    self-test, clean unpacked launcher self-test, a real Linux PC desktop
    session, app-window capture, and a runtime action marker;
  - a later private `0.6.1` PC-local build adds native Linux folder selection
    through `zenity` with `kdialog` fallback and is now the canonical PC install
    after operator confirmation; it did not replace the public archive;
  - the separate private `0.7.0` source candidate adds the same shell-free
    native file selection to authored-texture binding, XDG-derived packaged
    input/output/video roots, XDG Desktop-aware source fallback, and a future
    directory opener (`xdg-open`, then `gio open` on Linux). These additions
    are locally tested and remain unpublished while Linux-PC package proof is
    completed;
  - the current source tree is a separate `0.7.0` local release candidate. A
    `0.7.0` Linux GUI artifact still requires an approved build, proof, export,
    metadata, and public readback lane.
- Native `3D` runtime ladder is shipped through:
  - `Direct Light`
  - `Diffuse Bounce`
  - `Material`
  - `Emission / Transparency`
  - `Disney`
  - `Disney v2` as an experimental principled-BSDF scaffold route available
    through the distinct `disney_v2` headless/UI identity
- Experimental `Disney v2` is a separate principled-BSDF route, not a
  replacement for the shipped Disney combiner. It consumes cached native `3D`
  material payloads through `RuntimePrincipledBSDF3D`, records stochastic
  direct/BSDF path state with RGB throughput, PDFs, power-heuristic MIS
  weights, emitter-hit
  diagnostics, secondary material diagnostics, bounded recursive path-loop
  state, and shared `RuntimePathDepthPolicy3D` max-depth/roulette decisions.
  The route now has bounded proof support for transmission/glass
  participation, primary camera-through transparent layer accumulation,
  thin-walled versus solid-glass policy, solid transparent interior-return
  contribution, physical-transmission versus alpha-only classification,
  object-level medium-stack diagnostics, and primary mirror-material geometry
  reflection through the native specular reflection helper. Its bounded
  recursive path loop now re-resolves each secondary material vertex and
  resamples a local diffuse/specular/transmission lobe with local
  throughput/PDF/MIS diagnostics. Reflected mirror/glossy geometry can now
  re-enter that Disney v2 vertex loop with separate reflected geometry,
  emitter, no-hit, rough-sample, contribution, and depth/roulette diagnostics.
  The first estimator-quality pass moved Disney v2 MIS to a focused
  power-heuristic sidecar and added adaptive rough-reflection sample counts:
  tiny canonical proofs can use multiple rough probes, while imported and
  skull-scale scenes cap rough probes to protect local proof cost.
  Disney v2 now also has its own final-resolve denoise/temporal reconstruction
  policy: it only filters stable same-triangle/same-object interiors after
  temporal accumulation, rejects clean visual edges, preserves transparent and
  genuinely low-roughness mirror/glossy pixels, skips high-temporal-activity
  pixels, leaves rough reflective stable interiors eligible for blur, and
  exposes raw-versus-reconstructed/preserved/skipped diagnostics through native
  render stats. Disney v2 caustics default to `off`. Headless requests can set
  `inspection.caustic_mode = "analytic"` for the focused glass receiver proof;
  explicit
  `transport` / `physical` requests can populate bounded physical caustic
  volume and/or surface caches when the matching cache flags are enabled.
  Volume-cache transport requires a sampleable VF3D attachment; without one,
  the volume cache is suppressed and reported while surface-cache transport can
  still run. Volume-cache deposits use normalized beam footprints that spread
  each segment deposit over valid neighboring VF3D-aligned cache cells while
  preserving deposited/input energy accounting in summaries. Caustic-volume
  scatter summaries also report sampled cache radiance, density/remap,
  scatter probability, camera transmittance, final visibility term, and
  contributing screen-space concentration for final visibility diagnostics.
  The caustic-cache scatter path treats cached caustic energy as focused
  transport beam energy rather than applying ordinary direct-light isotropic
  phase attenuation a second time; direct volume fog remains on its separate
  scatter-gain path. Caustic-cache volume scatter now samples that derived
  cache with a bounded voxel-scale filter so camera-ray VF3D march samples can
  see nearby narrow beam deposits instead of requiring exact occupied-cell
  point hits.
  The local sphere/mist matrix now uses a review-oriented oblique fixture with
  separate no-caustic, surface-only, volume-only, and combined cells plus
  contract/overlay sheets; current readback proves a separable but still
  narrow volume-caustic column rather than a broad readable mist beam. The
  surface-only review cell has now been calibrated down from the earlier
  proof-scale settings, so volume-only is the primary VF3D caustic visual
  proof while the combined cell remains an integration check. Phase 11J
  calibrated the surface review cells to surface radiance scale `0.5` and
  footprint scale `1.0`; surface-only is no longer classified as overexposed,
  and it no longer dominates the combined cell. Phase 11K then widened
  renderer-side caustic-volume segment footprints without changing direct fog
  gain or VF3D density. The local sphere/mist matrix now writes
  `phase11k_readback` and passes: volume-only rises to `83` positive pixels,
  `263` nonzero cache cells, occupancy `0.008026123`, hit ratio `0.008578998`,
  `451` contributing scatter pixels, average footprint radius `1.828057509`
  voxels, `0.562499986 x 0.562499986 x 1.912499949` world-span, and `21 x 50`
  screen-span; it is no longer classified as a narrow column.
  A follow-up local authored-validation matrix now exercises the same
  volume-caustic-only proof across three authored mesh-sphere variants and
  reports explicit threshold margins for visual area, luma delta, cache
  occupancy, cache hit ratio, scatter/cache conversion, and lateral spread.
  The conservative `256x128`, `128x64`, and raised `64x32` authored variants
  pass locally; this is broader local validation, not remote render,
  latest-good promotion, or coverage for cylinder/bowl/water-like shapes.
  Headless
  `ray_tracing_render_headless` requests can override
  `render.denoise_enabled` per detached run. The D2.18b visual matrix runner
  now renders comparable Disney-v2 proof cells, copies summaries/requests,
  emits PNG frames, contact sheets, amplified diffs, and `diff_metrics.json`
  packages. The first canonical matrices cover the primitive glass corridor,
  transparent/interior preservation, mirror/glossy preservation, and high-noise
  emitter review under
  `_private_workspace_artifacts/agent_runs/ray_tracing/disney_v2_visual_matrix/`.
  Ordinary emissive material surfaces now participate as bounded Disney v2
  path endpoints for first BSDF secondary hits and recursive-loop hits, with
  emissive-material counters/MIS endpoint classification kept separate from
  finite-radius runtime light sphere hits. Disney v2 also samples ordinary
  emissive material triangles directly from the primary visible vertex and
  from bounded recursive transport vertices as area lights through the shared
  native emissive-direct helper, with separate emissive-area radiance and
  sample/contribution counters. Reflected mirror/glossy recursion preserves
  recursive emissive-area radiance and per-vertex light-branch diagnostics
  when merging reflected geometry back into the primary result. Native
  emissive-direct shading uses derived scene capabilities to skip mesh-emission
  support when a scene proves there are no emissive surfaces. On the normal
  cache-valid Disney v2 path, ordinary emissive material triangles are now
  collected once into a cached `RuntimeEmissiveLightSet3D` during runtime scene
  capability refresh, then sampled as bounded candidates from primary and
  recursive vertices instead of scanning the full triangle mesh per receiver
  hit. Headless summaries and promotion reports expose candidate count,
  selected candidates, visibility rays, primary and recursive area samples, and
  invalid-cache full-scan fallback count.
  The visual-matrix lane now includes a repo-local imported-mesh pressure MRT8
  proof using `asset_sphere_128x64`; its private review package compares
  direct/material/shipped-Disney/Disney-v2 layers, includes a Disney v2
  `temporal_frames=12` denoise on/off diff, and feeds a thresholded promotion
  report with two imported-mesh scenes. The threshold report is a local
  regression gate with separate performance and quality/convergence threshold
  outcomes for elapsed cost, route ratio, visible pixels, secondary rays/hits,
  bounded max radiance, BVH health, and route isolation. It still keeps
  `promotion_ready=false`.
  The skull/high-triangle proof now has a preparer that stages the relocated
  skull runtime sidecar into a private scene package, rewrites stale absolute
  mesh paths to relative scene-local paths, and renders a first direct-light
  versus Disney-v2 smoke matrix at `171,272` BVH triangles with zero trace
  overflows. The D2.22 repeat helper now reruns the D2.20 candidate threshold
  report and D2.21 skull smoke matrix into a private stability report. Current
  policy keeps recurring shipped/local gates on low-to-moderate imported mesh
  fixtures, keeps skull/high-triangle proof private/manual, and excludes
  shipped `disney` from skull-scale comparison for cost. SU4 mirror
  surface-unification proofs now compare the same mirror wall as an authored
  plane, thin rect prism, and runtime mesh asset; all three report the same
  mirror-dominant/reflection-hit/emitter-hit structure in the canonical visual
  matrix.
  This remains an experimental bounded integrator rather than the shipped
  default. D2.35 closed the selected non-skull rough reflection/transmission
  coverage and repeat-3 candidate-threshold boundary without source changes.
  `promotion_ready=false` now means that no route-default policy decision was
  selected; it is not an active implementation-plan marker. Manual
  skull/high-triangle proof is retained as historical pressure evidence and is
  not current work unless estimator behavior changes or a new promotion plan
  explicitly requires it.
- The shipped native `3D` direct-light tier samples area lights from a
  16-slot hit-seeded stratified finite-radius disk population. Shadow checks
  start with 4 samples and stop there for clearly fully visible or fully blocked
  windows, escalating to 8 only for mixed, penumbra, or partial-transparency
  cases. Samples whose maximum direct contribution is below the radiance epsilon
  skip shadow visibility entirely, so softness tracks authored `light.radius`
  without stable five-point bands or paying the full sample cost everywhere.
- Native `3D` direct lighting now routes through a scene-owned
  `RuntimeLightSet3D` registry instead of relying on only the legacy single
  light mirror. Authored runtime-scene `lights[]` entries import into that
  registry, headless summaries expose `registered_lights`, and finite direct
  lighting iterates enabled registry entries. The first authored/compatibility
  light remains the only Bezier/motion-driven light until a future per-light
  motion contract exists; later registered lights are static by policy.
- Material-authored emitters bridge into that registry without replacing the
  mesh-emissive area-sampling cache. Simple single-candidate material emitters
  become enabled static sphere proxy lights. Flat same-plane material emitters
  become enabled static `rect` proxy lights with `origin=material_emitter`,
  direct-light area samples across the panel axes, and default `one_sided`
  emission profile energy. Complex arbitrary mesh emitters stay disabled
  `mesh_emissive` diagnostics marked `meshAreaSamplerOnly`; their physical-ish
  route remains the cached `RuntimeEmissiveLightSet3D` area sampler used by
  Disney v2 / mesh-emissive paths. The authoring implication is intentional:
  a flush flat panel is directional outward, while visible wall halo or side
  spill should be authored as offset/tilted panel geometry or a thin 3D
  lightbox fixture until a later mesh-light MIS lane exists.
- Native `3D` scenes now derive runtime capabilities from geometry, resolved
  material payloads, and attached volume state; legacy material flags are
  mirrored from the same refresh for compatibility. Hit-to-light visibility uses
  those capabilities for the opaque/no-volume shadow fast path, while primary
  volume scatter can skip camera-ray scatter setup when both capabilities and
  live volume state show no lighting-affecting density. The cached primary-hit
  emission/transparency path also skips mesh-emission support only when
  capabilities are valid, the scene has no emissive surfaces, and the current
  payload is opaque/non-emissive; the same cached entrypoint can bypass
  transparency support only when valid capabilities and the current payload prove
  the scene is opaque/non-transmissive. `ShadeHit`/`ShadePixel` compatibility
  paths and transparent or unresolved scenes stay on the full support path.
- Native `3D` ray hits now use camera-facing shading normals for triangle
  intersections, and generated zero-thickness plane primitives are explicitly
  marked `twoSided` in runtime triangle metadata. This keeps authored room-wall
  planes visible to direct lighting even when the camera/light sees the back
  side of the authored plane, while rect-prism and imported/runtime mesh
  triangles still carry single-sided metadata for future material policy.
- Native `3D` integrator dispatch now shares one primary camera-ray geometry
  trace per pixel across visible-emitter resolution and the selected integrator;
  hit-based entrypoints consume the cached primary hit/transmittance/material
  payload so the renderer no longer runs the emitter resolver, `ShadePixel`
  primary trace, and repeated first-hit material/texture resolution as separate
  scene work for the same pixel.
- Native `3D` output is RGB-aware through the full shipped ladder.
- Runtime UI text measurement now routes through one guarded font contract:
  - only fonts still owned by the live runtime font cache are considered usable
  - HUD/menu measurement and line-height helpers no longer call `SDL_ttf`
    sizing APIs directly on unchecked font pointers
  - when a stale font handle is encountered, text draw/measure now fails closed
    instead of dereferencing the dead handle
- Native `3D` support layers now include:
  - tile preview
  - dirty-rect preview updates
  - shared-frame preview reconstruction
  - explicit `Nearest` / `Bilinear` upscale policy selection
  - tile occupancy culling
  - temporal accumulation upgrades
  - stratified + blue-noise sampling support
  - Disney denoise for the original Disney route plus a separate Disney-v2
    edge-safe final-resolve reconstruction policy; Disney v2 still does not
    inherit shipped Disney temporal pruning
  - explicit environment-light modes:
    - `off`
    - `top_fill`
    - `ambient`
  - separate ambient and top-fill strength controls
  - authored native `3D` environment resolution for ambient-mode scenes:
    - `environment_preset`: `sky`, `warm_sky`, or `neutral`
    - `background_brightness`: explicit miss-pixel/background radiance, or
      ambient-strength-derived compatibility when omitted
    - `background_color`: RGB tint applied to the preset gradient
    - headless summaries expose a resolved `environment_lighting` block that
      says whether ambient surface fill, background miss radiance, or top-fill
      can contribute
- Native `3D` low-resolution presentation no longer has one hardcoded upscale policy:
  - preview dirty-rect redraw and completed-frame resolve both route through
    `runtime_native_3d_preview_reconstruction.*`
  - the persisted/menu/runtime contract now exposes `upscaleMode3D` through a
    renderer-controls button and the runtime `U` key cycle
  - `OFF` preserves a raw non-smoothed low-resolution present path
  - `Nearest` preserves crisp pixel structure at low render scales
  - `Bilinear` keeps the smoother reconstruction path available as an
    explicit mode instead of an accidental default
- Native `3D` material payloads now support opt-in procedural material texture overlays:
  - `textureId=1` rust overlay
  - `textureId=2` fog overlay
  - per-object texture pan/scale/strength fields persisted on scene objects
  - per-object node-ready texture parameters persisted on scene objects: pattern mode, coverage, grain, edge softness, contrast, flow, color depth, surface damage, and seed
  - path-traced/native hit anchoring currently uses triangle barycentric hit coordinates so overlays remain attached to surfaces as view/light state changes
  - generated Material face-group texture overrides now feed the native `3D` material payload when a runtime hit carries a local triangle ordinal, so rust/fog overrides and their parameter blocks can change actual BSDF roughness, reflectivity/specular weight, diffuse response, color, and transparency in the simulation path
- Native `3D Material` is now the first shipped tier that traces bounded opaque
  specular scene reflection:
  - mirror/glossy opaque hits can reflect ordinary non-emissive scene geometry
    and preserve reflected chroma
  - `Direct Light` and `Diffuse Bounce` remain cheaper lower tiers without the
    opaque specular scene ray
  - `Emission / Transparency` and `Disney` inherit the Material-tier specular
    reflection signal in their composed radiance
  - shipped `Disney` now attenuates only its added direct-light specular lobe
    for mirror-dominant payloads, so directly illuminated default Mirror
    objects keep traced reflected geometry dominant instead of washing out into
    the light color
- Native `3D` material payloads also support the first v2 layered material texture stack:
  - bounded ordered stacks carry durable layer ids, base/overlay roles, blend modes, placement, procedural parameters, enabled state, opacity, and material influence fields
  - base layer kinds include solid, brushed metal, wood, brick, concrete, and stone in the stack/evaluator contract
  - overlay layer kinds include rust, fog, grime, and oil in the current Material editor surface, with scratches and edge wear reserved in the enum contract
  - runtime scene authoring save/load persists `material_texture_stack` data additively beside legacy `procedural_texture` compatibility fields
  - the Material preview and native payload path both evaluate through `RuntimeMaterialTextureStackEvaluatePlacedUV(...)`, so focused editor preview and simulation material response share the same stack math
- Material mode now has a dedicated right-pane Active Face Preview for selected generated face groups:
  - the center viewport remains the interaction/selection lane
  - the right-pane preview renders one active face through the shared non-ray-traced material surface evaluator
  - the preview can ignore or honor material alpha for inspection
  - rectangular faces preserve their real aspect ratio, including very skinny prism sides
  - face metrics ground procedural texture sampling to real plane/rect-prism dimensions and orient vertical faces with world `+Z` as preview-up where available
  - selected face addresses now carry primitive-local triangle ordinals so preview dimensions and orientation resolve against the intended primitive/face group instead of a fallback object order
- Native `3D` material payloads now also support object-bound authored bitmap texture sets for the current texture-authoring roundtrip:
  - `drawing_program` exports separate per-face RGBA PNG files plus one JSON manifest
  - `ray_tracing` reads that manifest through app-local authored-texture import code
  - bindings are restored by stable `object_id` under `extensions.ray_tracing.authoring.object_materials[*].authored_texture`
  - the same `extensions.ray_tracing.authoring.object_materials[*]` lane now also
    supports object-wide review-time overrides for:
    - `object_color`
    - `alpha` / `transparency`
    - `reflectivity`
    - `roughness`
    - `emissive_strength`
  - runtime defaults now treat omitted `emissive_strength` as `0.0` rather than
    implicitly emissive
  - authored transparent objects should use `material_id = 5`
  - `material_id = 4` remains the explicit emissive preset lane
    - object-wide procedural texture shorthand:
      - `texture_id`
      - `texture_strength`
      - `texture_scale`
      - `texture_offset_u`
      - `texture_offset_v`
      - `texture_seed`
      - `texture_pattern_mode`
      - `texture_coverage`
      - `texture_grain`
      - `texture_edge_softness`
      - `texture_contrast`
      - `texture_flow`
      - `texture_color_depth`
      - `texture_surface_damage`
  - the first non-raytraced material-preview service is now shipped through
    `ray_tracing_material_preview_headless`:
    - loads the same compiled runtime scene contract as the render CLI
    - resolves one target object by `object_id` or `scene_object_index`
    - evaluates the same object-wide procedural/material stack without running
      the native `3D` integrators
    - writes a deterministic BMP swatch or contact-sheet preview plus an
      optional JSON summary of effective per-variant values
  - runtime-scene authoring persistence now writes authored-texture manifest paths back relative to the runtime-scene file when the manifest lives beside that scene, so reopen does not depend on a machine-local absolute export path
  - runtime-scene authoring persistence now writes explicit cleared authored-texture state (`null`) when an object no longer has a bound authored texture, so overlay merge removes stale bindings instead of preserving them by omission
  - invalid authored-texture binds now record a bounded object-local invalid state instead of silently collapsing to unbound
  - the selected-object Material editor now surfaces that invalid state explicitly with:
    - attempted manifest path
    - bounded validation failure reason
  - runtime-scene authoring persistence now preserves invalid authored-texture entries by writing manifest path plus binding mode instead of erasing them to `null`
  - reopen now replays persisted invalid authored-texture entries and resurfaces the same invalid state when validation still fails
  - supported face-role mapping is explicit for planes and generated rectangular-prism faces
  - hit-time payload resolution now samples authored bitmap color and alpha before procedural fallback when a bound face is hit
  - the authored/procedural coexistence rule is now explicit:
    - authored bitmap sampling establishes the substrate/base color and alpha response for the hit
    - procedural base-role texture-stack layers do not replace that authored substrate
    - procedural overlay-role texture-stack layers may still modulate above it
    - legacy rust/fog `textureId` overlays remain compatible because they still enter through overlay-role evaluation
  - runtime-scene authoring persistence retains the manifest path/binding metadata rather than embedding image payload bytes
  - the authored-texture manifest reader now supports the first narrow dual-lane runtime contract:
    - base-lane faces load from `base_surfaces` when present, otherwise fall back to legacy `surfaces`
    - overlay-lane faces load from optional `overlay_surfaces`
    - top-level `overlay_material_intent_kind` is now preserved for runtime material-response mapping
  - dual-lane authored sampling now behaves as:
    - authored base lane establishes the substrate/base color and alpha response
    - authored overlay lane samples independently by the same face-role mapping
    - overlay alpha blends over the authored base before the remaining downstream material policy runs
    - overlay material intent is now mapped through the existing runtime texture-stack taxonomy so `grime`, `oil`, `rust`, and `fog` can modify BSDF/material response instead of acting as pure color decals
  - authored-texture manifests now also expose finer-grained per-surface material-intent metadata to the runtime:
    - `layer_material_intent_stable_ids` is read from manifest schema `v5`
    - runtime face metadata now derives bounded face-level base and overlay material-intent stable ids from those exported values
    - for the current lane-faithful export transition, the bounded face-metadata getter now merges overlay-face overlay intent into the returned face metadata instead of assuming overlay intent still appears in base-surface semantic arrays
    - explicit per-face summary fields are now the primary runtime contract:
      - `base_material_intent_kind`
      - `overlay_material_intent_kind`
    - current runtime compatibility behavior is now explicit:
      - when those summary fields are present, loader and payload logic prefer them over the raw `layer_material_intent_stable_ids` array
      - when they are absent, older manifests still fall back to the previous bounded one-per-family derivation from the raw array
    - the durable authored-texture runtime rule is now explicit:
      - one effective base/substrate intent per face
      - one effective overlay/environment intent per face
      - raw per-layer `layer_material_intent_stable_ids` arrays remain auxiliary/editor-facing metadata and are not a richer mixed-material runtime BSDF contract
    - hit-time payload resolution now consumes that richer metadata narrowly:
      - face-level base/substrate intent may modulate BSDF response after authored base-lane sampling
      - face-level overlay/environment intent may modulate BSDF response after authored overlay-lane sampling
      - face-level overlay intent now takes priority over the older coarse binding-wide `overlay_material_intent_kind`, which remains only as fallback
  - authored-texture manifest validation is now explicit instead of permissive:
    - bind only accepts explicitly allowed schema versions
    - schema `v5` manifests must provide a valid `emitted_output_kind`
    - `export_binding_kind` must be `SEPARATE_FACES`
    - supported authored-texture primitive kinds remain bounded to `PLANE` and `RECT_PRISM`
    - face-array loading is strict:
      - malformed entries fail the bind
      - duplicate face-role declarations fail the bind
      - unreadable or missing face image files fail the bind
    - base-lane completeness is enforced for the declared primitive kind
    - declared bounded overlay lanes must also be complete
    - invalid authored-texture binds now leave the object fully unbound instead of partially active
  - the authored-texture loader/runtime lane now also partially adopts shared `core_authored_texture >= 0.1.1`:
    - schema/version, binding/output/primitive vocabulary, face-role semantics, and manifest-contract validation now come from the shared core module
    - the cutover is intentionally narrow:
      - JSON parsing
      - image loading
      - invalid-binding UX
      - runtime-scene persistence policy
      remain app-local
    - current schema `v5` manifests now expect the strict shared lane shape:
      - `base_surfaces`
      - optional `overlay_surfaces`
      - no mixed legacy `surfaces` field in the current `v5` output path
    - `core_authored_texture >= 0.1.2` is now the actual runtime floor for this lane:
      - `FLATTENED_ONLY` manifests that still declare an overlay lane are rejected by the shared validator
      - runtime validation coverage now also explicitly rejects the mixed `schema v5` drift shape (`surfaces` plus `base_surfaces`)
      - semantic-net validation now also routes through the shared module
  - the authored-texture manifest reader now accepts optional semantic net metadata per face:
    - net layout kind
    - canonical net slot
    - orientation
    - ordered corner ids
    - ordered edge ids
    - adjacent face-role hints
    - manual layout offsets
  - semantic-net metadata is no longer best-effort:
    - plane faces now require:
      - `net_layout_kind = PLANE`
      - `net_slot = FRONT`
      - `corner_ids = [255,255,255,255]`
      - `edge_ids = [255,255,255,255]`
      - `adjacent_face_roles = [NONE,NONE,NONE,NONE]`
    - rect-prism faces now require:
      - `net_layout_kind = PRISM_CROSS`
      - `net_slot` matching the face role
      - orientation in `R0/R90/R180/R270`
      - four unique `corner_ids` in `0..7`
      - four unique `edge_ids` in `0..11`
      - four unique valid adjacent prism face roles that are neither `NONE` nor the face's own role
    - malformed semantic-net metadata now fails authored-texture bind instead of degrading silently
    - compatibility remains bounded:
      - legacy neutral adjacency aliases `SURFACE` and `UNSPECIFIED` still normalize to canonical `NONE`
  - that richer manifest metadata is now available through a bounded runtime face-metadata getter, while current face sampling still resolves by explicit face-role mapping
- Scene editor mode routing now has four top-level modes:
  - Path / Bézier
  - Objects
  - Camera
  - Material
- Material editor mode is the first focused object material lane:
  - focuses the current selected object or the most recently selected object
  - keeps the global transparent material preset as the Glass default seed
    while allowing object-local Glass transport overrides for transmission,
    IOR, absorption distance, and thin-walled behavior through the compact
    `Resp` pane; those overrides persist with the scene object and feed both
    Material preview and native `3D` material payload resolution
  - keeps the global Mirror material preset as the Mirror default seed while
    allowing object-local Mirror response overrides for reflectivity,
    roughness/sharpness, specular strength, and tint through the compact
    `Resp` pane; Mirror dominance/base attenuation are read back from the
    resolved payload, and override values feed both Material preview and native
    `3D` material payload resolution
  - the compact Material editor `Proof` pane now labels Mirror proof/readback
    state for default, tinted, rough, and illuminated Mirror objects; this is a
    request/readback affordance that names current coverage and missing proof
    packages, not a proof-generation launcher
  - shows an object-only focused viewport layer in 2D and retained native `3D` digest lanes
  - defaults native `3D` Material mode to an object-centered projector so the focused object orbits around its own center rather than its scene placement
  - retains the old scene-placement object-only projector path as an internal view mode for a later UI toggle
  - frames and wheel-zooms against the focused object's extents in object-centered native `3D` Material mode, with a much wider accumulated zoom range for close texture inspection and far-distance preview
  - renders the focused native `3D` object as filled projected triangles in Material mode, using a preview-safe capped version of the authored object color and drawing triangle separation lines
  - samples procedural material texture overlays directly in the flat Material preview, so texture type, strength, scale, U offset, and V offset are visible before path-traced rendering
  - previews v2 object stacks, including base patterns plus ordered rust/fog/grime/oil overlays, even when the legacy single `textureId` field is `None`
  - lets the base layer be toggled off in the layer list; the preview then draws a dim neutral substrate so overlay-only behavior can be inspected without changing the authored object color
  - keeps editor rendering bounded: no-texture focused objects use a fast solid fill path, while active rust/fog previews use capped block sampling instead of unbounded per-pixel draw-point emission
  - exposes a `Solid Faces` preview toggle that defaults on; the solid path uses opaque fill and editor-local depth buffering so rear triangles do not show through glass/fog/rust material previews
  - in Solid Faces mode, depth-checks triangle edge pixels so visible face diagonals render for per-triangle material inspection while rear triangle edges remain hidden
  - uses the native `3D` builder mesh as preview geometry truth, so planes resolve to `2` triangles and rectangular prisms resolve to `12`
  - can pick the nearest visible focused-object preview triangle from a Material canvas click and stores a volatile selected-triangle set for the current editor session
  - selects whole face groups by default in Material mode: plain click selects the face group under the cursor, and Shift-click toggles that face group
  - shows selected triangle count, selected face count, and selected face group ids in the Material left pane
  - renders selected faces with a depth-aware perimeter outline in the focused preview so the selected face texture remains visible
  - uses a compact Material pane summary and tighter texture controls so the `Face Groups` list owns more of the left pane
  - renders a compact bounded `Face Groups` list below the object-wide texture controls; the list inventories all focused-object face groups, shows selected triangles over total triangles per face, and clicking any row selects that whole face group as active
  - draws a scrollbar and routes pane wheel events to the group list when focused objects have more face groups than visible rows
  - keeps the group-list UI above the existing global editor buttons so Material-specific controls do not collide with shared `Add`, `Delete`, and `Select` actions
  - treats generated preview face groups as default texture islands: planes start as one two-triangle island and rectangular prisms start as six two-triangle islands
  - samples rust/fog preview textures from a cohesive face-space UV island across both triangles of a generated face, using a stable face-group seed so the texture does not restart at the diagonal split
  - lets active face groups override texture kind independently, so a generated face can be `None`, `Rust`, or `Fog` without changing the object-wide default or neighboring generated faces
  - routes strength, scale, Offset U, and Offset V sliders through the active face group when one is active, while preserving object-wide fallback controls when no group is active
  - routes the texture kind buttons through the active face group when one is active, while preserving object-wide texture kind controls when no group is active
  - object-default mode exposes the v2 layer stack immediately when no face is selected; layer rows support add, mute/enable, move up/down, delete, row selection, and row-level `On`/`Off` visibility toggles
  - now includes an object-wide `Authored Texture` section above the procedural layer stack; the section shows compact bound/unbound status, manifest basename plus face count when bound, and explicit `Pick/Replace Manifest` plus `Clear Binding` actions for the selected object
  - authored-texture bind state now survives the full selected-object workflow: bind in the Material editor, persist the runtime scene, reopen it later, and recover the same manifest path / binding mode / face-count summary for the selected object
  - the same selected-object workflow now also supports replacing one authored-texture manifest with another for the same object, persisting that replacement, clearing the binding later, and reopening back into an unbound state
  - active v2 base layers expose `Solid`, `Metal`, `Wood`, and `Brick` buttons in the current editor UI, while active v2 overlay layers expose `Rust`, `Fog`, `Grime`, and `Oil`
  - the active authored-texture follow-on lane in `drawing_program` now explicitly aligns its layer-role recipe to this runtime taxonomy instead of inventing a second label family:
    - role recipe:
      - `Base`
      - `Material Detail`
      - `Decal`
      - `Grime`
      - `Damage`
    - runtime intent families remain:
      - base/substrate:
        - `solid`
        - `metal`
        - `wood`
        - `brick`
        - `concrete`
        - `stone`
      - overlay/environment:
        - `rust`
        - `fog`
        - `grime`
        - `oil`
    - role and runtime intent are now deliberately separate, so later dual-lane authored layers can preserve cases like oily contamination without collapsing that intent into color-only paint
  - exposes compact texture parameter controls for active procedural overlays: pattern mode (`Default`, `Speck`, `Patch`, `Flow`), coverage, grain, edge softness, contrast, flow, color depth, and surface damage
  - placement controls remain sliders; secondary procedural parameters render as bounded knob cells with vertical drag and numeric readback
  - routes texture parameter controls through the active face group when one is active, while preserving object-wide parameter controls when no group is active
  - samples face-local texture overrides in the Material preview even when the object-wide texture kind is `None`
  - shows whether the active face is using object defaults or a volatile face override, and exposes `Reset Face` to clear the active override
  - exposes `Copy to Selected` when multiple face groups are selected; it copies the active face group's effective texture kind, placement, and parameter block to every other selected generated face group
  - persists object-wide procedural texture defaults and parameters plus generated face-group texture kind, placement, and parameters through ray-tracing runtime-scene `object_materials[].procedural_texture`
  - persists generated face-group texture kind, placement, and parameters for config-backed scenes through per-object `materialFacePlacements`
  - leaves group naming, custom group topology, and durable group controls for the next material-editor slices
- Native `3D` config persistence is now split cleanly from legacy `2D` state:
  - `integratorMode3D`
  - `temporalFrames3D`
  - `bounceDepth3D`
  - `rouletteThreshold3D`
  - environment light mode
  - ambient brightness / ambient-strength compatibility state
  - top-fill strength
  - Disney denoise toggle
  - runtime-scene and optional atmosphere-source paths
  - `meshAssetRoot` as a separate external runtime mesh sidecar root, distinct
    from scene input-root discovery
- Deep-render export now supports:
  - absolute start-frame selection
  - resume from highest existing saved frame
  - shared absolute-frame truth across output numbering and path sampling
  - a persisted, default-off `Async Render` mode for native tiled `3D` Deep
    Render. One immutable prepared-frame request is owned by a background job;
    matching-generation tile progress is retained and presented by the desktop
    thread, output advances only after verified frame commit, and close/Escape
    drains cancellation before request teardown
  - terminal observation performs a final progress-buffer drain before frame
    completion validation. This closes the worker/desktop interleaving where
    the final full-frame publication could arrive after the regular tile drain
    and otherwise leave completion inspecting the preceding partial tile
  - coalesced dirty-region presentation backed by a full-frame async buffer, so
    the desktop thread cannot lose unseen tile updates when workers publish
    faster than the display loop
  - a main-thread progress HUD lifecycle for start, tile/subpass progress,
    completed-frame promotion, cancellation, failure, and shutdown
  - a compatible completed-frame preview-history underlay before fresh tiles
    arrive; `Tile Preview` controls progressive pixel publication without
    suppressing numeric progress or the terminal full-frame result
  - conservative synchronous fallback when native tiled routing is unavailable
    or dynamic volume/water frame dependencies are selected
  - authored Bezier light/camera path sampling in native `3D` deep render even
    when an older saved config still carries the legacy `interactiveMode=true`
    bit; deep-render config load treats deep render as the authoritative
    authored-motion mode instead of freezing the light at the interactive seed
- Main-menu `Scene + Mode` is mode-aware:
  - legacy `Interactive Mode` remains available in `2D` mode for the quick
    mouse-driven light sandbox
  - native/compact `3D` mode hides the oversized interactive primary control,
    compresses `3D Render`, `Async Render`, `Bounce`, `Auto MP4`, and integrator controls, and
    gives the always-visible runtime scene list more vertical space
- Export/video workflow state:
  - `frameDir` remains frame export root
  - `videoOutputRoot` remains persisted runtime config state
  - menu exposes grouped Data I/O + batch actions
  - Data I/O + Batch now exposes a compact worker-export entry point:
    `Worker Package: Scene-only` plus `Export Queue`
  - Data I/O + Batch also includes a read-only scene-project summary row when
    the selected scene source is a runtime scene under a `scene_project.json`
    project root; it reports scene/runtime, authoring, mesh sidecar,
    PhysicsSim cache, PhysicsSim bundle, and RayTracing render-request
    presence without changing paths or export modes
  - the menu worker export action is intentionally narrow: it requires the
    selected scene source to be a runtime scene; project-backed scenes resolve
    the manifest's active request pointer (defaulting to
    `ray_tracing/render_request.json`) and create it on first export with
    portable simulation-frame start/count/stride state, while loose scenes and
    `RAY_TRACING_WORKER_RENDER_REQUEST` keep compatibility behavior
  - project render-request discovery and JSON-preserving writeback live in
    `src/app/scene_project_render_request.c`; unsafe project-relative traversal
    is rejected and explicit external requests are never written
  - the same writer now has a focused headless entrypoint,
    `scene_project_render_request_tool`, for deterministic project-owned
    start/count/stride persistence without opening the desktop menu
  - `tools/validate_scene_project.py` runs the shared project envelope plus
    LineDrawing, PhysicsSim, and RayTracing adapter checks; its content identity
    is relocation-stable and is embedded in project-backed worker manifests
  - the existing menu action still writes the original scene-only queue item;
    the headless export CLI also provides an explicit
    `scene-plus-physics-cache` mode for project-backed scenes
  - that project mode snapshots canonical project/authoring/runtime/object
    files, referenced mesh sidecars, the project render request, and only the
    VF3D/pack/water frames selected by `simulation_frames.start/count/stride`
  - portable project manifests keep the project-root directory contract; the
    live worker projection uses the same canonical `assets/vf3d/...` and
    `assets/physics/...` paths, while hashes and lineage preserve the source
    active-run identity and selection window
  - the renderer projection stays within the live preview profile's 16-file
    limit by excluding portable-only project metadata from inline payload files
    without removing it from the portable snapshot
  - the original S5 item rendered successfully but exposed a completed-result
    schema mismatch; S5-B corrected the bounded inline result contract
  - fresh job `r2bscene05` then reached terminal completion, imported four
    RayTracing outputs on the VPS, and reached Visualizer `batch_ready`
  - H1 now proves a production-generated LineDrawing mesh project can receive a
    three-frame PhysicsSim cache and RayTracing request, relocate unchanged,
    retain the same 16-file content hash, and pass local package preparation
  - `tools/scene_project_worker_receipt.py` now imports terminal worker evidence
    into `ray_tracing/runs/<render-run-id>/` as retained render intent, optional
    render summary, and a hash-locked `ray_tracing_worker_receipt_v1` lineage
    record; offline validation rejects changed files and path escape attempts
  - receipt import is RayTracing-owned and does not rewrite LineDrawing
    `scene_authoring.json` or PhysicsSim active-cache state; frame/video fetch
    remains a separate explicit operation
  - main-menu frame-resume state now lives in the switchable compact
    `Frame Resume` center module; it owns resume-existing, start-frame editing,
    and next-existing readback, while compact `Preview` and `Start` actions stay
    in the always-visible right-side `Runtime Route` stack
  - the global persistence footer now starts to the right of the full-height
    `Scene + Mode` pane, so `Exit w/o Saving`, `Restore Defaults`, and `Save`
    no longer compete with left-pane scene/volume controls
- Main-menu Renderer Controls now use a tabbed center panel:
  - `Lighting` owns environment mode, environment preset, background
    brightness auto/manual, ambient brightness, top-fill strength, direct-light
    intensity, and falloff controls
  - `Performance` owns tile renderer, tile preview, Disney denoise, upscale
    mode, and tile size
  - the right `Render Settings` slider panel now stays focused on global
    frame/render dimensions and sample/depth controls
- Scene-editor digest truth now preserves pickable guide-only helper overlays without promoting them into native `3D` render geometry.
- Headless agent rendering now has a Phase 4 request-driven CLI:
  - request schema: `ray_tracing_agent_render_request_v1`
  - command target: `make -C ray_tracing ray-tracing-render-headless`
  - preflight command: `ray_tracing_render_headless --request <request.json> --preflight`
  - frame export command: `ray_tracing_render_headless --request <request.json> --render`
  - summary schema: `ray_tracing_headless_summary_v1`
  - current scope: runtime-scene apply, optional VF3D source validation, optional PhysicsSim water-surface sidecar validation, native `3D` route readiness, prepared-frame validation, and BMP frame export under `<output.root>/frames/`
  - PhysicsSim `scene_bundle.json` handoff is covered by `test-ray-tracing-render-headless-volume-handoff`, which now uses a room-style LineDrawing emitter fixture (floor, wall planes, contrast prism, emitter prism), then runs PhysicsSim headless VF3D export and RayTracing BMP export into `ray_tracing/build/agent_runs/physics_trio/volume_handoff_image_export/`
  - PhysicsSim Water Basin `scene_bundle.json.water_source` handoff is covered by `test-ray-tracing-render-headless-water-surface-handoff`, which runs `physics_sim_headless --water-mode --save-volume-frames`, imports `water_manifest_v1.json`, appends the selected PhysicsSim Y-up heightfield as native `3D` water-surface triangles, remaps height `y` into RayTracing scene-up `z` for physically horizontal rendered water, and renders BMP frames into `ray_tracing/build/agent_runs/physics_trio/water_surface_handoff_image_export/`
  - volume handoff summaries now report VF3D channel/grid/density debug fields, including `volume_summary.density_non_zero_cell_count`
  - water-surface summaries now report `water_surface_source_found`, `water_surface_loaded`, `water_surface_mesh_attached`, selected first/last frame paths, requested/loaded frame indices, grid dimensions, wet/dry/solid column counts, surface min/max/average/slope, material IOR/absorption metadata, resolved RayTracing water payload fields, and appended triangle count
  - headless agent render requests support `volume.visible=false` as a surface-only water review mode: the configured volume source remains available for `scene_bundle.json.water_source` sidecar import, while the visible VF3D volume body is not attached; summaries then report `volume_visible=false`, `volume_attached=false`, `volume_summary_built=false`, and `water_surface_mesh_attached=true` when the native water mesh loads correctly
  - RayTracing resolves PhysicsSim `water_manifest_v1.material.absorption_rgb` as absorption coefficients, derives a Beer-Lambert `water_surface.payload.tint_rgb` transmittance color over `absorption_distance_m`, and applies a water material payload with IOR, transparency, solid-dielectric state, and the derived tint to the native `3D` material path
  - `test-ray-tracing-render-headless-water-basin-surface-review` runs the square-footprint PhysicsSim Water Basin, imports the final `water_surface` sidecar through `scene_bundle.json.water_source`, remaps it into the native Z-up render frame, and renders a broader single-frame transparent-water review BMP into `ray_tracing/build/agent_runs/physics_trio/water_basin_surface_review_single_frame/`
  - `test-ray-tracing-render-headless-water-moving-light-review` runs the WTR-5.4 headless sequence proof: PhysicsSim exports a warmed/rippled Water Basin, RayTracing renders four consecutive transparent-water frames (`0008..0011`) with an authored moving light path, and the test verifies both water height evolution and measurable frame-to-frame image deltas under `ray_tracing/build/agent_runs/physics_trio/water_moving_light_review/`
  - `test-ray-tracing-render-headless-water-long-motion-review` runs the WTR-5.5 long-motion sparse-frame proof: PhysicsSim exports `201` Water Basin frames with `4` sim steps per frame, samples frames `40, 80, 120, 160, 200`, and renders full RayTracing basin BMP frames plus a contact sheet from `scene_bundle.json.water_source` under `ray_tracing/build/agent_runs/physics_trio/water_long_motion_review/`; this is the readable long-time-separation proof before WTR-6, while full-length video/output throughput remains later work
  - `test-ray-tracing-render-headless-water-object-coupling-review` runs the WTR-6 object-water proof: PhysicsSim exports a `water_pool_submerged_solid` Water Basin, RayTracing renders full basin frames `0008`, `0018`, and `0027` from `scene_bundle.json.water_source` with a visible block object, verifies object audit hits, water mesh attachment, secondary water hits, and frame deltas, and writes BMP frames plus `water_object_coupling_review.mp4` under `ray_tracing/build/agent_runs/physics_trio/water_object_coupling_review/`
  - `test-ray-tracing-render-headless-water-object-coupling-long-review` adds the WTR-6.4 long-review path. Its default `smoke` profile proves warm-up plus stride-sampled object-water rendering; `WTR6_LONG_PROFILE=full` is the intended expensive review profile with `200` warm-up PhysicsSim frames, `100` rendered RayTracing frames, stride `5`, selected water frames `200..695`, and a looped overhead light path. The full profile is operator-invoked and is not part of routine smoke.
  - WTR-6.5 direct-light smoothed-wake preview passed with the current
    toolchain-built headless renderer under
    `ray_tracing/build/agent_runs/physics_trio/water_object_coupling_wtr65_direct_light_preview/`;
    the run rendered selected frames `12, 16, 20, 24, 28` at `320x240`,
    temporal-1/direct-light, verified stable block primary hits,
    transparent-water secondary hits, nonzero image deltas, `776`
    displacement samples, and zero capped displacement samples, and wrote
    `ray_tracing/frames/water_object_coupling_long_review.mp4`.
  - WTR-6.5 short Disney-v2 temporal-2 comparison also passed with a matched
    direct-light baseline under
    `ray_tracing/build/agent_runs/physics_trio/water_object_coupling_wtr65_direct_light_short_compare/`
    and
    `ray_tracing/build/agent_runs/physics_trio/water_object_coupling_wtr65_disney_v2_t2_short_compare/`;
    both used selected frames `12, 18, 24` at `240x180` with `0.035 m`
    review ripples. Disney-v2 summaries reported `integrator_3d: disney_v2`
    and `render.temporal_frames: 2`; the comparison summary is
    `ray_tracing/build/agent_runs/physics_trio/water_object_coupling_wtr65_disney_v2_t2_short_comparison_summary.json`.
  - WTR-6.6 now has a dry-run cache-first preview-matrix planner:
    `ray_tracing/tools/wtr66_preview_matrix_planner.py`. The planner writes a
    planned PhysicsSim cache manifest, selected-frame lists, render request
    JSONs, variant summaries, and a matrix summary under
    `ray_tracing/build/agent_runs/physics_trio/wtr66_preview_matrix_dry_run/`
    without launching PhysicsSim or RayTracing. The gate
    `test-ray-tracing-wtr66-preview-matrix-planner-dry-run` proves the default
    direct-light and Disney-v2 temporal-2 variants reuse the same planned
    `scene_bundle.json` cache path.
  - WTR-6.6B locally validates that cache-first plan through the detached job
    runner: `test-ray-tracing-wtr66-preview-matrix-local-job-runner` executes
    one `120`-frame PhysicsSim cache, submits direct-light and Disney-v2
    temporal-2 variants over frames `12, 18, 24`, and writes
    `ray_tracing/build/agent_runs/physics_trio/wtr66_preview_matrix_local_job_runner/local_job_runner_execution_summary.json`.
    The readback checks completed jobs, rendered frames, requested integrator
    and temporal-frame values, water mesh attachment, loaded water frame
    indices, nonzero block primary hits, and nonzero secondary hits. The gate
    prefers the current clang job-runner binary before legacy `build/<arch>`
    paths to avoid stale-binary ambiguity.
  - WTR-6.7C worker-backed external-cache consumption now has a repaired
    Linux PC RayTracing package boundary: `ray_tracing_headless_worker@0.4.13`
    is the current selected-frame worker package, nonzero render starts retain
    output names such as `frame_0120.bmp`, and VF3D plus
    `water_manifest_v1.json` imports resolve exact manifest `frame_index`
    entries before falling back to legacy array-position clamping. The proof
    `ray-tracing--wtr67c-cache-direct-probe--20260624T173200Z--wtr67crt05`
    loaded VF3D `frame_000120.vf3d` and water sidecar
    `water_surface_000120.json` for RayTracing frame `120`. This is a cache
    addressing/package-readiness proof only; visible moving-water quality
    still depends on PhysicsSim cache excitation and must be checked through
    water-sidecar temporal height diagnostics before longer RayTracing runs.
  - local WTR-6.4 artifact review also proved a corrected `100`-frame
    Disney-v2 temporal-2 slow-light render from the existing high-quality
    PhysicsSim VF3D cache under
    `ray_tracing/build/agent_runs/physics_trio/water_object_coupling_hq_local_64/ray_tracing_disney_v2_local_t2_100f_slowlight_corrected/`;
    all `100` summaries reported `integrator_3d: disney_v2`, native `3D`,
    volume attached, and water surface mesh attached. The sibling
    `ray_tracing_disney_v2_local_t2_100f_slowlight/` root is preserved as an
    actual direct-light artifact because it used a stale May binary.
  - generic runtime-scene light/camera seeds from `transform.position` are promoted into the native `3D` route, matching LineDrawing-generated scene shape
  - runtime-scene camera seeds now also accept authored orientation fields (`yaw` / `rotation_z` / `transform.rotation.z`, plus optional pitch fields), and when no camera orientation is authored the native `3D` render auto-aims the seeded camera toward the built scene center so headless runtime-scene exports do not fall into all-black horizontal views
  - authored moving-camera scenes now also accept `extensions.ray_tracing.authoring.camera_focus_target = { x, y, z }`; when present, headless runtime-scene sampling preserves authored camera-path translation/depth motion but recomputes yaw/pitch toward that focus target each sample, which is safer than hand-authoring moving camera orientation curves
  - render summaries now also report render-visibility truth through `render_stats.hit_pixels`, `render_stats.visible_pixels`, `render_stats.nonzero_pixels`, `render_stats.max_radiance`, and `render_stats.max_rgb`
  - render summaries now also expose `object_audit`, which reports per-object runtime-slot presence, built primitive/triangle counts, and primary camera-ray hit pixels for headless diagnosis
  - headless requests now accept additive inspection-only render tuning fields: `preset`, `camera_zoom`, `camera_position`, `camera_look_at`, `environment_light_mode`, `ambient_strength`, `top_fill_strength`, `environment_brightness`, `light_intensity`, `light_radius`, `forward_decay`, `volume_density_scale`, `volume_density_gamma`, `volume_scatter_gain`, `caustic_volume_scatter_gain`, `volume_caustic_scatter_gain`, `volume_absorption_gain`, `volume_opacity_clamp`, `volume_step_scale`, `secondary_diffuse_samples_3d`, `transmission_samples_3d`, `volume_tint`, and `volume_albedo`
  - headless `volume.debug_overlay=true` now renders direct scene-camera density contribution instead of only carrying a summary flag; it uses the same volume source, camera, surface clipping, density remap, step scale, and albedo/tint path, but bypasses light-dependent single scattering so sparse smoke structure can be diagnosed in-scene
  - preferred environment-light headless contract is:
    - `environment_light_mode = off|top_fill|ambient`
    - `ambient_strength` for the ambient surface-fill amount (`0.0..1.0`)
    - `top_fill_strength` for the top-fill lane (`0.0..20.0`)
  - runtime mesh asset instances are now part of the native `3D` headless path:
    - optional runtime per-vertex normals are transported into native triangles;
      hits retain geometric `Ng` for offsets/sidedness and barycentrically
      interpolated shading `Ns` for mirror, metal, and BSDF evaluation
    - position-only assets remain compatible through `Ns = Ng`, non-uniform
      instance scale uses the inverse transpose, and
      `RAY_TRACING_MESH_SHADING_MODE=flat` restores face-normal shading for
      comparison
    - direct-light and perfect-specular evaluation constrain smooth shading
      normals against geometric `Ng` only when needed. Perfect mirror rays use
      the minimum deterministic `Ns`-toward-`Ng` blend that keeps the outgoing
      direction in the real triangle hemisphere, while ray offsets and
      visibility remain geometric-normal authoritative
    - desktop/runtime configuration persists an imported-mesh normal default:
      `flat`, `smooth`, or `crease-aware`; the default is crease-aware at
      `60` degrees and the `Scene + Mode` menu exposes it separately from the
      native `3D` framebuffer upscale selector
    - this menu setting is an authoring default for the next STL/runtime-sidecar
      compile only. It deliberately does not mutate, invalidate, or reload an
      already compiled sidecar; selected-asset recompilation remains a future
      explicit workflow
    - runtime scenes may reference `mesh_asset_instance` objects through
      `geometry_ref.kind = "mesh_asset"`
    - file-backed assets are resolved beside the runtime scene from
      `assets/mesh_assets/<asset_id>.runtime.json` or
      `mesh_assets/<asset_id>.runtime.json`
    - desktop/runtime config also persists a separate `meshAssetRoot` value for
      moved or external sidecar libraries; the loader checks that root before
      falling back to input-root based discovery, and the menu exposes it as
      `Mesh Root` independently from the scene `Input Root`
    - the loader retains shared `mesh_asset_runtime_v1` documents, object ids,
      transforms, and scene object indices for material lookup
    - the native `3D` builder appends runtime mesh triangles into the same
      triangle scene used by primitive geometry
    - RayTracing accepts both runtime material shapes:
      `materials[].material_id` plus `albedo`, and LineDrawing/generated
      `materials[].id` plus `base_color`
    - imported STL geometry should enter RayTracing through the authored
      imported-mesh -> `mesh_asset_runtime_v1` sidecar flow, then appear in
      scenes as a normal `mesh_asset_instance`
    - object ids and scene object indices are preserved across this conversion
      so authored material settings can resolve onto the generated runtime mesh
      triangles at hit time
    - `extensions.ray_tracing.authoring.object_materials[*]` is the current
      object-wide authoring lane for imported mesh color/material overrides;
      the concrete `SceneObject` color, reflectivity, and roughness values are
      authoritative after preset assignment
    - default native `3D` first-hit tracing uses the prepared `tlas_blas`
      route for suitable static runtime mesh assets, while explicit
      `flattened_bvh` remains available as a compatibility/debug route
    - `make -C ray_tracing
      test-ray-tracing-render-headless-tlas-blas-repeated-instance-stress`
      verifies repeated static mesh instances through the default `tlas_blas`
      route and writes routine reports under
      `ray_tracing/build/agent_runs/ray_tracing/tlas_blas_repeated_instance_stress/`
    - dynamic water surfaces, deforming meshes, generated runtime geometry, and
      mesh-emissive internal sampling are not treated as static BLAS cache
      entries; they require a separate acceleration policy for frame/topology
      invalidation, refit, rebuild, and flattened fallback behavior
  - runtime mesh acceleration is active for this path:
    - native `3D` first-hit tracing defaults to prepared TLAS/BLAS for suitable
      static runtime mesh assets
    - flattened median-split scene BVH remains the explicit compatibility route
      and fallback for unsupported, unready, no-BVH, or stack-overflow cases
    - pure `tlas_blas` bridge-scene construction skips the flattened scene BVH
      build; explicit `flattened_bvh`, parity/debug routes, and fallback-capable
      routes still build the flattened compatibility BVH. For rollback/parity
      checks, set `RAY_TRACING_NATIVE3D_DISABLE_DEFAULT_TLAS_BVH_SKIP=1`.
    - retained runtime mesh asset sets record scene and sidecar file stamps, so
      runtime-scene preflight can reuse the just-loaded mesh documents when all
      stamps still match and can fall back to normal validation when any file
      changes
    - prepared TLAS state records a bounded geometry signature in addition to
      primitive and triangle counts; copied prepared scenes can rebind and
      trace through TLAS when their geometry is identical, while sampled
      same-count geometry drift is rejected with an explicit bind diagnostic
      instead of silently tracing with stale TLAS identity
    - runtime mesh asset loading now has a RayTracing-local persistent document
      pack cache for cold-process startup: cache files are derived from
      `mesh_asset_runtime_v1` sidecars, keyed by source path/size/mtime plus
      schema/host metadata, loaded into the same `CoreMeshAssetRuntimeDocument`
      contract as JSON, and ignored/replaced on stale, corrupt, partial, or
      incompatible reads. Operators can set
      `RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE` to `read_write`,
      `read_only`, `refresh`, or `off`, and can override the temp-root based
      cache location with `RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT`.
    - BLAS/TLAS route counters and flattened BVH build/traversal metrics are
      emitted in render summaries
    - static file-backed runtime mesh BLAS preparation now has a
      RayTracing-local persistent acceleration cache for cold-process startup:
      cache files store deterministic local runtime triangles plus mesh-local
      BVH nodes/indices, are keyed by source sidecar stamp/checksum plus
      renderer acceleration schema/build/layout/policy metadata, and are loaded
      only after the same-process BLAS cache misses. TLAS instance arrays,
      transforms, prepared-scene bind state, dynamic/deforming/generated
      geometry, mesh-emissive sampler state, and release-packaged prebuilt
      caches remain excluded.
    - persistent acceleration cache reads/writes reuse
      `RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE` (`read_write`,
      `read_only`, `refresh`, `off`) and use
      `RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT` as the preferred cache root,
      with `RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT` retained as a
      compatibility fallback.
    - headless summaries include `startup_load_timing_matrix`, which breaks
      native prepare/startup cost into named stages such as sidecar path
      resolution, runtime mesh document load/parse, runtime mesh document pack
      read/write, mesh document copy, mesh instance expansion, flattened
      triangle append/BVH build, mesh-local BLAS build, mesh-local persistent
      BLAS/BVH cache read/write, TLAS build/bind, dynamic water cache store/BVH
      build, and unaccounted prepare/runtime init
    - headless mesh-asset timing summaries report the selected persistent
      document-cache mode and refresh count so cache-controlled runs can be
      compared without guessing process environment
    - current render-cost defaults and diagnostics are documented in
      `docs/headless_agent_render_cli.md`: Disney v2 reflected-transmission
      first-subpass no-hit reuse is default-on with rollback
      `RAY_TRACING_DISNEY_V2_REFLECTED_FIRST_SUBPASS_NO_HIT_REUSE_PROBE=0`,
      while `RAY_TRACING_NATIVE_3D_TEMPORAL_RISK_EARLY_STOP=1`,
      `RAY_TRACING_NATIVE_3D_TEMPORAL_BUDGET_HEATMAP=1`,
      `RAY_TRACING_DIRECT_LIGHT_CLEAR_VISIBLE_DECISION_SAMPLE_PROBE=1`,
      `RAY_TRACING_RENDER_TRACE_COST_LEDGER=1`, and
      `RAY_TRACING_FRAME_DATAFLOW_STATE_LEDGER=1` remain opt-in headless proof
      or diagnostic envs. The R4 textured-glass operator proof did not promote
      temporal risk early-stop to a default.
    - prepared acceleration summaries report
      `blas_persistent_cache_hits`, misses, writes, invalidations, refreshes,
      read time, and write time separately from the existing in-process BLAS
      cache counters.
    - headless summaries also expose `dynamic_geometry_acceleration`, which
      classifies geometry into the current acceleration policy: static runtime
      mesh assets use `static_blas_tlas`; PhysicsSim water surfaces are
      classified by frame-stamp changes and first/last topology stability into
      static flattened, `dynamic_flattened_refit_candidate_per_frame`,
      `dynamic_flattened_rebuild_per_frame`, or flattened fallback policy;
      mesh-emissive internals use `sampler_cache_not_blas_tlas` when present;
      generated runtime meshes are static only after resolving as file-backed
      runtime sidecars; deforming meshes remain pending a dynamic acceleration
      contract
    - headless summaries also expose `dynamic_water_acceleration_cache`, which
      records the current water lifecycle owner diagnostics: observed frames,
      rebuild/reuse/refit/fallback counts, last status, and cached topology
      stamps. The owner also stores cached water triangle geometry plus a
      water-local BVH and reports geometry-cache readiness, store counts, store
      failures, and BVH node/leaf counts. The central scene acceleration
      callback now tests that cached water-local BVH for first-hit tracing and
      reports water route calls, hits, misses, errors, and unavailable states.
      Static TLAS fallback cleanup for copied dynamic scenes remains a separate
      follow-up from water-cache functionality.
    - prepared static runtime mesh geometry/BVH can be reused across
      multi-frame renders when the mesh scene is unchanged
  - deterministic runtime mesh proof assets currently include sphere fixtures
    from `asset_sphere_8x4` through `asset_sphere_128x64`; the `64x32`
    sphere is the current high-fidelity visual proof tier used for glossy
    moving-light review
  - LineDrawing runtime mesh scene-export parity is covered by
    `test-ray-tracing-render-headless-line-drawing-mesh-asset`:
    - fixture:
      `tests/fixtures/line_drawing_mesh_asset_high_quality/scene_runtime.json`
    - the mesh object uses LineDrawing's `mesh_asset_instance` object shape and
      a relative `extensions.line_drawing.runtime_mesh_path`
    - the headless proof renders `asset_sphere_128x64` as `16128` mesh
      triangles, with `16130` total scene triangles in the BVH after the floor
      primitive is included
  - The RayTracing scene editor retained 3D viewport now consumes the retained
    runtime mesh asset set for editor preview:
    - `PreviewRetainedSceneBuildLineSegments(...)` samples runtime mesh
      triangle edges after applying the same instance scale, rotation, and
      translation used by the native `3D` builder
    - `SceneEditorDigestOverlayResolveExtents(...)` includes loaded mesh
      vertices, so editor fit/zoom frames complex mesh assets instead of only
      primitive floors, prisms, bounds, or construction planes
    - current editor preview is a sampled connection-edge view, not the final
      LineDrawing feature-edge extractor; dense mesh readability is improved by
      a second camera-aware silhouette overlay that classifies loaded mesh edges
      by adjacent front/back-facing triangles for the active editor camera
    - the camera-aware silhouette overlay is intentionally limited to
      moderate mesh sizes; very large runtime meshes such as the external
      skull proof (`171246` triangles in the current BodyParts3D sidecar) keep
      the bounded sampled-edge preview but skip per-frame silhouette edge
      sorting/allocation so the editor can load and navigate the scene
    - menu scene-source discovery and row selection no longer preflight/apply
      runtime scenes on the click path; `scene_runtime.json` discovery is
      filename/path based and validation remains at apply/render boundaries
    - scene-editor session startup applies runtime-scene authoring state
      through `runtime_scene_bridge_apply_file_defer_mesh_assets(...)`; this
      editor path loads mesh sidecars up to the preview byte budget so low-poly
      runtime assets such as platforms appear in the retained preview, while
      oversized sidecars are skipped before JSON parse to preserve editor
      responsiveness
    - runtime-scene editor Apply/Save writes the RayTracing authoring overlay
      and then rehydrates the editor through the same preview-limited deferred
      mesh path, so saving a skull-scale scene does not synchronously full-load
      or parse over-budget mesh sidecars in the editor process
    - the runtime-scene editor now retains the complete JSON document beside the
      reduced renderer state, maps selected rows through stable object IDs, and
      publishes through one exact-base checked, advisory-locked, atomic save;
      unknown extensions survive supported edits and external byte drift rejects
      a stale save instead of overwriting it
    - Object mode now exposes a compact document inspector for XYZ position,
      degree rotation, positive per-axis scale, rename, duplicate/remove,
      material preset assignment, bounded undo/redo, meter or millimeter STL
      intake, and inherit/flat/smooth/crease shading with a validated angle
    - managed STL jobs compile into a validated same-directory candidate while
      the active scene remains unchanged; the document owner accepts only the
      expected revision and commits the result through the same save path
    - document mutation input is deferred while a render or managed operation
      owns mutable state; source/headless tests cover fresh reopen/render and
      relocation, while hands-on isolated-app acceptance remains pending
    - the object-mode left pane now reports the current scene-object list plus
      the retained loaded mesh-preview instance count; object rows distinguish
      loaded mesh sidecars, over-budget skipped mesh sidecars, and primitive
      scene objects such as planes, and rows can be clicked to select the
      matching scene object
    - for mixed skull/platform scenes, the retained loader still records the
      skull as over budget, but the editor-only LOD store recovers it without
      retaining the 17.9 MiB source document; the object pane reports both mesh
      instances in `Mesh Preview`, labels the skull `mesh preview ... LOD from
      17.9 MB`, labels a bounds-only object `mesh bounds ... AABB fallback`,
      and leaves a file with neither valid geometry nor authoritative bounds
      labeled `mesh skipped`
    - loaded mesh preview edges now use a dedicated high-contrast editor
      diagnostic color and append a mesh-local bounds outline, so small
      default-material meshes such as the platform do not visually blend into
      the white plane primitive or the blue scene extents box
    - in 3D runtime-scene authoring, the object pane hides legacy
      Circle/Square/Polygon preset controls and keeps the space focused on
      scene inspection plus material/asset panels
    - the normal render/headless path still uses
      `runtime_scene_bridge_apply_file(...)` and loads full mesh assets
    - runtime mesh preview logic is now isolated in
      `src/app/preview_retained_scene_mesh.c`; the retained renderer stays
      focused on primitive retained lines, projection/drawing, orchestration,
      and light markers
    - the next parity boundary is converging the silhouette overlay with
      LineDrawing's authored feature-edge selection
  - imported mesh visual proof now flows from LineDrawing's imported STL
    harness into RayTracing through the same runtime mesh loader and native
    `3D` builder; the richer deterministic stepped-column fixture is the
    current non-tetrahedron baseline
  - external STL visual proof now includes a downloaded skull converted into a
    file-backed runtime mesh sidecar and rendered through the native `3D` path:
    - upright/glossy and corrected visible-blue skull proof runs have been
      published to the CodeWork visualizer
    - the corrected blue proof confirmed authored object material values with
      `packed_color = 3041023`, `reflectivity = 0.25`, and `roughness = 0.34`
      on a `31016` triangle imported skull mesh
    - the earlier blue spiral proof is retained as provenance but superseded as
      a material-color proof because it still read visually white
  - packed runtime mesh payload support exists as a measured RayTracing-local
    codec path, but JSON-backed `mesh_asset_runtime_v1` sidecars remain the
    production scene contract
  - worker-backed mesh renders can request native MP4 output through
    `output.video.enabled/path/fps`; Linux MP4 encoding falls back across
    available ffmpeg encoders instead of depending on `libx264`
  - live visualizer publication has proven both:
    - low-poly moving-light mesh-sphere runs through the normal worker publish
      flow
    - recovered high-fidelity `asset_sphere_64x32` glossy output manually
      published after a Linux PC upload-timeout failure
    - `environment_brightness` remains the lower-level compatibility override
      for the legacy `0..255` brightness state
  - runtime-scene authoring environment persistence now carries:
    - `light_mode`
    - `ambient_strength`
    - legacy-compatible `ambient_brightness`
    - `top_fill_strength`
  - the shipped `glass_preview` inspection preset defaults to `emission_transparency` plus a bounded low-cost preview budget (`secondary_diffuse_samples_3d = 8`, `transmission_samples_3d = 4`) unless explicit request fields replace those values
  - the shipped `glass_review` inspection preset defaults to `emission_transparency` plus a slower review budget (`secondary_diffuse_samples_3d = 24`, `transmission_samples_3d = 12`) unless explicit request fields replace those values
  - runtime-scene apply now skips authoring helper objects (`point_set`, `curve_path`, `edge_set`) when populating live render object slots, so helper records do not crowd out later renderable primitives such as thin transparent review slabs
  - the current volume-handoff smoke now uses an explicit oblique camera rig (`camera_zoom=0.95`, `camera_position=(-3.8,-7.2,2.2)`, `camera_look_at=(-0.2,0.8,1.2)`) plus moderated lighting/scatter (`light_intensity=2.6`, `light_radius=0.10`, `forward_decay=220.0`, `volume_density_scale=0.35`, `volume_density_gamma=0.65`, `volume_scatter_gain=3.0`, `volume_absorption_gain=0.15`, `volume_opacity_clamp=0.70`, `volume_step_scale=1.0`) and a near-white inspection albedo (`volume_albedo=(0.92,0.91,0.88)`) so the room, emitter prism, and plume region read as a side-view `3D` scene instead of an overhead floor patch
  - volume material remap overrides are read back in headless summaries and reinterpret the same VF3D scalar cache by separating density curve, scatter, absorption, albedo, and opacity clamp; defaults preserve the previous direct-density render behavior
  - volume summaries now also read back `debug_overlay_enabled`, and frame-selection inspection stamps request-side `affects_lighting` / `debug_overlay` flags onto the inspected attachment before summary generation so preflight and render summaries match request intent
  - runtime VF3D density reconstruction is now trilinear instead of nearest-cell lookup, reducing block-edge artifacting in headless and runtime volume shading
  - native `3D` direct-light renders now honor `temporalFrames3D` / `render.temporal_frames`; the old forced-single-subpass path is gone
  - headless render requests now support `render.denoise_enabled` as a
    detached-run override, and summaries serialize `denoise.*` plus
    `render_stats.denoise_*` counters for Disney-v2 visual-matrix comparisons
  - detached local supervision now has a first RayTracing adapter through `make -C ray_tracing ray-tracing-job-runner`, with `submit`, `status`, and `cancel` commands that stage canonicalized absolute-path request files into `build/agent_runs/jobs/<job_id>/`, then supervise `ray_tracing_render_headless` through `job_status.json`, `render_progress.json`, `stdout.log`, `stderr.log`, `pid.txt`, and `result_summary.json`; detached path policy requires absolute existing `--jobs-root` overrides, safe one-segment job ids, and absolute non-root direct request `output.root` paths while bundle artifacts remain job-local under `<job_root>/output/artifacts`
  - the first trio detached chain adapter now routes into that runner through
    `bin/run_trio_detached_job_chain.sh`, which waits on detached PhysicsSim
    completion and auto-submits the RayTracing child once the exported
    `scene_bundle.json` exists
  - `test-ray-tracing-job-runner-smoke` proves one detached `diffuse_bounce` render can complete from file-backed status alone without holding a live PTY
  - detached Phase 2 truth now adds explicit submit policies (`fail_if_exists`, `overwrite`, `resume`), truthful `job_status.json` timing/frame fields, state/stage reconciliation on `status`, and contiguous-frame resume for already-rendered prefix frames via a staged `sampling` window that preserves normalized-time sampling
  - Tier A durable recovery hardens that prefix contract: each completed BMP is
    exported to a same-directory temporary path, structurally validated,
    durably synced, and atomically renamed before it counts as recovery
    evidence; canonical request, job status, progress, envelope, report, and
    completion metadata use the same durable-publication boundary
  - resume discovery now scans for a structurally valid contiguous frame
    prefix rather than filename presence alone; corrupt frames and
    noncontiguous later frames fail closed, while a fully valid requested range
    reports that there is nothing left to resume
  - when a recorded local worker PID is no longer alive and no valid completion
    summary exists, status reconciliation reports `state=interrupted` with
    `stage=resumable` or `stage=recovery_required`, plus
    `durable_frames_completed`, `resume_from_frame`, and `resume_available`
  - Tier A recovery remains frame-granular and operator-directed: it does not
    restore an in-progress frame, automatically restart jobs, reconcile remote
    leases, or independently distribute worker binaries
  - Phase B adds RayTracing worker protocol version `1`: the detached runner
    now negotiates a spawned `ray_tracing_worker_runtime`, binds SHA-256
    identities for the canonical request and renderer executable, and exchanges
    durable request, capability, progress, dirty-region, cancellation,
    checkpoint-reference, completion, and interruption messages
  - protocol events are immutable sequence-named files under
    `worker_events/`; the client also persists `worker_capabilities.json`,
    `worker_request.json`, and `worker_client_state.json`, while cancellation
    first publishes `worker_cancel.json` before signaling the worker
  - negotiation is fail closed: future versions, missing capabilities,
    malformed messages, request tampering, or a changed renderer digest are
    rejected rather than silently using another execution path
  - exact fixture output matches the explicit direct fallback byte-for-byte;
    completion diagnostics and timing schema also match, cancellation is
    durable, and forced worker-process death returns through the existing
    `interrupted` plus `resumable`/`recovery_required` state model
  - `RAY_TRACING_WORKER_PROTOCOL_MODE=direct` preserves the legacy spawned
    renderer path; synchronous and desktop in-process rendering remain
    available, and desktop default adoption is intentionally not part of Phase
    B
  - the Linux worker package source includes the runtime entrypoint and
    `ray-tracing-worker-protocol-v1` and
    `ray-tracing-recovery-fence-v1` capabilities, but no package,
    installation, Registry, fleet, or independent-release action has occurred
  - the stable protocol contract is documented in
    `docs/worker_protocol_v1.md`
  - Phase D advances checkpoint recovery to schema `2` at quiescent native
    `3D` tile-batch boundaries inside a temporal subpass. Detached
    multi-subpass jobs write monotonic immutable generations under
    `<output.root>/checkpoints/frame_NNNN/`, then durably replace a small
    newest/previous `current.json` pointer before pruning to two generations
  - each generation binds normalized request, scene, resolved-asset,
    worker-runtime, renderer-binary, and sampling identities plus dimensions,
    tile layout, integrator, subpass count, radiance/sample accumulation, and
    adaptive-sampling state. Prepared frames and acceleration structures are
    rebuilt rather than serialized
  - resume scans compatible generations newest to oldest, so a corrupt newest
    generation falls back to the prior complete boundary. A worker
    `checkpoint_reference` event carries the immutable path and SHA-256 without
    granting automatic restart or fleet lease authority
  - injected termination before write, during temporary write, after file
    sync, after rename, and before directory sync selects only a previous or
    new complete generation; resumed output remains byte-identical in
    `test-ray-tracing-tile-batch-checkpoint-phase-d`
  - the schema-2 contract is documented in
    `docs/temporal_subpass_checkpoints.md`
  - Phase E adds non-executing boot/invocation reconciliation across persistent
    job roots. Interrupted jobs emit
    `ray_tracing_recovery_descriptor.json`, binding the original request and
    exact completed-frame, tile-batch, or empty-prefix recovery anchor digests
  - fleet resume remains manual and fails closed without a coordinator-issued
    token bound to source job, worker, lease, request/checkpoint digests, expiry,
    and monotonically increasing output generation. Token consumption is
    durable and create-only
  - authorized recovery installs an output-generation fence in the worker and
    renderer environment. Every durable rename revalidates that fence, while
    the worker supervisor stops the renderer when ownership is revoked or
    superseded
  - the VPS coordinator source now projects `interrupted`, `resumable`, and
    `recovery_required`, issues one-use manual tokens, and rejects stale-holder,
    duplicate-host, digest-drift, replay, and reassigned-generation updates.
    The managed `system-dashboard-api` process was restarted after the validated
    source writes and post-restart process/hash readback plus the recovery
    authority probe pass. Automatic resume remains disabled
  - worker runtime `0.5.0` retains protocol version `1` and checkpoint schema
    `2..2`, adding the recovery-fence capability and portable authority fields
  - Phase F makes worker release identity independent: root `WORKER_VERSION`
    owns `ray_tracing_headless_worker` artifacts and runtime capabilities,
    while root `VERSION` continues to own the desktop/source package line
  - desktop/worker compatibility no longer means equal package versions. The
    client requires protocol `1`, checkpoint-schema overlap with `2..2`, the
    complete capability bit set, and an exact renderer digest; mismatch fails
    closed
  - both Linux worker manifests now project worker version, source app version,
    protocol/checkpoint compatibility, platform, and capabilities. The package
    basename and manifest `version` use `WORKER_VERSION`
  - read-only `versionctl worker-status` and `worker-plan` preserve the current
    `0.10.0` worker package as legacy app-coupled history and plan a new
    immutable independent worker release; existing bytes are never relabeled
  - selected-surface completion requires package-catalog, every selected-host
    distribution and installed-runtime receipt, the coordinator-facing
    worker-submission Registry receipt, and the Production Registry
    worker-current compare-and-swap. Desktop packaging and cleanup remain
    separate authorities
  - detached live-job supervision now also refreshes `job_status.json` directly
    on render-stage transitions (`loading_scene`, `preflight_ready`,
    `rendering_frame`, `writing_frame`, `completed`, `failed`) instead of only
    relying on `render_progress.json`; this makes thread-heartbeat follow-ups
    and direct file inspection trustworthy without a live PTY
  - detached live-job supervision now also surfaces temporal-subpass progress
    through `temporal_subpasses_started`, `temporal_subpasses_completed`,
    `temporal_subpasses_total`, and `progress_ratio` in both
    `render_progress.json` and `job_status.json`, so a single expensive frame
    can show real progress while still inside `rendering_frame`
  - detached live-job supervision now also surfaces tile/time progress through
    `completed_tiles_in_subpass`, `total_tiles_in_subpass`,
    `elapsed_seconds`, and `estimated_remaining_seconds`, so remote worker
    readers can report active progress inside one long temporal subpass
  - detached live-job supervision now distinguishes "entered current subpass"
    from "committed current subpass"; a status like `started=6`,
    `completed=5`, `total=6` is now explicitly "final subpass active", not an
    implied failed render
  - detached status reconciliation now also emits a non-destructive `stalled`
    state when a process remains alive but `updated_at_utc` does not move for
    15 minutes; resumed progress can move that state back to `running`
  - `make -C ray_tracing ray-tracing-material-preview-headless` now ships a
    non-raytraced material swatch/contact-sheet lane that evaluates the same
    object-level material + procedural texture stack as runtime shading, but
    writes deterministic BMP previews and optional JSON summaries without
    running native `3D` integrators
  - material preview requests now support a sheet-level `background_color`
    (`0xRRGGBB`) plus per-variant synthetic `preview_overlay` blocks for fast
    grime/oil sweeps without rewriting the authored scene stack
  - `ray_tracing/tools/publish_material_preview_set.sh` now publishes one
    generated request into `ray_tracing/docs/material_preview_sets/<set_id>/`
    with redacted `request.json`, `preview.bmp`, optional `preview.png`,
    redacted `summary.json`, and an `index.md` that records left-to-right /
    top-to-bottom variant order
  - local repo-doc publication and live website publication are now explicitly
    separate lanes:
    - `ray_tracing/tools/publish_render_review_set.sh` and
      `ray_tracing/tools/publish_material_preview_set.sh` publish only into the
      repo docs surface
    - live visualizer publication goes through staged `visualizer-run/v1`
      drops under `_private_workspace_artifacts/codework_visualizer_runs/`
      plus the VPS import flow owned by `skills/codework-visualizer-drop/`
    - `ray_tracing/tools/publish_render_outputs.sh` is now the higher-level
      helper that can target `local`, `visualizer`, or `both`, defaulting to
      the visualizer lane and optionally staging the full frame sequence
    - `ray_tracing/tools/publish_latest_render_run.sh` now sits one layer above
      that wrapper and can infer the latest completed run root, its last frame,
      a default set id, and a humanized title for routine publish-after-render
      work
    - publish helpers now require absolute existing run roots for render-run
      publication and validate `set_id`, `drop_id`, `job_type`, and selected
      frame names as single path segments before constructing repo-doc or
      visualizer staging paths
    - repo-doc publication writes redacted public JSON copies for request and
      summary artifacts, replacing local/private paths before they enter
      `docs/render_review_sets/` or `docs/material_preview_sets/`
  - Linux worker packaging now self-tests archive hygiene: private/generated
    lanes are rejected from the worker tarball, macOS AppleDouble sidecars are
    suppressed, and executable bits are limited to the worker binaries and
    wrapper; release contract output reports only configured/unconfigured
    signing/notary/team state instead of printing credential values
    - the visualizer staging script now rejects malformed drop ids instead of
      letting bad lowercase timestamp separators survive until VPS import time
    - remote staging cleanup now has an explicit helper script for stale invalid
      drops that would otherwise keep polluting importer results
  - missing legacy scene/animation config files now log as informational
    fallback messages during headless request-driven runs instead of looking
    like hard render failures in stdout
  - remaining long-frame supervision limit: tile-level progress is now
    available, but there is still no bounce-level or deeper convergence signal
    inside one tile once a render is inside one long temporal subpass
  - `test-ray-tracing-job-runner-policy` now covers: clean submit, collision rejection without flags, partial contiguous resume after removing the final frame, and explicit overwrite rerender
  - multi-frame image export currently samples normalized time from `0.0` to `1.0` across the requested frame count
  - manifest-backed and scene-bundle-backed volume rendering now resolves VF3D
    or pack sources by requested render frame; headless summaries report
    selected first/last volume frame paths and loaded frame indices
  - scene-bundle-backed water rendering now resolves
    `scene_bundle.json.water_source` by requested render frame, loads the
    matching `physics_sim_water_surface_heightfield_v1` frame, skips dry quads,
    appends a `water_surface` runtime object/mesh, and records selected frame,
    material, and triangle-count diagnostics in the headless summary
  - the WTR-6 object-coupling review keeps the full RayTracing basin path:
    object geometry is authored into the runtime scene while the water surface
    still comes from PhysicsSim `scene_bundle.json.water_source`; the MP4 is a
    review packaging output over rendered BMP frames, not a replacement 2D
    preview path
  - WTR-6.4 long output is profile-driven through
    `tests/integration/run_ray_tracing_render_headless_water_object_coupling_long_review.sh`.
    It renders selected PhysicsSim water frames one request at a time so a
    long run can use warm-up/stride sampling while preserving per-frame
    summaries, request files, and BMP outputs for inspection.
- Menu/control-surface implementation is now split across:
  - `src/ui/menu/sdl_menu_render.c` for orchestration/layout pass ownership
  - `src/ui/menu/sdl_menu_render_controls.c` for shared text/button/control rendering helpers
  - `src/ui/menu/menu_batch_panel.c` for the grouped frame/video/export panel
    and its read-only scene-project summary row
  - `src/ui/menu/menu_resume_panel.c` for the compact frame-resume pane below
    `Data I/O + Batch`
  - `src/ui/menu/menu_scene_project_summary.c` for scene-project file presence
    detection from the selected runtime-scene path
  - `src/ui/menu/menu_worker_export.c` for the menu-triggered scene-only worker
    export command wrapper
  - `tools/scene_project_worker_export.py` for non-UI project snapshot
    selection, copying, path normalization, and lineage

## Production Photon Mapping

The operator-facing opt-in, retained reference modes, implementation map, and
focused verification commands are collected in
[`photon_mapping.md`](photon_mapping.md).

- The request-opt-in photon mapper includes deterministic light-backed emission, general
  shared-TLAS/BLAS traversal, mixed diffuse/glossy/specular/transmission and
  emissive events, multi-object and multi-bounce continuation, continuing TIR,
  nested air/glass/water medium state, measured-distance Beer-Lambert
  attenuation, fail-closed malformed-boundary diagnostics, transactional
  surface-photon and volume-beam storage, accelerated radius queries, persistent
  request-owned maps, explicit energy/cost/readback ledgers, physical
  path-weight and sample-support ownership, convergent surface estimators,
  provenance filtering, finite volume-segment normalization, sparse beam-cache
  storage, and stable PPM28-30 contracts.
- Product integration exposes `off`, `reference`, `production`, and
  `photon_map`
  through headless request inspection fields. `production` selects the
  `photon_map` transport engine; contribution remains separately gated by
  `caustic_photon_render_contribution_enabled`, and native render-prep
  population remains separately gated. Defaults keep ordinary caustics off and
  photon render contribution suppressed.
- Production-map results currently reach Disney v2 through an explicit
  conversion into the existing display-facing surface and volume caustic
  caches. Disney v2 does not yet directly sample photon or beam maps.
- The desktop menu cycles the mutually exclusive caustic product identity
  through `Off`, `Reference Analytic`, `Reference Transport`, and
  `Photon Map (Experimental)`. The existing persisted caustic settings select
  surface/volume queries, sample budget, path depth, and radiance scale. When a
  render recipe is applied, only the photon product enables native render-prep
  population and render contribution; all other products disable that photon
  route, and ordinary defaults remain off. This is usable opt-in desktop
  integration, not a production-default or release-readiness claim.
- Ordinary runtime-scene authoring can carry mesh-dielectric lens descriptors,
  physical light radiometry, and separate glass interface tint/absorption.
  Photon mapping remains experimental, request-opt-in, and default-off.
- Frame-selected water heightfields and their authored side/bottom shells now
  share one dielectric-volume object identity. Dynamic-water subset-BVH hits
  are remapped to prepared-scene global triangle indices, and photon transport
  validates primitive/local-triangle identity before using a geometric normal.
  This keeps medium entry/exit classification tied to the actual water
  boundary instead of an unrelated cache-local triangle index.
- Operator visual acceptance, quantitative optical certification, PVA-5,
  professional readiness, scene-pointer promotion, production default-on, and
  release readiness remain independent unproven gates.

## Recommended Scene-Authoring / Render Loop
- Treat `line_drawing` as the canonical source for room/object/camera/light
  authoring and `ray_tracing` as the downstream preview, render, and publish
  lane.
- The intended operator flow is:
  - export or compile `scene_authoring.json` and `scene_runtime.json` from the
    upstream request
  - use headless preview first for framing/material validation
  - use `ray_tracing_material_preview_headless` when the question is surface
    treatment rather than full lighting transport
  - use `glass_preview` / `glass_review` only when transmission quality is the
    actual thing under review
  - use detached job runner plus publish helpers only after preview/framing are
    stable
  - for worker-backed multi-frame review, use the proven seed ->
    `start_stage = ray_tracing` continuation -> optional publish backfill flow
    described in `docs/headless_continuation_visualizer_workflow.md`
  - prefer the higher-level operator wrapper
    `bin/run_ray_tracing_worker_continuation_flow.py` when the goal is
    frame-by-frame seed, continuation, or bounded visualizer backfill work
    rather than manual payload/thread shaping
  - active worker interruption is now part of the proven operator contract:
    `bin/control_codework_worker_job.py --action cancel` can stop an active
    RayTracing continuation mid-render, leaves the worker terminal state at
    `canceled`, and bypasses `visualizer_publish`
- Current authoring contract reminders:
  - `material_id = 5` is the transparent/glass preset
  - `material_id = 4` remains the explicit emissive preset
  - omitted `emissive_strength` now means `0.0`, not an implicitly lit object
  - layered object treatment should prefer `material_texture_stack` over
    widening more flat one-off object fields
  - imported STL/runtime mesh material work should extend the existing
    `material_texture_stack` contract for brushed metal, grime, roughness,
    oil, rust, fog, and similar layered treatments instead of adding more
    imported-mesh-specific material fields

## Structure
- Required lanes: `docs/`, `src/`, `include/`, `tests/`, `build/`
- Support lanes: `config/`, `assets/`, `data/`, `tmp/`
- Active source subsystems:
  - `app`, `camera`, `config`, `editor`, `engine`, `export`, `geo`, `import`, `material`, `path`, `render`, `scene`, `tools`, `ui`

## Verification Contract
- Build:
  - `make -C ray_tracing clean && make -C ray_tracing`
- Fast C and contract lanes:
  - `make -C ray_tracing test`
  - `make -C ray_tracing test-runtime-scene-bridge-contract`
    - runs the focused core/apply and writeback/additive-merge bridge groups
      without requiring the full generic `test` lane
  - `make -C ray_tracing test-ray-tracing-runtime-host-lifecycle-contract`
  - `make -C ray_tracing test-ray-tracing-core-sim-runtime-frame-contract`
  - `make -C ray_tracing test-scene-editor-pane-host-contract`
- Headless request/render/material lanes:
  - `make -C ray_tracing test-ray-tracing-render-headless-preflight`
    - includes positive preflight plus deterministic request-path negative
      fixtures for missing scene path and invalid output root
  - `make -C ray_tracing test-ray-tracing-render-headless-image-export`
  - `make -C ray_tracing test-ray-tracing-material-preview-headless`
    - uses repo-local generated roots and includes deterministic material
      request negative fixtures for missing runtime scene and invalid output
      path
- Job-runner, publish, package, and release probes:
  - `make -C ray_tracing test-ray-tracing-job-runner-smoke`
  - `make -C ray_tracing test-ray-tracing-job-runner-bundle-smoke`
  - `make -C ray_tracing test-ray-tracing-job-runner-policy`
  - `make -C ray_tracing test-ray-tracing-publish-helper-validation`
  - `make -C ray_tracing test-ray-tracing-repo-doc-redaction`
  - `make -C ray_tracing test-ray-tracing-linux-worker-package-validator`
  - `make -C ray_tracing test-ray-tracing-release-contract-redaction`
  - `make -C ray_tracing package-linux-worker-self-test`
- Stable tests:
  - `make -C ray_tracing test-stable`
  - authoritative target membership is `STABLE_TEST_TARGETS` in
    `make/rules-test.mk`
- Smoke wording note:
  - `make -C ray_tracing run-headless-smoke`
  - currently routes through `test-stable` rather than a separate runtime-only lane
- Build-only readiness:
  - `make -C ray_tracing visual-harness`
- Source-run visual proof:
  - `make -C ray_tracing visual-artifact`
  - renders `ray_tracing/visual_artifacts/source_first_frame/frames/frame_0000.bmp`
  - validates the BMP as parseable and nonblank before printing
    `ray_tracing visual artifact ready: <artifact-path>`
  - writes validation metrics to
    `ray_tracing/visual_artifacts/source_first_frame/artifact_validation.json`
  - generated proof files are under ignored `ray_tracing/visual_artifacts/`
  - this is the R6 baseline visual proof; packaged-app visual capture remains
    release-gated and is not a separate `package-visual-artifact` target
- Current native `3D` regression coverage is also decomposed into narrower families under the stable lane:
  - config-animation source/volume and settings/export persistence
  - prepared-render parity and scatter-preview proofs
  - scene-geometry builder and trace contracts
- Legacy lane:
  - `make -C ray_tracing test-legacy`
  - currently empty unless a future compatibility lane is added
- Operator-invoked visual/review lanes:
  - expensive water/review or local worker-backed visual matrix targets remain
    manual unless a slice explicitly promotes one into `STABLE_TEST_TARGETS`

## Release and Packaging Snapshot
- Release-readiness and desktop packaging lanes are active and maintained.
- Source-run `visual-artifact` is the current first-frame visual proof
  baseline. Packaged-app visual proof is intentionally deferred unless package
  runtime mismatch becomes the active release/readiness question.
- Linux worker packaging now emits truthful host-architecture metadata for
  either `linux-x86_64` or `linux-aarch64` by default:
  - `make -C ray_tracing package-linux-worker`
  - the package manifest platform follows the Linux build host architecture
  - `LINUX_WORKER_PLATFORM=<value>` remains available for explicit override
- `package-linux-worker-self-test` now rejects a native worker binary whose ELF
  machine does not match the selected platform, and requires `manifest.json`
  plus `package_manifest.json` to agree on the exact platform and advertised
  RayTracing worker capabilities.
- The same self-test now binds `LINUX_WORKER_MAX_GLIBC` (default `2.39.0`) into
  both manifests and independently rejects either native entrypoint when its
  GLIBC symbol requirements are absent or exceed that ceiling. This is package
  acceptance evidence; host runtime readback remains a separate release gate.
- Linux PC package promotion requires the package manifest to report
  `platform=linux-x86_64`. The local Mac-side package lane can produce/stage
  Linux PC `x86_64` worker artifacts when the x86_64 package/toolchain mode is
  selected, so agents must verify the manifest rather than assuming Apple
  Silicon implies `linux-aarch64`.
- Standard package flow is available through `package-desktop*` targets.
- Release flow includes contract/audit/sign/notary/staple/verify/distribute gates.

## Runtime Data Policy
- Tracked defaults remain under `config/`.
- Runtime/generated state remains under `data/runtime` and other ignored runtime lanes.
- Export/video roots are runtime-config driven and menu-editable.

## Current Boundary
- Linux desktop runtime parity P1/P2 is complete in the private `0.7.0`
  source candidate: authored-texture file selection shares the native picker
  contract; package runtime roots are XDG-derived; program/export discovery no
  longer hardcodes `~/Desktop/CodeWork`; and the directory opener is available
  for future UI actions. The `0.6.1` public artifact and canonical PC install
  remain distinct and unchanged.
- The next proof boundary is a fresh Linux-PC package run once the PC quota
  permits temporary helper fixtures and valid visual capture. Do not
  infer publication, installer replacement, or scene-asset resolution from the
  local source candidate.
- Do not reopen closed `I5`/`I6` slices.
- Treat procedural material-texture sampling plus focused Material editor mode as the active post-`I6` material authoring foundation.
- Controlled native-`3D` scene navigation now keeps a durable finite target:
  MMB drag pans in the camera screen basis, Alt/Option+LMB orbits without
  discarding that target, wheel zoom preserves the cursor anchor, and `F`
  explicitly reframes the selected object or falls back to the whole scene.
  Scene/object projectors, picking, and overlays use the same target-aware
  projector state; navigation does not change mesh-preview geometry policy.
- Wheel/trackpad zoom limits are established by initial/explicit frame
  operations and remain independent of incidental selection. Deltas are
  direction-normalized, fractional, reciprocal, and bounded, preventing the
  selected-object clamp jump that could translate the cursor anchor severely.
- EVN3 canonical fixtures now match LineDrawing's camera-basis pan and
  anchor-preservation invariants, with runtime projector coverage confirming
  resize preserves target and orientation. CV3D2 routes RayTracing pan,
  anchor zoom, controlled orbit, shared fit/frame, and resize transitions
  through a thin adapter over shared `core_viewport3d >= 0.1.0`; RayTracing
  still owns its durable double
  target storage, projector construction, zoom-domain policy, input, picking,
  overlays, mesh preview, and rendering. Managed shared snapshot `e804658`
  now carries the matching core/kit contracts; the prior local math remains a
  rollback oracle only until cross-app hands-on acceptance closes CV3D4.
- Solid and Material imported-mesh preview fills use transformed LOD face
  normals for two-sided flat color variation. A Ray-local reduced-resolution
  depth surface preserves cross-triangle occlusion and interactive caching.
  Stable per-object editor accents and silhouette/depth/object-owner boundaries
  now route through optional shared `kit_viewport3d >= 0.1.0`; selected outlines
  override hover outlines. Object mode suppresses passive path clutter and the
  remaining bounds/cage/construction guides use lower emphasis so the visible
  surfaces define the scene hierarchy. Projection, rasterization, cache policy,
  picking, SDL upload, overlays, and final rendering remain RayTracing-owned;
  allocation or upload failure falls back to the prior uniform GPU fill.
- Keep the next material/material-authoring slice focused on authoring-side layer-role conventions, then coexistence polish between procedural overlays and authored bitmap bindings, plus durable group/preset controls on top of the now-live manifest path.
- Preserve the completed Phase A-F resumable worker contract. The next boundary
  is the first exact independent worker release decision; do not edit
  `WORKER_VERSION`, build/distribute a package, or promote worker current
  without that typed authorization.
- The headless CLI now accepts `--summary-file-only`: it requires a resolved
  summary path, writes the canonical summary artifact, and omits only the
  duplicate JSON summary from stdout. The immutable CPU-still guest invocation
  profile binds that flag at digest
  `7d4d4bc46e1d5746ec6628d230f3085e049b89b9fd2cdd1ea2f7905468f17434`.
  Local build and preflight coverage pass. No changed Linux worker package has
  been built under the existing `0.5.2` identity; a new exact worker-version
  decision remains required before package and QEMU result/CAS proof.
- Keep the new menu-render, digest-pick, and native `3D` test-family seams aligned with their current helper/file boundaries while larger file-split work continues.
- Defer VF3D / `physics_sim` ingestion expansion until the next internal renderer boundary is chosen.

## History and Deep Lane References
- Full phase-by-phase details and archived slices are in private docs:
  - `/Users/calebsv/Desktop/CodeWork/docs/private_program_docs/ray_tracing/`
- This file is the compressed public current-state contract.

### Main Edit startup discovery correction

Menu startup no longer waits for optional scene/volume directory scans or the
saved render-frame count. Bounded background discovery publishes completed roots
independently; frame counts remain marked as scanning until available. The focused
`test-menu-catalog-discovery` target covers blocked roots, stale completion,
refresh bounds, and exit without waiting on a stuck filesystem call. See
`main_edit_worktree.md` for normal packaged-launch evidence and the remaining
explicit external-scene load limitation. Package self-test alone does not prove
normal menu startup.

### D-M2 independent object paths

Render now has a **Paths** tab with New Path/name, point and independent handle
editing, straight/cubic segments, object selection/attachment and a link into
follower progress timing. Reusable paths persist in `motion_paths` alongside the
scene timeline. Multiple objects share geometry with independent progress keys.
Attachment retains inactive XYZ keys; detach restores XYZ or base placement.
Runtime validation rejects missing references and conflicting position sources.
The common XYZ distance sampler feeds existing evaluated mesh/primitive transforms
for viewport and final rendering. Camera/light migration remains D-M3; original
D remains active. Usage and proof commands: [Reusable object paths](motion_paths.md).

D-M2 usability correction: reusable Paths owns selection and viewport input;
legacy camera/light curves remain passive without edit handles. A separate
`scene_editor_motion_path_viewport` module provides framing, XY-plane placement,
append geometry and cursor guidance. New routes enter Add points mode; the pinned
Move/Add points/Delete point/Frame path toolbar and numbered points expose shape
authoring before the collapsed attachment step. Native usability, legacy authoring,
retained follower regression and headless pixel parity pass. Desktop refresh and installed identity/SHA verification pass; no human acceptance
is claimed.

D-M2 gesture correction: point addition requires Shift-left-click even with the
placement preview active. Plain left-click selects/drags; Option-left-drag owns
orbit and right/middle-drag own pan without path mutation. Controls and hints now
live in the left Paths pane, not over the viewport. Native regression covers
navigation starting on an existing point, including Option+Shift, and compact
pane layout with scroll access to attachment/timing controls.


## Grounded Fire review: exact-zero volume work (Main Edit, 2026-10-05)

`runtime_volume_3d_scatter.c` skips registered/compatibility direct-light loops
only when the computed scattering probability is exactly zero, and skips
visibility only when sampled incident RGB is exactly zero. Camera extinction
and caustic paths are unchanged; there is no epsilon-density cutoff or reduced
single-scattering mode. Native zero-contribution controls, volume, visibility,
incident-light and render-parity groups pass, as do headless preflight/image
export and the fisiCs semantic dump. A pinned native 96x72 full-scattering
before/after fixture produces byte-identical BMP (7.97 ->3.26 s on one local
case); this is not a general benchmark. The optimized worker renders native
960x720 grounded Fire/smoke stills at 2/4/8 s plus an identical 8 s smoke-off
control. GrowthSim `docs/fire_ground_plume.md` and its evidence receipts own
the physical qualification, authored optics and visual limits. No optiC package,
installation, release version or accepted scene pointer changes.

### Physical smoke-volume local candidate (2026-10-05)

See `docs/physical_smoke_volume.md` for additive cell-centred sampling and the
strict `physical_smoke_v1` headless optical profile. Native floor/placed sampling,
Beer-law, sky-energy, actual ground-occlusion, legacy volume/visibility and
headless request/preflight/image-export controls pass. The physical profile
uses explicit extinction/albedo/HG anisotropy and scene sky visibility; it is
a bounded single-scattering quadrature, with authored test optics rather than
measured soot calibration. This is uncommitted Main Edit work, not installed
or promoted, and production visual/physical acceptance is still open.

## October 11 — retained lighting MCP slice

Three lighting tools share the retained native light inspector, brightness/radius
sliders and environment menu commands. Static existing primary point/sphere
position, intensity and radius use world-unit conversion and one document command;
environment patches preserve omitted settings. Reads do not synthesize legacy
fields. Static edits refuse animated paths/timelines/motion bindings and
unsupported/ambiguous primary sources. Save writeback preserves unknown environment
and light-settings properties. Other lights, cameras, objects and volume attachments
remain intact. See [lighting MCP](lighting_mcp.md). Catalog is now 32 named commands
plus two fixed discovery/dispatch tools, 34 total. Normal Direct Light prepared
values/pixel effects, exact legacy Undo restoration, UI/real-MCP shared history and
fresh save/reopen are qualified. App 0.18.0/worker 0.11.0 remain unchanged.
Stop at this bounded lighting checkpoint; render job/result control and broader
light inventory/animation authoring remain separate.

## October 11 — editor render control and results MCP slice

Five render tools share the new Render frame panel command and reuse the native
async desktop renderer/listener/cancellation/durable BMP completion path. Jobs
capture the current working scene without Save or history mutation, serialize an
exclusive render context, and preserve legacy scenes, metadata and attachments.
Unique contained request IDs cannot overwrite or resubmit. Status/result reads
include source/settings, committed passes, prepared-scene provenance and independently
verified BMP hashes. Direct Light and Disney V2 single-frame workflows, unsaved
edit/render/Undo, UI/MCP output parity, cancellation/shutdown, publication failure
and fresh-process results pass. Existing camera/object/material/lighting native
acceptance and twelve focused editor/async render C groups pass. See
[render MCP](render_mcp.md). Catalog now has 37 named commands plus two fixed tools
(39 total). App 0.18.0/worker 0.11.0 unchanged; batch/resume/remote rendering and
additional render controls remain separate. Stop at this bounded checkpoint.

## October 11 — shared scene lifecycle MCP slice

Open, Create and Save As use one shared File-menu/native command owner. Open
validates before switching; Open/Create refuse dirty scenes. New-file publication
never overwrites; Save As retains working edits and Undo/Redo in the same project
directory, preserving relative dependencies and the original saved scene. New
empty scenes include a static camera and primary point light. Revisions remain
monotonic across transitions, with native path guards for updated bridges. The
control socket and attached bridge processes survive switches; aliases support
older running bridge code. Catalog is 40 named commands plus two fixed tools,
42 total. Actual UI/real MCP, legacy metadata/physical-volume preservation,
creation/edit/save/reopen and both supported render workflows are qualified.
See [scene lifecycle MCP](scene_lifecycle_mcp.md). App 0.18.0/worker 0.11.0 remain
unchanged. Stop at this bounded checkpoint; project relocation/export, document
close/delete, batch/resume/remote rendering and wider light authoring are separate.

## October 11 — cross-directory Save As checkpoint

The shared File/MCP Save As owner now copies contained scene dependencies into
another existing directory. Working/Undo/Redo roots retain relative layouts and
legacy declarations. Explicit resources, implicit native mesh runtime/preview
files, pinned PNGs and physical atmosphere manifest/frame dependencies are
verified and copied independently; identical destination assets may be reused.
No scene or conflicting asset is overwritten. Copy/publication/native-application
failures preserve the original document and attachment and roll back only
proven new assets. Changed external files retain a recovery receipt. Native actual
UI/MCP, history, fresh destination reopen with source assets offline and exact
Direct Light output parity pass. See [scene lifecycle MCP](scene_lifecycle_mcp.md)
for copy budgets and unsupported-reference boundaries. Catalog stays42 tools;
app0.18.0/worker0.11.0 unchanged. Stop at this bounded checkpoint; whole simulation
project export and unsupported asset producer lanes remain separate.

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

## October 14 — solid rough-glass multiple scattering (Main Edit)

The physical solid-glass sampler now follows a Smith GGX microsurface random
walk with exact dielectric Fresnel/refraction, CDF-space free flights and
compensated roulette for rare long walks. It replaces the missing microscopic
bounces without renormalizing the single-scatter lobe. Smooth/equal-index paths
and the existing thin-sheet approximation are preserved. The sampled estimator
explicitly reports that no marginal directional PDF is available.

The local verification packet covers 72 two-sided white-furnace cases,
independent author-reference angular distributions, two-sided equilibrium,
analytic slab/sphere transport, focused renderer regressions and ASan/UBSan.
Matched native orb renders use the same saved scenes/settings/seed; rough-glass
save/reopen is pixel-exact, as are before/after smooth, legacy and Direct Light
controls. UI/editor/tool sources and original scene artifacts are unchanged.
See [physical glass transport](physical_glass_transport.md) for the model and
limitations. This is uncommitted Main Edit source validation, not a package
refresh, release, measured-material calibration or human visual acceptance.


## October 17 — actual-hit photon receiver routing (Main Edit)

The direct-map surface consumer now evaluates at the actual opaque receiver hit
with its already resolved diffuse BSDF. Primary, transmitted and reflected
receivers share that local response. Path owners apply arriving throughput once;
the dedicated reflected-first receiver is skipped by subsequent recursive local
lighting, and the host no longer adds a selected transmitted hit again. Direct-map
preparation no longer deposits bucket-centroid surface cache records. The explicit
cache-bridge mode retains its separate reconstruction behavior.

Fixed seed/camera/sampling native controls at 8,192 and 65,536 photons preserve
all exported photon records, support values and emitted/stored flux exactly.
The secondary focus artifact disappears in the cache-isolated control. Actual-hit
receiver shading replaces it with a distributed caustic whose fixed-crop
cross-budget RGB RMSE falls from 3.227 to 0.491 in 8-bit output. This compares two
finite budgets, not an unbiased reference. Cache-bridge and contribution-off
controls are pixel-exact. Resolved-material, once-only primary/transmitted/mirror
receiver tests, twelve focused regression groups, and application/headless/test
builds pass. Query-call sums are not integrated energy. Dense support-search work,
high-budget presets, installed delivery and release remain separate.


## October 17 — exact dense photon support search (Main Edit)

Sample-centered support preparation now uses longest-extent spatial splits,
conservative subtree bounds and uniform receiver metadata for exact bulk neighbor
counts. A separate near-first bounded heap search tightens its radius without
truncating the full accepted neighbor count. Original strict distance arithmetic,
receiver filters, optical record order/support values and brute-force numeric or
allocation fallback remain unchanged. Temporary metadata is freed after preparation.

The 133,468-record oracle and ASan/UBSan, twelve focused regression groups, and
application/headless/test builds pass. Fixed 8,192/65,536/262,144-photon native
before/after frames, exported records/supports and emitted/stored energy/query
counts are exact. The preceding actual-hit receiver repair is preserved. This is
cost-only source qualification; high-budget presets, reference convergence,
installed delivery and release remain separate.


## October 17 — photon quality/preset qualification (Main Edit)

Sixteen fixed native lens cases qualify budget and support/gather tradeoffs using
the accepted frozen renderer. At 8K/32K/65K/131K/262K, focused linear NRMSE against
an independent ceiling seed is 16.69/13.41/11.79/11.69/9.80 percent. Keep the
existing sample-centered k_nearest response, support 0.045 and cap 0.1 for this
fixture; 65K is the balanced starting point. Explicit gather 16/64 and tighter
support do not improve this comparison. Both ceiling seeds still disagree by
9.85 percent; this is not a converged reference. A requested 524K emits 262K due
to the current cap. Requested one diffuse sample normalizes to four; that
correction also applies to earlier timing-fixture descriptions of the request.

Recommendations and reusable request settings remain opt-in, not UI defaults.
Accepted 8K/65K/262K images replay exactly; no functional renderer changes,
Desktop/PC/release action or connection reset. Motion, final resolution and
larger actual reference maps remain separate. See
[photon quality settings](photon_quality_presets.md).


## October 17 — larger surface photon maps and explicit budgets (Main Edit)

Surface-only emission and map storage support1,048,576; volume/beam capacity
remains262,144. Existing through262K allocation and optical results are preserved.
A central policy bounds multiplication/allocation and clamps budget-scaled query
consumers consistently. Live progress reports requested/effective/limit/limited;
post-frame budget reports actual emission, record capacities, storage ceiling,
capacity rejections and prepared support-neighbor limit. Actual524K/1M two-seed
native renders pass with zero capacity rejections; legacy65K/262K pixels, selected
linear samples and energy/query counts are exact. Fresh app/headless/test builds,
large-emission tests, targeted ASan/UBSan, fourteen regression groups and headless
preflight/export gates pass. No Desktop/PC/release action or connection reset.

The support-neighbor policy remains capped at256; higher actual photon counts
alone do not certify a converged reference. Further photon reference/filter,
motion and representative volume/beam work remains explicit. The recommended next
documented area is reliable surface adaptive stopping, starting without photons
and keeping active photon surfaces conservative until separately qualified.


## October 17 — accepted renderer source freeze

The accepted mirror-footprint, exact traversal, worker-policy/reporting and photon
receiver/support/budget work is frozen over the retained rough-glass checkpoint.
The source matches the qualified native build inputs; the final contained native
headless preflight/job-runner/worker-version smoke passes. Existing per-lane
pixel, numerical, sanitizer and regression evidence remains applicable to these
unchanged implementation bytes. Default workers remain four; surface adaptive
stopping remains conservative, and larger photon maps are not a convergence claim.

This is a local source checkpoint/reconciliation only. App0.18.0 and worker0.11.0
are unchanged. Release-package identity, native Linux workload qualification,
publication, Registry-current and activation remain separate future boundaries.
# October 19 — finite collision bridge proof-tool linkage

Main Edit's compound evaluated-scene, detached-geometry, assembly and visual
proof source lists now include the motion-frame validator required by the
evaluated snapshot. Fresh headless/tool builds, affected compound contracts
and targeted sanitizer checks pass. Ball's finite two-body/six-wall adapter
passes native world-vertex comparisons and headless renders at exact contact
milestones. This is source/tool qualification; generic rigid-scene admission,
installed Desktop delivery and canonical/release adoption remain separate.

## October 19 — BR1 rigid scene metadata boundary

Shared core_scene1.3.0 defines typed roles, single transform authority and separate
visible/collision/source and COM/principal-frame bindings. The optional research
inspection tool validates the same declaration through shared/Ball/Ray JSON
builds. Its synthetic fixture and metadata catalog are not physical asset proof.
Ordinary rendering refuses a rigid_scene extension pending the generic result
consumer; the existing finite bridge remains supported. See
[rigid scene inspection](rigid_scene_contract.md). This is a source-level contract
checkpoint, not installed Desktop, worker or release qualification.


## 2026-10-20 — BR5 local rigid workflow

The Main Edit development lane now has deterministic local prepare/select tools,
a retained result-selection command and Render inspection panel, asynchronous
explicit-profile producer preparation, and result-derived timeline transport
without invented authoring channels. Native Vulkan/event, save/reopen, rollback,
portable CLI and surrounding regression evidence qualify this source boundary.
See [the workflow](rigid_scene_workflow.md). Installed packaging, remote delivery
and BR6 physical/model/visible qualification remain separate.


## 2026-10-20 — BR6 bounded physical and visual qualification

Six four-body/two-second cases across independently prepared tetrahedron/prism
STLs pass60 physical/geometry checks normally and under ASan/UBSan, with exact
2,886-state parity. Full-convex static-contact recovery in Ball fixes observed
penetration; maximum accepted source overlap is0.501mm against a predeclared2mm
limit. Ray now admits verified unused library assets while retaining integrity
and alias refusals. Four gravity-case render sequences (244frames) were reviewed.
See [qualification](rigid_scene_qualification.md). This completes the bounded
BR0–BR6 local integration; long-term/stacking/concave/CCD/gyroscopic, installed,
release and remote qualification remain separate.


October 25: [separately qualified support-edge tipping and angular resistance](rigid_angular_support.md) adds bounded authored box profiles; general sliding-edge/concave landing remains separate. Local complex-asset render proof now exists.


October25 successor: [sliding-to-edge transfer](rigid_sliding_edge.md) adds a separately bounded flat-face to moving-edge contact switch. The retained trajectory progresses through the switch; detachment/new-face landing remain separate. See the profile and internal evidence for final qualification counts.


## October 26 successor — finite-edge departure

A separately certified trailing-corner event now transfers moving edge contact into gravity-driven free flight within the remaining tick and subsequent ticks. Positive outward separation and the existing 0.2 rad range remain required. The retained slower sliding case keeps its prior refusal; new-face landing and zero-reaction release remain separate. See [departure profile](rigid_edge_departure.md).


## October 26 successor — landing into receiver edge support

A separately admitted lower receiver now accepts landing from the retained detached state. The tilted impact and remaining-tick support retain pose/velocity, positive reaction/slip, the original work ledger, physical gates and full rollback. The representative case lands in tick114, continues through120 and safely refuses after128 before the next face switch. See [retained landing profile](rigid_retained_landing.md). General concave landing/settling remains separate.

## October 30 — compact rigid-result UI refinement

Main Edit presents rigid playback status and actions in a compact two-column
panel. Transient Details holds the existing provenance, body-role and COM
readouts. Shared accepted-action identity and dispatch-time eligibility guard
legacy callbacks; hidden panels discard painted hit targets. Existing document,
save, playback, producer and scientific rendering owners are unchanged. Native
1x/2x production-route interaction, picker cancellation, disabled controls,
Save/reopen and evaluated-pose checks pass, with 1,275,750 exact unchanged viewport
pixels against the pre-refinement baseline. Existing compact-window pane hiding
and explicit restoration remain. See [workflow](rigid_scene_workflow.md).
This is Main Edit UI development on app0.20.0/worker0.14.0; release/worker activation
and backend solver qualification retain their separate existing boundaries.

## October 30 — native text pixel fidelity

UI text now opts into the additive kit_render 0.16.0 native-pixel policy from
shared `683068a`. High-density glyphs retain their exact drawable texel dimensions;
measurement, wrapping and pixel-snapped drawing agree. The font cache separates
logical and raster sizes across DPI/zoom combinations. Existing fonts, hinting,
layout policy, palette and image sampling remain. Shared CPU/GPU glyph oracles,
actual 1x/2x editor/field/HUD checks, affected editor regressions and headless smoke
qualify this source slice. [Details and proof scope](text_fidelity.md).

See [V3 balanced edge-aware convergence](spectral_sampling.md) for ordinary render, saved-scene and headless sampling controls.

### Exact spectral source-geometry reuse

V3 continuous/adaptive volume queries now optionally reuse bounded exact-position
geometry within each frozen photon map. Wavelength-dependent lookup, attenuation
and angular evaluation remain separate. The existing disabled-camera-cache
reference setting preserves scalar evaluation; budget/allocation failure also
falls back without rejecting the scene. See
[spectral volume reconstruction](spectral_volume_reconstruction.md#exact-source-geometry-reuse)
for cache identity, memory and qualification boundaries.


### Ordinary V3 linear films and scattering diagnostics

Ordinary V3 final jobs export unexposed float64 XYZ component films by default,
with saved `surface_path_v1.linear_components: false` opt-out. The native editor
and headless path share the export and scattering-order report. See
[the format, exact recombination rule, storage cost, and qualification](spectral_linear_components.md).


### Bounded V3 error-budget diagnostics

Developer tools now separate camera/photon seed variance and component covariance
from independent mixed-path reference error. The fixture-specific test wrapper
preserves exact original sensor rays and requires retained-full-film parity;
its packed regional output is not a completed ordinary full-frame render.
See [bounded diagnostics, controls and limits](spectral_error_diagnostics.md).
This adds qualification tooling, not a sampler/reconstruction/default change.
