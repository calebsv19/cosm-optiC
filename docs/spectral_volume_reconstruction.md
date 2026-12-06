# V3 continuous volume reconstruction

The shared V3 spectral renderer supports opt-in continuous reconstruction of
stored volume collisions. The public headless request and the editor's saved
`extensions.ray_tracing.spectral_transport_v1` profile use the same fields inside
`participating_volume_v1`:

```json
{
  "reconstruction": "adaptive",
  "cell_m": 0.0005,
  "phase_tolerance": 0.01
}
```

These fields supplement the existing volume kind, density source, optical curves
and anisotropy. They do not enable a volume by themselves. The existing editor
V3 `surface_volume` deposition choice attaches the profile's volume; `surface`
omits it. This change adds no reconstruction picker to the editor UI.

- Omitted `reconstruction`, or `"box"`: unchanged legacy cell estimator.
- `"continuous"`: fixed-support, piecewise trilinear nodal reconstruction.
- `"adaptive"`: each collision uses the base cell spacing if its cell and
  wavelength band contain at least eight collisions, otherwise twice that spacing.
  A collision contributes to one level; evaluation sums both levels.
- `phase_tolerance`: relative phase-cache tolerance, default `0.01`, admitted
  range `[0,0.05]`. Zero requests exact stored-direction evaluation. Supplying
  this field for `box` is an error.

The same scene geometry, wavelength samples, random stream and physical forward
transport are reused. Reconstruction changes the camera estimator, not the
surface photon map, collision count, absorption ledger or emission power.

## Scattered deposits on surfaces

In V3, headless requests and saved editor spectral profiles accept
`surface_map.gather` as `fixed` (default) or `adaptive_scattered`. Both use the
same forward photon paths. The adaptive mode assigns a radius to each deposit
that reached a receiver after scattering in the medium. It counts deposits on
the same primitive, side and wavelength band within the base radius, including
the deposit itself. With count n, its normalized planar kernel uses
`receiver_radius_m × clamp(sqrt(16/n), 1, 2)`. Direct light and unscattered
caustic deposits use the base radius.

The renderer keeps the base radius near a finite receiver edge, another plane
or another primitive's bounds. Missing object bounds also select the base
radius. These conservative tests restrict enlargement in ambiguous geometry.
The headless summary reports the selected gather and the number of expanded
deposits. In the editor’s Render frame panel, enable surface deposition and cycle
Gather between Scene, Adaptive and Fixed. Scene uses the saved profile. The job
receipt records the override. Map identity includes the mode. The same gather works with the box
and continuous volume estimators.

## Boundary normalization

For collision `i` in occupied connected component `C`, let `w_ij` be its
trilinear deposition weight onto node `j`, and `phi_j(x)` the nodal tent. Define

```
Z_j,C = integral over C of phi_j(x) dV
J_b(x, omega) = sum_i sum_j W_i w_ij phi_j(x) p_g(omega_i dot omega) / Z_j,C
```

Only nodes carrying the query's component identifier and wavelength band are
considered. The deposition weights sum to one. Consequently spatial integration
preserves each collision's phase-weighted source contribution even when its
support is clipped by a boundary. This is reconstruction conservation; it is not
a claim that a fixed-bandwidth photon density estimator is unbiased.

For nonnegative VF3D trilinear density, an interpolation cell's interior is
occupied exactly when its midpoint density is positive. The native density
sampler also applies masks. Connected-component labeling uses those occupied
cells and admitted plane barriers. The integral is a product of analytic clipped
one-dimensional tent integrals for a rectangular component; otherwise it sums
those products over the component's intersecting interpolation cells. No source
is reconstructed in empty cells or a disconnected component across a gap.

Admission is intentionally bounded:

- Untransformed homogeneous boxes and VF3D density fields are supported.
- Axis-aligned interior planes must span the entire field. Their exact coordinates
  split both component labeling and camera quadrature, including off-grid planes.
- One intersecting closed convex triangle mesh is supported, with at most 128
  triangles and eight distinct supporting faces. Admission checks finite vertices,
  nondegenerate faces, paired edges, a strict interior point and convexity.
- Intersecting finite or oblique standalone planes, nonconvex/open meshes,
  additional mesh obstacles, other curved boundaries, water volumes and transformed
  fields are refused explicitly. Geometry outside the field is reused.
- Masks follow VF3D's interpolated density semantics. They are not an independent
  opaque surface model. Within a single connected component, support can still
  smooth around a narrow cavity; this is not general visibility-aware gathering.

