# Open and scrub a ParticleSim recording

Open a saved optiC scene in a writable project directory. Choose **File → Import ParticleSim recording** and enter the absolute path to the producer’s `replay.json`. The importer creates a new `particle-shot-*/scene.json` beside the current scene and copies the recording assets it needs. A second import creates an independent shot. File → Open scene reopens a saved shot.

Open the **Render** workspace and select **ParticleSim recording** in the timeline. Click a mark to seek directly to a recorded state. **Previous** and **Next** move between marks. Drag the ordinary timeline ruler to scrub through presentation time. The expanded row shows the shot time, selected recorded time, native completed step, material, bounds in metres, sampled trajectory count, and represented particle count. File → Save retains the inspection position. Camera and light authoring use the existing editor controls.

For an offline import into an existing writable parent directory, run from the checkout:

```sh
python3 -B tools/particle_recording.py /path/to/replay.json --parent /path/to/projects
```

The command prints the new scene path. Copy the entire shot directory to relocate it. The default presentation rate is 30 fps. `--fps` accepts an integer from 1 to 240 when the final recorded state aligns with an output frame. The final frame holds the last physical sample. A native step denotes an integration step. The ordinal identifies an exported sample. When the matching original `initial.psa` accompanies the replay in its parent directory, the importer also reads the producer timebase and exposes the native particle tick. The saved sequence uses a rational clock that can express both presentation frames and native steps.

Ordinary inspection resolves the latest recorded time at or before the mapped simulation time. The source marks follow the sequence’s Play and Hold segments. The physical-shutter path still checks every exposure sample against its exact recorded field table. The V3 scene profile contains the exporter’s absorption, scattering, phase table and source instrument. In Render frame choose Disney V3 Spectral and **Surface + volume** or **Scene transport**. A headless request can select the saved scene, V3, and an absolute authored `render.start_frame`. Keep its spectral settings in the scene so camera and material edits use one owner. The frame’s sequence receipt identifies the selected population and density field.

## Admitted data

The importer reads `particle_sim_density_grid_replay_v1` and its sealed per-frame handoffs. It supports the producer’s fixed-population, fixed-material, metric VF3D density profile. It checks file and checkpoint identities, sample ordering and timestamps, grid dimensions and spacing, probe IDs and positions, and integrated represented count. V3 uses the relative number-density field and the optical coefficients supplied at its reference concentration. The producer’s smoothing width, native grid spacing, and the renderer’s integration settings retain their respective meanings.

Save the full shot directory, including `source/`. Changed or missing dependencies prevent admission. Keep the original producer replay for independent reimport or export with a different physical reconstruction.

## Inspect the cloud

In the Render workspace, choose **Both** to see the producer’s sampled particle positions on the density grid. Click a marker to inspect its stable ID, velocity, radius and optical multiplicity. A repeat click cycles coincident markers. The selection follows that ID as you scrub. Enable **Trail** to connect its positions over the preceding three recorded intervals. The trail uses the source history even after a backward seek. Marker sizes stay constant on screen. The dust recording contains eight probes, each representing 30,000 physical particles.

**Density** shows the column density summed along the viewing axis. **Probes** shows only the sampled positions. Click **XZ**, **XY** or **YZ** to cycle to the next plane. The axes run right and up, in the order shown. Each grid node occupies the centre of one displayed cell. All samples and planes use the same logarithmic colour scale. The dark end is zero and the bright end is the displayed saturation value in particles per square metre. This display measures the saved field. Use an optical check to see how the shot’s lights illuminate it.

During a scrub, **Visible** identifies the field on screen and **Requested** identifies the recording sample at the playhead. The reader can skip intermediate requests. **Scene view** returns to the ordinary camera and lighting editor. **Cloud view** restores the inspection plane.

## Render a pinned observation

1. Seek to a recording mark and wait for the visible and requested times to agree.
2. Choose **Pin playhead**. The pin keeps the exact authored frame and subframe. You can move the playhead before rendering.
3. Choose **Optical check** to render a single sharp Disney V3 frame at the frame panel’s dimensions with the shot’s saved transport settings. **Open still** opens the verified image. Editing the shot requires a fresh pin.
4. Inspect the job under `.optic-renders/` beside the shot. Its `recorded_observation` records the native step, replay, field, population and phase identities, camera pose and spectral sources.

