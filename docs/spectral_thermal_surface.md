# Disney V3 thermal surface

A saved ordinary V3 scene can bind one opaque plane or triangle mesh as a diffuse
thermal emitter. The same surface appears in camera and continuation rays and
illuminates other objects through V3's surface path. It keeps its ordinary
opaque reflective material. A native light authored in the scene can coexist
with the patch.

For a mapped burn grid or a resolved ember, see [thermal snapshots](spectral_thermal_snapshots.md).

## Saved profile

Place this profile at `extensions.ray_tracing.spectral_transport_v1` in a
metric runtime scene with a plane object named `heater`. For a headless v2
request, the same JSON can be supplied in `spectral`. Use
`integrator_3d: "disney_v3_spectral"`.

```json
{
  "quality_profile": "surface_path_v1",
  "exposure": 0.028,
  "surface_path_v1": {
    "samples": 96,
    "max_depth": 3,
    "surface_emission_v1": {
      "object_id": "heater",
      "temperature_k": 1800,
      "emissivity": 0.8
    }
  }
}
```

The three fields above are required. Optional boolean `two_sided` defaults to false. Temperature is a uniform authored value in
250–4000 K. Emissivity is a wavelength-independent fraction in [0,1].
Zero keeps the geometry and material and suppresses the thermal contribution.
The plane must have orthogonal axes and dimensions from 0.0001 to 100 m. Its
geometric front defines the emitting side. A mesh uses winding for its front face and world-space triangle area for sampling.
The object ID must resolve to one primitive and be distinct from enabled light IDs.

A scene with this block uses its enabled authored native lights and the patch.
The scene compatibility lamp is omitted for this profile, so an empty ordinary
light list gives a patch-only scene. An attached patch supports opaque transport in vacuum or with a
[thermal grid](spectral_thermal_volume.md). A uniform emitter can also accompany an explicit spectral area light or one closed smooth-glass mesh.
With glass, unassigned opaque parts use their authored materials. Mixed-source glass paths
use path continuation. An explicit positive caustic pass count requires the single-area-light,
matte-receiver photon-map configuration. The ordinary homogeneous medium has a separate profile. An omitted block preserves the existing
illumination policy.

## Optical meaning

At each sampled vacuum wavelength, the surface radiance is Planck radiance at
the authored temperature times emissivity, in W·m⁻²·sr⁻¹·nm⁻¹. V3 integrates
380–780 nm through its CIE observer. The profile exposure changes display
conversion. The raw XYZ film and path diagnostics use the unexposed transport
values. Reflection and gray emissivity are independent authored inputs.

The sampled plane and a ray hit share the same emitted radiance, geometric
area and solid-angle probability. Ordinary next-event and BSDF sampling are
combined with multiple importance sampling. Preflight and render receipts list
the source ID, area, temperature, emissivity, sidedness and provenance.
`thermal_surface_hit_events` counts emitting surface hits, including paths
that subsequently reflect. It is separate from the termination ledger.

## Verification

Run `make test-headless-spectral-thermal-surface` in a fresh build root.
It checks two temperatures against independent Planck integration, exact gray
scaling, the dark back face, cast light against a finite-area integral, wall
occlusion, source coexistence, and saved/request identity. The native
integration runner accepts `--thermal` to exercise Save, reopen, render,
cancellation, and headless parity with an emitting scene.

Run `tests/integration/test_headless_spectral_mesh_emitter.py --cli <binary> --output <fresh-directory>` for equal-area plane and uneven-mesh parity, including backface and two-sided emission.