## Convex mesh support

For a convex obstacle with outward unit face normals, define signed face distance
`d_f(x) = dot(n_f, x) - b_f`. Outside the solid, the nonnegative weights

```
a_f(x) = max(d_f(x), 0) / sum_g max(d_g(x), 0)
```

sum to one. Inside/on the solid all weights are zero. A nodal tent whose entire
support lies outside any supporting plane uses the original fast estimator.
Otherwise it is separated into overlapping face-visible portions:

```
Z_j,C,f = integral over C of phi_j(x) a_f(x) dV
J_b(x,omega) = sum_i,j,f W_i w_ij a_f(x_i) phi_j(x) a_f(x)
                         p_g(omega_i dot omega) / Z_j,C,f
```

Each nonzero term joins a deposit and query on the exterior side of the same
supporting plane. Their segment therefore cannot cross the convex solid.
The overlapping weights approach zero continuously at extended face planes;
there is no hard exterior partition along those planes. Summing deposit weights
and integrating the normalized portions preserves each stored contribution.
This is a conservative density estimator: it can suppress some geometrically
visible pairs that do not share an exterior face. It is not an unbiased transport
estimator or a general nonconvex visibility solution.

Normalization splits the tent at its knots and at face-sign planes, clips convex
polyhedra, and integrates their tetrahedra with positive 3/5-point Duffy/Gauss
rules and a bounded total estimated-error budget. The nominal absolute budget is
`1e-6` times the enclosing support-box volume, distributed over occupied cells,
clipped pieces and tetrahedra. Rule agreement is an error estimate, not a formal
interval bound. Independent composite integration tests check actual energy.
More than 8192 live quadrature cells or the existing work/storage budget refuses
explicitly. Quadrature scratch is charged to the reconstruction budget and freed
after building. A 2048-entry cache reuses normalizations across wavelength bands.
Mesh scenes admit at most 6553 occupied components so face identifiers fit the
existing node keys. Camera intervals also split at mesh face planes. Near mesh
kernels, camera integration compares two- and four-point rules and subdivides
until their total and first-scatter estimates agree within `1e-5` relative error.
It refuses unmet accuracy at its refinement-depth limit rather than silently
accepting the result. Exact supporting-plane separation keeps this extra work
out of intervals that cannot reach mesh-boundary support.

Native qualification includes cube and oblique triangular-prism face, edge and
corner deposits in both fixed and adaptive modes; independent integration;
interior/opposite-face leakage; exterior continuity; and open/nonconvex refusal.
The former headless overlapping-prism refusal fixture now requires successful
admission. Ordinary editor surface/volume switching and deterministic replay
are checked separately. These bounded fixtures do not qualify arbitrary meshes.

## Angular cache and exact fallback

The Henyey–Greenstein phase function is

```
p_g(mu) = (1-g*g) / (4*pi*(1+g*g-2*g*mu)^(3/2)).
```

Outgoing directions use fixed deterministic direction cells. For nonzero `g`,
a bound valid for all incoming directions is

```
abs(d log(p_g) / d theta) <= 3*abs(g)/(1-g*g)
allowed_angle = log(1+tolerance)*(1-g*g)/(3*abs(g)).
```

The Cartesian direction-cell spacing is `2*sin(min(pi,allowed_angle)/2)/sqrt(3)`.
The rounded direction is normalized and checked against the angular bound with
a conservative floating-point margin before use. On a cache miss, the node sums
the original collision directions and normalized weights at that fixed target.
A matching target key reuses the result. A failed bound check, zero rounded vector,
or spacing at most `1e-6` uses the actual outgoing direction instead. Zero tolerance
also uses the actual direction; isotropic phase is exactly direction independent.
Positive weighted sums inherit the bound. Fixed targets ensure that cache history
and query order cannot change the result. This bounds angular approximation only,
not spatial smoothing, spectral binning, Monte Carlo noise or camera integration.

The 63-bit direction key replaces build-only normalization storage after freeze;
nodes remain 40 bytes. A separate 8192-entry (320 KiB) spatial cache stores the eight
node indices for a cell, wavelength band, level and connected component. It does
not approximate positions or interpolation weights. Up to four entirely rectangular
components use exact half-open bounds tests for domain lookup; all other domains
retain the interpolation-cell label lookup, including nonrectangular masks.