For a matching native headless still, use the same saved scene, dimensions and V3 profile. For example, at 24 fps, `"start_frame": 2, "recorded_subframe": [2, 5]` lands at exactly 0.1 seconds. The numerator must be nonnegative and less than the positive denominator. This option is supported for one recorded frame and one temporal sample. The output frame retains the integer frame number. Use separate output directories for different subframes of that frame.

## Verify a recording

Run `python3 -B tests/integration/test_particle_recording_import.py /path/to/replay.json` against the three-second ParticleSim dust recording to exercise sparse import and failed-import cleanup. The native workspace acceptance runner also provides `--particle-recording` for File import, timeline marks, Hold, Undo and fresh-process reopening. Set `OPTIC_PARTICLE_RENDER_PROOF=1` during the reopen check to render frame 30. Supplying `OPTIC_PARTICLE_REFERENCE_BMP` checks its bytes against the producer’s retained one-second frame.

The native workspace runner accepts `--cloud-view` for spatial selection, three full-window captures, two projection controls, scrub measurements and two pinned optical checks. Run it in a writable test directory on a copy of the three-second shot. Compare its captured projection pixels with the source through `python3 -B tests/integration/check_particle_cloud_view.py <shot>/source <capture-directory>`. Use `--cloud-fraction` with a 24 fps import of the same recording to check the 0.1 s pin.

## Relight and measure a recorded cloud

In the Render workspace, choose **Beam lamp** to see the origin of a recorded collimated beam in metres. The axis buttons move it by 1 cm. Hold Shift for a 10 cm step. The control moves all co-located strata together and preserves their spectra, directions and aperture. The edit participates in Undo, Save and the usual pin invalidation. For a receiver comparison, place a matte plane across the beam, keep the camera and exposure fixed, and compare the same receiver patch with clear air. Use a second camera on the held field to inspect the effect of view direction.

The linear V3 recorded-volume exposure gives separate XYZ values for total radiance, direct light, light scattered onto the receiver and light scattered towards the camera. Compare receiver transmission using the direct Y channel divided by the same pixel in clear air. A false-colour loss image can make small physical changes visible. Keep its scale fixed, label it, and retain the native beauty frame alongside it.

## Render a ParticleSim statistical population

ParticleSim can deposit a weighted trajectory population onto a number-density grid.
Pair each native density export with the exact checkpoint used to produce it. To
combine synchronized layers of the same optical material, repeat the layer argument.

```bash
python3 tools/import_population_density.py \
  --layer near.density near.psa --layer far.density far.psa \
  --reference-number-density 476190.476190476 --output overlap.vf3d > overlap.json
```

The example reference value is in grains per cubic metre. Choose the value at
which the scene's spectral extinction and scattering coefficients were calculated.
The VF3D density multiplies those coefficients. Use the same grain size and optical
material for every layer. The importer checks each checkpoint digest, grid spacing,
metric axes, sample time, diameter, material density and integrated particle count
and mass. Supply a fresh output path. The JSON receipt binds the output grid to
the contributing checkpoints. Point the saved spectral profile at the VF3D and
its native frame index. This per-frame workflow also supports saved inspection
requests for independent camera poses.

## Recorded impacts on a coated floor

`tools/import_floor_motion.py` imports a saved `particle_sim_floor_motion_v1` single-patch run. Supply the expected SHA-256 from the producer's receipt, the matching native scenario JSON, a ParticleSim executable and the producer tools directory. The importer checks the scenario bytes and live scenario identity, reads the body poses from the native solver and writes a new self-contained scene under the selected parent.

```sh
python3 tools/import_floor_motion.py \
  --motion /path/to/still.json.gz --sha256 "$MOTION_SHA256" \
  --scenario /path/to/bounce.json --particle-tools /path/to/particle_sim/tools \
  --particle-binary /path/to/particle_sim --parent /path/to/projects
```

Open the resulting `scene.json` and expand the ParticleSim track. The cloud inspector shows current surface, airborne and cumulative returned mass in mg. **Floor load** shows the surface grid in plan view. Orange denotes depletion and teal denotes accumulation relative to the starting load. **Density** shows the existing airborne column projection. The source run, scenario-matched poses, population snapshots, phase function and VF3D frames travel with the scene. The adjacent `request.json` renders the first flight through the native headless interface.

