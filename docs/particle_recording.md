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

Save the full shot directory, including `source/`. Changed or missing dependencies prevent admission. Keep the original producer replay for independent reimport or export with a different physical reconstruction. The inspection marks in this work order describe recorded states. Spatial probe overlays and the density visualization are the next work order.

## Verify a recording

Run `python3 -B tests/integration/test_particle_recording_import.py /path/to/replay.json` against the three-second ParticleSim dust recording to exercise sparse import and failed-import cleanup. The native workspace acceptance runner also provides `--particle-recording` for File import, timeline marks, Hold, Undo and fresh-process reopening. Set `OPTIC_PARTICLE_RENDER_PROOF=1` during the reopen check to render frame 30. Supplying `OPTIC_PARTICLE_REFERENCE_BMP` checks its bytes against the producer’s retained one-second frame.
