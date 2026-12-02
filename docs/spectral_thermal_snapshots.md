# Disney V3 Growth surface and ember snapshots

Ordinary Disney V3 can render up to two mapped GrowthSim burn grids and one
resolved Particle Sim ember in the same saved scene. These inputs use the existing
spectral surface path for camera hits, illumination and shadows. The local
headless request and desktop renderer use the same profile.

## Attach a Growth surface

Put `growth_surface_v1` under
`extensions.ray_tracing.spectral_transport_v1.surface_path_v1` in a metric
runtime scene, or under `spectral.surface_path_v1` in a headless v2 request.

```json
{
  "growth_surface_v1": {
    "object_id": "fire-bed",
    "origin_m": [0, 0, 0],
    "cell_size_m": 0.25,
    "width": 2,
    "height": 2,
    "sampling": "node_centered_clipped_dual_area",
    "nodes": [
      [1, 0, 0, 0, 300],
      [0.4, 1, 0.5, 0.2, 1800],
      [0.9, 0, 0.1, 0, 300],
      [0.3, 0.6, 0.5, 0.3, 1500]
    ],
    "emissivity": 0.8,
    "source_time_us": 400000,
    "checkpoint_sha256": "<64 lower-case hexadecimal digits>",
    "temperature_provenance": "authored_optical"
  }
}
```

The node order is row-major with X fastest. Each row contains normalized fuel,
burn, char and ash/residue fractions, then temperature in kelvin. All fractions
are in [0,1]. The dimensions are 2–33 nodes per axis. Bind the grid to an opaque
XY plane facing +Z with +X and +Y axes, with its lower corner at `origin_m`.
Its sides are `(width - 1) * cell_size_m` and
`(height - 1) * cell_size_m`. A mismatched world footprint fails preflight.

With `node_centered_clipped_dual_area`, each node is constant across its clipped dual cell. Interior nodes cover a full
cell, edge nodes half a cell, and corners one quarter. Both a hit and a light
sample use the cell at that exact position. Travel from the source uses the
existing area-to-solid-angle conversion. The source radiance is Planck
radiance times emissivity and the node's burn fraction. The mapped reflective
material is scaled by `(.55 + .45*fuel) * (1 - .7*char) * (1 - .2*ash)`.
These coefficients describe an authored appearance response. GrowthSim's
normalized ignition heat does not supply a physical temperature.
A snapshot exported by a thermal-solid solve may declare
`temperature_provenance: "thermal_solid_model"`. The source digest and time
still bind the supplied temperatures to the producer snapshot. The label
does not rescale or otherwise change their optical evaluation.

Set `sampling` to `node_centered_bilinear` for continuous reconstruction of
reflectance and emitted radiance at the hit or light-sample position. Each
corner contributes its evaluated spectrum. For emission, this preserves
the rectangular grid's clipped dual-area integral at each wavelength.
Both modes use the same checkpoint nodes and simulation spacing.

For separate fuel, char and ash response, add the optional
`material_response_v1` object to the Growth attachment.

```json
{
  "fuel_reflectance_scale": 0.42,
  "char_reflectance_scale": 0.10,
  "ash_reflectance_scale": 0.97,
  "ash_emission_scale": 0.12
}
```

All four values are required and lie in [0,1]. Ash occupies its node fraction
first. Char is limited to the remaining coverage, which it shares with exposed
fuel. Coverage-weighted scales multiply the base spectral reflectance.
The burn fraction used for Planck emission is multiplied by
`(1 - ash) + ash * ash_emission_scale`. This applies to camera rays and
surface light samples. With this object, the receipt reports the four
coefficients and the emission-weighted burn area. Omitting the object selects
the original response.

For a reusable textured material, add this optional object inside
`material_response_v1`.

```json
{
  "residue_palette_v1": {
    "warm_rgb": [0.62, 0.32, 0.15],
    "char_rgb": [0.036, 0.024, 0.015],
    "ash_rgb": [0.29, 0.26, 0.22],
    "heating_start_k": 450,
    "heating_full_k": 900
  }
}
```

RGB components are linear reflectance values from 0 to 1. The warm
spectrum tints the mapped exposed fuel from its cold reflectance scale
using a smoothstep over the temperature interval. Char and ash contribute
absolute diffuse spectra weighted by their coverage. The three scalar
reflectance scales continue to control the specular response. Emission
uses the same burn, ash and temperature as above.

To attach two pieces, use `growth_surfaces_v1` with an array of one or two
complete attachment objects. Each entry binds a unique plane and carries its
own checkpoint, sampling mode and material response. Set one of
`growth_surface_v1`, `growth_surfaces_v1` or `surface_emission_v1` per profile.
Each emitting plane enters light selection independently.
A grid without active burn still contributes its mapped reflective state.
The receipt reports the footprint, burn-weighted area, checkpoint identity
and temperature provenance.

## Attach an ember

Put `ember_sphere_v1` in the same profile with these fields.

```json
{
  "ember_sphere_v1": {
    "id": "ember-17",
    "center_m": [0.7, 0.5, 0.27],
    "radius_m": 0.0003,
    "temperature_k": 318.74,
    "emissivity": 0.8,
    "lifecycle": "airborne",
    "source_time_us": 1400000,
    "checkpoint_sha256": "<64 lower-case hexadecimal digits>",
    "temperature_provenance": "particle_sim"
  }
}
```

The metre-scale radius is bounded to 1 µm–1 m. The unique ID is independent
of scene mesh objects. Temperature is in 250–4000 K, with either
`particle_sim` or `authored_optical` provenance. An airborne sphere has a
diffuse emitting exterior and absorbs intersecting rays. It casts a shadow
even when emissivity is zero. The lighting estimator samples its finite area
even when the projected sphere is smaller than a pixel. Camera coverage
remains sample-dependent at that scale. Queued and landed records carry their
source metadata and omit the airborne sphere from traversal. A landed
particle representation with updated contact temperature is a later scope.

The profile admits one plane emitter and one ember alongside enabled authored
native lights. It uses opaque V3 transport in vacuum or with a [thermal grid](spectral_thermal_volume.md),
with a fixed per-path source budget and no implicit compatibility lamp. The integrator handles
reflection, visibility and light/BSDF weighting through that route. The
inline snapshot metadata and fields survive ordinary scene Save and reopen.
The renderer validates structure and geometry. The producer projection below
checks the actual retained source records.

## Project producer inputs

`tools/export_thermal_snapshot.py growth --help` shows the paired tick-zero and
accepted GrowthSim bundle inputs. Supply the matching GrowthSim scripts
directory. The tool uses GrowthSim's bundle validator and decoder, derives fuel
fraction relative to the initial load and normalizes ash as residue. Supply
the assumed optical temperature explicitly.

`tools/export_thermal_snapshot.py ember --help` accepts a result created by
Particle Sim's finite contact replay tool and selects one accepted window through
that tool's `inspect` command. Supply the radius from the source experiment.
The emitted record retains the launch ID, pose, checkpoint and accepted window
time. It uses the recorded kelvin value by default. An explicit
`--temperature-k` is labeled `authored_optical` for optical controls. The
tool writes a fresh JSON fragment ready to merge into the saved V3 profile.

`make test-headless-spectral-thermal-snapshots` exercises mapped emission and
reflection, grid-refinement invariance, the finite sphere's radiance, subpixel
lighting, motion, lifecycle, occlusion and invalid input. The native spectral
integration runner accepts `--thermal-snapshots GROWTH_JSON EMBER_JSON`
for profile Save, reopen, cancellation and headless parity.