The reference scene uses a fixed grazing camera and a broad collimated light. The moving black sphere is an opaque optical reference in the V3 photon-map path. Its radius and center come from the selected saved state. The floor uses neutral checker reflectances of 0.16 and 0.38, blended toward 0.82 by `1 − exp(−local_loading / initial_loading)`. These are synthetic display parameters. The airborne surrogate uses the producer's spherical-grain Mie calculation, a 20 µm diameter for the reference run and a complex index of 1.5 + 0.01i. Cloud-in-cell deposition conserves represented grain count on the 1 mm metric grid. A height comparable to one grid interval has limited optical resolution.

A single clock selects the coating, field and ball. Regular observations are held until the next saved observation. The importer keeps every fourth millisecond of the reference run, the five review times and both sides of each impact. The pre-impact observation ends at the first microsecond tick at or after impact. The first post-impact sample starts at that tick. The exact producer time is retained in the population document. Sharp stills, backward seeks and physical shutter strata all select from this table. A simulation-domain shutter requires the evaluated sequence time to agree with the requested world time at every stratum. The example's 200 fps timeline puts 41 ms at frame 8 plus 1/5. The reference importer supports a horizontal Z-up floor, a single uniform rectangular patch, one native sphere and the synthetic powder material.


For a shaded sphere in a recorded floor scene, a population's `floor_state` can provide
`ball_albedo_rgb` as three linear reflectance values from 0 to 1. The spectral
map evaluates collimated direct light on the sphere normal and attenuates
both light and camera rays through the recorded field. The sphere remains
opaque to mapped photons. Omitting the color retains the black reference.
An optional `substrate_reflectance` from 0 to 1 replaces the checker base with
a uniform floor. Both controls are part of the sealed population snapshot.

For a direct-light inspection, set both `direct_single_scatter` and
`single_scatter_only` to true in the recorded VF3D participating volume.
This view retains extinction, directly lit surfaces and light scattered once
toward the camera. It skips photon deposition. Omit `single_scatter_only` to
include the usual photon estimate for indirect light.

Elongated VF3D recordings can use more than 129 samples on an individual
axis. Each dimension must have at least three samples. The total field is
limited to 129³ samples, and the combined size of the XY, XZ and YZ density
projections is limited to 3 × 129² pixels. These budgets apply to the
recording importer and the editor's cloud inspector. The per-file byte and
sequence limits also apply. For direct single-scattering inspection, the
`box` photon reconstruction setting avoids allocating a continuous photon
lattice. The direct light integration still samples the recorded density.

### Fine powder coating for recorded V3 film

A population's `floor_state` may include `powder_coating_v1`. Its `side` is
an integer from 2 through 256. The row-major `projected_area_ratio` array
contains one nonnegative finite value per cell, ordered x-fastest, over the
same rectangle as the coarse floor. Each value is the sum of the settled
grains' projected cross sections divided by the cell area. The positive
`reference_area_per_volume_m_inv` is the cross section per unit volume used
to normalize the coating coefficients. For a reference
number density N and reference grain diameter d, this value is N π d² / 4.

The V3 recorded photon-map film samples the fine coating bilinearly at cell
centres. By default it uses the volume's wavelength-dependent scattering and absorption
to evaluate a finite two-flux diffuse layer over the matte substrate. The
optical thickness is the local projected area ratio times the sum of those
coefficients divided by the reference area per volume. A bare cell returns
the substrate reflectance. This approximation treats a locally packed layer
as diffuse. Airborne grains retain the recorded volume phase function.
The coarse relative loading remains available for the inventory inspector
and provides the legacy film appearance for recordings without the fine map.

### Independent coating coefficients

A recorded population can supply a separate pair of spectral curves in
`floor_state.powder_coating_v1.spectrum_v1`. For example, this synthetic
coating uses a reference projected area per volume of 1 m⁻¹.

```json
{
  "side": 2,
  "projected_area_ratio": [0.0, 0.5, 1.0, 2.0],
  "reference_area_per_volume_m_inv": 1,
  "spectrum_v1": {
    "sigma_a_per_m": [[380, 0.25], [550, 0.20], [780, 0.15]],
    "sigma_s_per_m": [[380, 1.70], [550, 1.80], [780, 1.90]]
  }
}
```

Both arrays are required and no other keys are accepted inside
`spectrum_v1`. Each curve contains 2–32 pairs of vacuum wavelength in nm
and coefficient in m⁻¹. Wavelengths increase strictly from 380 to 780.
Coefficients must be finite numbers in [0, 10¹²]. optiC interpolates each
curve linearly. Invalid curves or an explicit null fail the selected sample
during native frame preparation. Omission retains the original volume
coupling. Reseal the population and downstream hashes after a change.

