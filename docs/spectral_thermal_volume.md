# Disney V3 thermal volume

A saved ordinary V3 scene can attach one axis-aligned, cell-centred thermal
volume. Ray visibility, extinction, absorption, scattering and emission use
the same grid in the desktop and headless paths. A thermal plane, a GrowthSim
surface, or a resolved ember can illuminate the medium. Luminous cells can
illuminate opaque surfaces and scatter light in smoke.

## Saved profile

Put `thermal_volume_v1` under
`extensions.ray_tracing.spectral_transport_v1.surface_path_v1` in a metric
runtime scene. A headless v2 request can use the same block under
`spectral.surface_path_v1`. Set the integrator to `disney_v3_spectral`.

```json
{
  "thermal_volume_v1": {
    "id": "flame",
    "bounds_min_m": [0, 0, 0],
    "bounds_max_m": [0.4, 0.4, 0.8],
    "dimensions": [1, 1, 2],
    "sampling": "cell_centered_constant",
    "temperature_provenance": "authored_optical",
    "g": 0.2,
    "cells": [
      [1.1, 0.2, 1.0, 1800, false],
      [0.3, 0.4, 0.0, 350, false]
    ]
  }
}
```

- Cell order is X fastest, then Y, then Z. Bounds are the outside grid faces.
  Dimensions are 1–32 per axis, cell widths are at least 0.1 mm, and the
  maximum domain width is 100 m per axis.
- Rows contain absorption, scattering and emission coefficients in inverse
  metres, followed by temperature in kelvin and a Boolean solid mask.
  Coefficients are nonnegative gray values up to 10000 per metre, stored as
  binary32. Temperature is 250–4000 K. A true mask requires all three
  coefficients to be zero. Render actual solid boundaries as scene geometry.
- Emission is isotropic. At the sampled wavelength it is the emission
  coefficient times Planck radiance, per metre along the ray. Absorption
  and scattering independently contribute to extinction. The
  Henyey–Greenstein anisotropy `g` is in [-0.95,0.95].

Use `cell_centered_constant` for the original exact uniform-cell
integrals. The opt-in `cell_centered_trilinear` mode reconstructs absorption,
scattering and the wavelength-resolved emission density from cell centers.
It interpolates spectral radiance after evaluating each cell's Planck
spectrum. Solid and outer boundaries are closed, and reciprocal weights
preserve each field's volume integral before attenuation. The renderer
integrates optical depth along half-cell segments, solves for the scattering
location in the reconstructed field, and uses interval-averaged coefficients
for the attenuated emission integral. The mode leaves the original cell
values and simulation resolution intact.

The volume coexists with one thermal plane or mapped Growth grid, one resolved
ember, and enabled authored native lights. The profile omits the compatibility
lamp. A zero-emission grid still supports absorption and scattering. The
ordinary homogeneous medium, legacy photon-volume profiles, explicit spectral
lamp instruments, smooth glass and specialized homogeneous scatter proposals
are separate routes. Preflight refuses these combinations.

## Transport and readback