A small per-ray cache reuses exact node evaluations. A changed ray origin or
direction invalidates it. The editor serializes continuous-volume queries within each prepared frame so
concurrent tiles cannot overwrite its per-ray cache. Independent frames can render
in parallel. Camera segments split at reconstruction, density and
admitted geometry knots. Two-point Gauss integration is used below segment
optical depth 0.025, four-point otherwise, with subdivision above 0.25.

## Storage and failure behavior

Legacy collision records retain their existing layout. Continuous modes retain
positions during emission, build sparse node/link arrays and then free the
positions. Links store a collision index and precomputed normalized flux; incoming
directions remain in the collision array. The built map rejects further deposits.

Owned reconstruction plus collision/index storage has a 256 MiB allocation
budget, including transient table growth. Additional caps are 4095 reconstruction
cells per axis, one million density interpolation cells, 65534 components,
64 admitted planes per axis and 64 million normalization-cell visits. Exceeding
a limit or encountering unsupported geometry fails explicitly. These are estimator
allocations, not a whole-process RSS bound.

Headless summaries expose `spectral_reconstruction`: owned/peak bytes, nodes,
links, connected regions, cached-node queries, exact-node queries, and spatial
cache hits/misses. Exact-node queries count original-direction HG sums at either
a bounded target or the actual query direction; they are not exclusively angular
fallbacks. Cached-node queries count reused sums. Spatial misses populate eight
node indices. Counts are estimator work, not physical scattering events.

## Repeatable checks

```sh
make ray-tracing-render-headless test-spectral-reconstruction
make test-headless-spectral-reconstruction
python3 tests/integration/test_headless_spectral_prism.py --cli <headless-cli>
python3 tests/integration/test_headless_spectral_volume.py --cli <headless-cli>
make scene-editor-workspace-visual-test
python3 tests/integration/test_editor_spectral_render.py \
  --binary <build>/tests/scene_editor_workspace_visual_test \
  --output-root <fresh-output> --reconstruction adaptive
```

Native checks integrate fixed/adaptive kernels over off-grid planar partitions,
masked gaps and a nonrectangular occupied domain. Independent analytic tent/HG
oracles test near cameras, positive/negative high anisotropy and exact mode.
Coherent-ray tests require spatial/angular reuse and bit-exact forward/reverse
query-order results, including tiny-tolerance fallback. Rectangular edge probes
compare the shortcut with the original label lookup. A separate camera-ray integral covers optical depths 0.01, 1 and 100. Refusal
checks include rotated finite planes whose AABBs misleadingly cover the field.
The public request checks compare physical ledgers and approximate/exact XYZ,
exercise validation and preserve default box behavior. The native editor test
uses actual Render frame controls and the ordinary saved-scene preparation path.

Continuous/adaptive reconstruction remains opt-in pending broader performance
and geometry qualification. Release, installed desktop and default adoption are
separate from this source implementation.

See [V3 balanced edge-aware convergence](spectral_sampling.md) for ordinary render, saved-scene and headless sampling controls.


## Exact camera segment reuse

`participating_volume_v1.camera_spatial_cache` is an optional Boolean, default
`true`, in headless and saved-scene spectral profiles. Set it to `false` for the
reference traversal. The optimization applies to box, continuous and adaptive
reconstruction, including homogeneous and VF3D volumes.

Each camera region owns a bounded cache of the last ray's exact segment endpoints
and integrated density. Reuse requires identical volume identity, origin,
direction, segment limit and partition mode. Refracted rays are never merged by
approximate direction. Spectral attenuation, source evaluation, quadrature and
angular fallback remain wavelength-specific. The volume is immutable during the
region; the cache is released afterward and cannot carry state between frames.

The cache holds 4096 segments (98,536 bytes on the qualified arm64 build) per
active camera region. Allocation failure or a longer ray retains the original
traversal. Headless `spectral_camera_cache` reports bytes per region, hits, misses,
reused segments and overflow count for the last map. This is not whole-process
memory or an aggregate over all convergence passes. Concurrent regions own
separate caches; existing continuous-query synchronization remains in place.

Native checks require exact radiometric equality for forward, reverse, diagonal,
grazing and missing rays, changed limits, spectral extinction and capacity
fallback. The CLI regression compares native image bytes and per-band ledgers
with reuse disabled/enabled. It also checks admission of the validated convex prism
mesh intersecting a continuous volume. This optimization does not admit new
boundary geometry or change kernel normalization.

## Exact source-geometry reuse

