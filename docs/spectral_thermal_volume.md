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
  Dimensions are 1–16 per axis, cell widths are at least 0.1 mm, and the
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

The first profile is an authored optical grid. A simulation-driven field
handoff must supply accepted geometry, timing and physical or explicitly
prescribed source fields.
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