To derive each coefficient for a homogeneous mix, weight its absorption or
scattering efficiencies by each size's projected share of **settled** area,
sum, and multiply by the coating reference area per volume. Adjust that
reference only together with both coefficient curves. For a given local
area ratio, scaling all three by the same factor leaves optical thickness
unchanged. The coating curves and reference can differ from the airborne
ones. The air still attenuates incoming and outgoing light, so a change to
the plume can alter visible floor brightness.

The curves apply across the entire fine map in that sample. Spatial sorting
within the deposit, roughness and packing-dependent scattering remain
unresolved. The two-flux response saturates with optical thickness.
A thick deposit adds no geometric relief. The focused
`test-spectral-floor-coating` target exercises fallback, independent curves,
interpolation and invalid inputs.

### Clip density to the replay floor and ball

For a recording with `floor_motion_v1`, the population's `floor_state`
can include `"fluid_support_v1": true`. This switch applies to that
sample. It uses the same world-space `center_m` and `radius_m` as the
recorded opaque sphere and the horizontal plane at z = 0 m. It requires
the recorded VF3D film, world-space nodal samples, `reconstruction` set
to `box`, and both `direct_single_scatter` and `single_scatter_only`
set to true. Unsupported configurations fail during frame preparation.
The flag must be a JSON boolean. Omitted and false retain the original
field and digest behavior. Reseal the population and dependent manifests
when changing the flag or the sphere pose.

Density equals the ordinary trilinear sample where z ≥ 0 and distance
from the center is at least the radius. Elsewhere it is zero. A stored
grid coefficient inside the ball can contribute to a valid sample outside
it. The renderer therefore clips the interpolated function. The ray
iterator splits integration intervals at the plane and the near and far
sphere intersections before evaluating density. This preserves narrow
fluid segments even when a full interpolation stencil cannot fit the
gap. The opaque sphere visibility check remains separate.

Camera attenuation, direct scattering and shadow columns use the same
support. Cached camera segments hold the clipped intervals. Clipping
disables the cardinal-light prefix sum because that shortcut integrates
raw node values. Shadow integration can therefore cost more. The volume
digest includes the enabled support convention and the sphere geometry.

The producer must normalize contributions against the surviving fluid
volume of each interpolation basis. Simply enabling the flag on an old
unrestricted density field can reduce integrated optical area. Preserve
the population, record the physical reconstruction width, and check
integrated count, mass, projected area, spatial moments and convergence
before using the result. Raw VF3D inspection outside this film route
still shows the underlying coefficients. This version does not describe
additional walls, general mesh obstacles or multiple-scattering transport.

From the optiC checkout, select a fresh absolute physical build path and
run the focused test without rebuilding the headless executable.

```sh
make -f Makefile -f tests/spectral_fluid_support.mk \
  BUILD_DIR_BASE="$fresh_root" test-spectral-fluid-support
```

The test exercises the trilinear sampler, analytical optical lengths,
subcell gaps, exact contact, tangent rays, a sphere chord inside one
voxel, camera segment reuse and shadow prefix selection.

### Thin airborne cells in a floor replay

In a recorded box-reconstructed, direct single-scatter film with
fluid_support_v1 enabled, floor_state may contain thin_layer_v1.
It stores additional airborne extinction density. Give it exactly four
fields. The side (2–256) subdivides the existing floor extent along
both horizontal axes. The layers (1–64) start at Z = 0 with uniform
dz_m (10 nm–2 mm). The cells array holds 1–65,536 strictly increasing
pairs [index, density]. Use zero-based index x + side × (y + side × z).
Density is projected area per volume divided by the airborne reference
area per volume, encoded as a positive float. The horizontal pitch must
be at least 1 µm. Keep occupied cells entirely inside the volume and
outside the solid. Omit the object when empty.

Keep settled, rolling and sliding powder on the coating. Assign airborne
grains to either a whole thin cell or the normalized clipped VF3D,
including sphere-cut cells in the latter. Never duplicate a contribution
across both. Rays sample the piecewise constant layer in addition to
the background. The prepared replay owns the layer for the life of the
film. Use single-film headless replay. Progressive thin-layer sampling
is unsupported. Verify a populated frame by removing only this key in
a diagnostic copy and checking that camera pixels change. A volume
file hash by itself cannot establish the presence of this layer.