Continuous and adaptive camera queries reuse wavelength-independent geometry at
exactly matching sample positions within one frozen reconstruction map. A bounded
1024-entry ordered cache stores occupied-region results, base node keys and
interpolation weights for supports separated from the mesh. Mesh-boundary samples
retain the scalar reference rather than inflating every entry with face groups.
Wavelength is applied during node lookup; angular values still use the existing
phase-bound cache and exact fallback. Summation order is unchanged. No color,
radiance, optical depth or phase result is interpolated by this cache.

Each camera segment starts its query cursor at zero. An unchanged ray can reuse
its previous wavelength's query sequence, but each entry must also match the
full position exactly. Different subdivision or truncated sequences therefore
recompute mismatching positions. A changed ray clears the valid prefix; a new
scene/map owns fresh state. Queries beyond1024 entries use scalar evaluation.
The map frees cache storage with its reconstruction. Existing angular
invalidation remains in force independently.

The current64-bit layout uses180224 bytes (176KiB) of optional storage, charged
to the reconstruction allocation budget. Allocation or budget failure retains
scalar evaluation without making an otherwise supported scene fail. The existing
`camera_spatial_cache: false` reference setting disables both camera-segment
and source-geometry reuse.

Native tests cover exact nonzero agreement across bands and changed directions,
changed and shortened query sequences, bounded overflow, map lifetimes and
optional-budget fallback. Headless parity also covers a volume overlapping the
convex prism. This optimization does not alter support size, normalization,
visibility, sampling thresholds or convergence decisions.

## Mie phase tables with metric density fields

The spectral calibration request accepts `mie_phase_path` with
`kind: vf3d_density` in the existing box reconstruction mode. The same
full-angle, wavelength-dependent phase table applies throughout the field.
The VF3D scalar density multiplies the declared spectral absorption and
scattering coefficients per metre. The metric field's frame index, time
and file digest are returned in the headless summary.

Supply one phase representation per volume. Continuous/adaptive/kernel
reconstruction modes retain their existing admission rules. The water
heightfield path does not admit a Mie phase table. A constant unit-density
VF3D field reproduces the matching homogeneous Mie volume through the
native headless transport. The Particle Sim recorded-water-spray
qualification additionally exercises spatially varying number density,
grid refinement and exact checkpoint replay.

## Direct single scattering for collimated dust lighting

Set `direct_single_scatter` to `true` inside `participating_volume_v1` to integrate
light scattered once from each finite collimated beam into the camera.
Use `vf3d_density`, the Mie phase table matching the optical curves, and the
chosen reconstruction for the remaining photon collisions. This option supports
the surface-map spectral profile with zero angular source radius and deterministic
spectral bands. Glass and sampled spectral profiles are outside its supported scope.

The camera ray stops at the nearest visible surface. For each illuminated segment,
V3 integrates trilinear density times the per-band scattering coefficient, phase
function and irradiance. It applies extinction along the light and camera paths
and tests the light path for occlusion. The first-scatter radiance is independent
of photon count and gather-cell width. Four-point quadrature integrates each
density interval within the beam. The particle size, reference density and
wavelength range must agree across the field, phase table and optical coefficients.

Photon paths still propagate through every scattering event. Later volume events
use the selected volume estimator. Scattered deposits on receivers use the surface estimator. The normal
headless summary reports the selected mode, first and higher-order scattered watts,
and their separate center-pixel radiances. The linear component film retains its
first- and multiple-scatter channels. Run `make test-headless-spectral-volume` for
the analytic slab, light and camera occlusion, forward energy and admission checks.

## Higher-order reconstruction in recorded dust

For a VF3D density field with a tabulated Mie phase function and direct single
scattering, `reconstruction` accepts `box`, `continuous` and `adaptive`.
The latter two reconstruct the higher-order directional source from normalized
spatial kernels and evaluate the phase at the photon's wavelength and the
camera direction. `cell_m` is a metric gather setting. The VF3D grid spacing
and the particle producer's deposition radius are separate physical scales.

The estimator evaluates the original phase table for each contributing collision.
A narrow directional lobe can still produce bright local patches when only a
few higher-order photons reach the camera. Compare multiple seeds, gather widths
and photon counts. A broader material phase function changes the physical model.

For a collimated light aligned with a nodal grid axis, V3 can reuse exact
trilinear optical-depth integrals. The cache is bounded to one double per node
per illuminated axis for unplaced grids of at most 1,048,576 nodes. Other
configurations use direct integration. Both paths include extinction and
surface shadow checks.