For each ray, grid traversal clips against the first opaque intersection and
splits the path at cell faces. Each cell's transmittance and integral of
emission are evaluated analytically. A purely absorbing grid uses deterministic
Beer–Lambert attenuation. A scattering grid samples the same piecewise optical
depth to locate a collision, choosing absorption or scattering from the local
coefficients. Incident rays to solid lights use exact cell-wise transmittance.
See [the equation of transfer reference](https://www.pbr-book.org/4ed/Light_Transport_II_Volume_Rendering/The_Equation_of_Transfer).

Camera and delta continuation rays own direct line-integrated emission. At a
non-delta surface or scattering vertex, one angular light sample estimates
incident emission from the grid. Its cone encloses the emitting cells, and it
can become a full-sphere proposal near the source. The estimate integrates
visible emission along the sampled ray, including attenuation and clipping,
and divides by its solid-angle PDF. The following BSDF or phase continuation
does not add that same ballistic volume emission. This partition allows both
directly viewed flame and flame-lit receivers in a single film.

The `thermal_volume` receipt reports bounds, dimensions, mask and emitter
counts, scatter events, and line-integrated and angular light counts. A
luminous grid also appears in the source list. The existing `volume` linear
component counts contributions with a real scattering event. A directly
visible flame with zero scattering is reported in `direct`. The raw linear
components retain their existing recombination.

Authored grids declare `temperature_provenance: "authored_optical"`.
For an accepted PhysicsSim temperature grid, use
`temperature_provenance: "physics_sim"` and provide both `source_time_us`
and the lowercase SHA-256 `checkpoint_sha256` of the source observation.
The transport receipt reports the binding. The field adapter verifies the
checkpoint and projects any authored optical coefficients before saving.
The temperature provenance does not specify how those coefficients were
calibrated.
The editor profile read/set command has its existing 48 kB profile budget.
For larger inline grids, author the saved scene file and use the ordinary
scene open and render workflow.

## Verification

`make test-headless-spectral-thermal-volume` runs the analytic slab,
refinement, layered and masked controls, solid-lit smoke, flame-lit surfaces
and smoke, and wall occlusion. The native spectral integration runner accepts
`--thermal-volume VOLUME_JSON` with the saved block, optionally together with
`--thermal-snapshots GROWTH_JSON EMBER_JSON`, for scene Save, reopen and
headless parity.

## Separate reacting-flow inputs

An opt-in `reacting_optics_v1` object on `thermal_volume_v1` gives each saved
cell separate reaction, hot soot and smoke inputs. With this object, each
row is `[reaction_w_m3, hot_soot_kg_m3, smoke_kg_m3, gas_temperature_k, solid]`.
The input grid retains one checkpoint, sampling mode, and common gas temperature.
The accepted rows for a masked solid have zero reaction, hot soot, and smoke.

For example, the following object defines the optical coefficients.

```json
{
  "reaction_emission_m2_per_w": 0,
  "soot_mass_absorption_m2_per_kg": 12000,
  "smoke_mass_extinction_m2_per_kg": 4000,
  "smoke_single_scatter_albedo": 0.72
}
```

Hot soot is assumed to be at the gas temperature. Its absorption coefficient
is concentration times the mass absorption coefficient, and the same
coefficient multiplies Planck radiance for its thermal emission. Smoke
extinction divides into absorption and scattering using the single-scattering
albedo. A nonzero reaction coefficient maps heat release to an optional gray
emission contribution at the gas temperature. It is an authored optical
response and has no effect on the gas solve. A zero coefficient is useful
for a soot-only thermal view.

The three projected coefficients must each fit the existing range from 0 to
10,000 per metre. Native transport uses their sum in the same constant or
trilinear integration path. The render report records all four optical
settings and counts the nonzero input cells for each field. Legacy rows
retain their meaning when the object is omitted.

## Visible gas emission

Set `reacting_optics_v1.visible_gas_emission_v1` to add an independent,
isotropic source with a prescribed visible spectrum.

```json
{
  "visible_fraction": 0.001,
  "spectrum_id": "authored-CH-431nm-proxy",
  "relative_spectrum": [[380, 0], [426, 0], [431, 1], [436, 0], [780, 0]]
}
```

The piecewise-linear table takes 2–32 increasing vacuum wavelength knots
with endpoints at 380 and 780 nm and relative ordinates in [0,1]. The
renderer normalizes its positive integral to one. The per-wavelength source
is reaction heat release in W/m³ times the visible fraction and normalized
spectral density, divided by 4π for isotropic emission. The fraction lies in
[0,1]. A positive fraction requires `reaction_emission_m2_per_w` to be zero.
The gas spectrum contributes alongside the two independent soot and smoke
mappings. It is evaluated before reconstruction and carried along the same
camera, receiver, and scatter paths. The wavelength proposal retains support
across the visible range and assigns part of its probability to the band.

The example is an authored control. A measured mapping needs a
continuum-subtracted spectrum and an absolute band-radiance comparison at
the source conditions. Heat release is a proxy for the spatial distribution
of emission where excited-state concentrations are unavailable. It does not
supply gas opacity, change the gas temperatures, or transfer energy to the
simulation. The receipt identifies the spectrum, fraction and active cells.

## Bounded cell assets

An ordinary saved V3 scene can reference up to 64 cells per axis with
`cells_asset_v1` in place of `cells`. The inline form still admits 1–32 cells
per axis.

```json
{
  "cells_asset_v1": {
    "path": "thermal-fields.bin",
    "encoding": "f32le_fields_u32le_mask_v1",
    "sha256": "<64 lowercase hexadecimal digits>"
  }
}
```

Each exact 20-byte record holds the same four numeric fields as the inline
row, in little-endian IEEE binary32, followed by a little-endian unsigned
32-bit mask of 0 or 1. Cell order, bounds, units, field admission, mask
rules and accepted source identity are the same as for inline storage.
Choose one storage form. The engine checks the payload size, contents and
digest before accepting the profile, then checks the bytes used to fill
frame-owned storage. The largest admitted payload is 5 MiB. The volume
receipt records its digest and byte count.

Resolve the asset relative to the saved scene's directory, or to the
request directory for a profile defined in the request. Keep the scene
and asset together when relocating them. Local headless and ordinary
native rendering use the same grid transport. Cross-directory Save As
dependency copying, portable worker bundles, and distributed playback of
this asset need separate qualification.

The thermal volume regression covers band-integrated slab and receiver
radiometry, smoke attenuation, shadows, source-off parity, and a larger
sealed asset with invalid-input controls.
