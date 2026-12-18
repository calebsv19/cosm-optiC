SDL Menu Guide
==============


### Starting a 3D Deep Render

Select a runtime scene, check the output folder and use Frame Limit 1 for a
still. Start checks the scene and saves settings before it closes the menu.
The native tiled worker prepares the actual frame at its effective display
resolution before showing the render window. A saved single frame stays on
screen until Escape or Close unless Auto MP4 is enabled.

Disney v2 supports older transparent materials and ordinary atmosphere.
For Disney V3 Spectral, V3 Samples per Pixel (1–512, initially 8) and V3 Path
Depth (1–12, initially 6) apply to unprofiled scenes in asynchronous Deep
Render. A scene's own spectral profile takes precedence. The work limit
includes render pixels, samples, depth, glass reserve and branches. Increase
3D Render Scale to trace fewer pixels. On spectral preparation errors,
Select Disney v2 returns to the menu without starting another render.

Opening a runtime document in Scene Editor leaves its source untouched.
Save writes the current runtime v1 marker if missing and upgrades legacy
light timeline v1 progress tracks to v2. Legacy Line Drawing NP2 exports
may repeat identical producer metadata. A repeated object count is accepted
only when the effective count matches the object list. Conflicting mesh
references and unsupported declared versions remain errors. Use the runtime
export for rendering. An authoring project alone is not a runtime export.

Layout overview (left → center → right):
- Left pane: mode-aware render controls, integrator/source controls, expanded
  scene list, scene roots, and volume/atmosphere controls.
- Center panes: Renderer Controls, Data I/O + Batch, then Frame Resume.
- Right side: Render Settings sliders plus scene/editor/start/preview route actions.
- Footer: Exit w/o Saving, Restore Defaults, and Save, starting to the right of the left pane.

Buttons (top to bottom)
-----------------------
**Left column**
- Interactive Mode: legacy `2D` quick-light sandbox; hidden as a primary
  control in native/compact `3D`.
- Deep Render / 3D Render: enable offline/deep render settings.
- Async Render: opt into the native tiled `3D` Deep Render worker/session path.
  It is off by default; unsupported routes and dynamic volume/water selection
  retain the synchronous Deep Render path.
- Bounce / Bounce Mode: toggle bounce animation for deep render playback.
- Auto MP4: auto-generate MP4 after deep render finishes.
- Integrator: cycles Forward Light ↔ Hybrid (Camera Path) ↔ Direct Light (LOS-only).
- Roulette: toggle Russian roulette termination (used by forward lighting).
- BSDF: Lambert ↔ GGX when Hybrid integrator is active.

**Center column**
- Forward Falloff: cycle falloff model (Quadratic → Linear → None).
- Tile Renderer: toggle tiled renderer on/off.
- Tile Preview: show tiles as they complete during hybrid renders.
- Disney Denoise: toggle Disney-only native `3D` denoise.
- Top Fill: toggle the native `3D` overhead fill light.
- Upscale: cycle native `3D` upscale mode (`OFF` → `Nearest` → `Bilinear`).
- Light Height: cycle the native `3D` light-height preset.
- Data I/O + Batch: owns render-frame root, video-output root, batch frame/video
  actions, and the scene-only worker queue export action.
- Frame Resume: owns resume-existing, start-frame editing, next-existing
  readback, and future frame-inventory diagnostics.

**Right column**
- Scene Editor: opens the scene editor window.
- Editor Mode: cycles Path ↔ Scene ↔ Camera for the scene editor default tab.
- Start: launches the main run (interactive or deep render depending on toggles).
- Preview: launches the lightweight path/camera preview.

**Footer**
- Save / Restore Defaults: save current settings or reset to defaults (status toast appears next to Save).
- Exit w/o Saving: closes the menu without writing settings.

Sliders (right side)
--------------------
Grouped on the far right. Current set (values persist via config):
- Bounce Limit (0–100): maximum bounces for deep render.
- Frame Limit (1–5000): total frames to render.
- Path Points (1–5000): frames to traverse paths (affects `t_increment`).
- FPS (1–240): target frames per second; updates frame duration.
- Num Rays (0–10000): scene ray count.
- Width (200–4000): render/window width.
- Height (200–2400): render/window height.
- Tile Size (4–256): tile size for tiled renderer (clamped to multiples of 4).
- Roulette Threshold (0.001–2.000, only outside 3D mode): legacy Russian roulette threshold for the older path/integrator lane (slider shows threshold*1000).
- Light Intensity (0–20.00): scene light intensity (slider shows *100).
- Falloff Softness (0.10–5.00): scales how quickly light energy decays with distance (higher = slower decay/longer reach) for forward/direct/hybrid integrators.
- Falloff Distance (100–40000): forward decay distance (in world units).
- 3D Bounce Depth (1–8, only in 3D mode): hard cap for recursive diffuse continuation depth in native `3D`.
- 3D Roulette Threshold (0.000–0.100, only in 3D mode): throughput-luminance threshold where native `3D` diffuse paths begin Russian roulette termination (`0.000` disables it).
- 3D Secondary Samples (4–64, only in 3D mode): secondary diffuse/emissive bounce sample count for native `3D`, clamped to multiples of 4.
- 3D Transmission Samples (4–32, only in 3D mode): transparent-view transmission sample count for native `3D`.
- Temporal Passes per Frame (1–32) controls repeated sampling of the same animation frame in Disney V2 and other multipass engines. Direct lighting uses one pass. Disney V3 samples camera paths and wavelengths inside each pixel instead. The HUD shows the V3 SPP budget or the V2 pass count separately from animation progress. Frame Limit sets the animation length.
- 3D Render Scale (HiDPI, 1–8, only in 3D mode): native `3D` internal render scale. `HiDPI` is the automatic default: it traces at the window drawable pixel size when the display exposes more pixels than the logical window and otherwise uses the logical size. `1x` always traces at the logical host resolution; higher values trace fewer pixels and reconstruct back into the normal window through the active `3D Upscale Mode`.
- Path SPP (1–128, only when Camera Path integrator is active): samples per pixel for camera path integrator.
- Path Depth (1–16, only when Camera Path integrator is active): max path depth.

Status toast
------------
- After Save: “Saved” appears next to the Save button and fades.
- After Restore Defaults: “Restored” appears next to the Save button and fades.
- After Export Queue: a worker-export success or failure toast appears. The
  first supported package mode is scene-only and requires a runtime scene plus a
  discoverable render request sidecar.

Notes
-----
- Scene Editor and Editor Mode sit just above Start on the right; their hitboxes match their drawn size.
- Forward Falloff / Tile hitboxes match their middle-column positions (anchored between the left buttons and slider column).

### Scene library in the main menu

The main 3D workspace opens with the active scene and **Refresh** above the
library. Click **Search scenes** to type a name. Return keeps the filter,
Escape or **Clear** resets it. **Scene folder** shows the input root. Use
**Folder** for the native picker or **Edit** and **Apply** to enter a path.
The mesh asset root remains independent. Refresh keeps the current selection.
Discovery still includes the configured fallback locations.

### Run + Resume

Use the Disney V2 and V3 shortcuts or cycle every integrator in Scene + Mode.
The selected scene determines whether menu sampling or a saved spectral profile
controls V3. Mesh normals here affect this launch. The left pane sets the default for future imports and for rendering existing
meshes. Selecting a scene or returning to the menu restores this default.
Authored keeps the original normals for this run. Overrides affect shading
on expanded triangles without changing mesh files or geometric boundaries.
Attach Volume temporarily uses the scene list for volume sources. Use Back to
scenes to cancel. Volume off keeps the attachment, while Clear Volume removes
the external selection. Use Disney V2 for ordinary volumes. Saved atmosphere
belongs to the scene and can be edited in Scene Editor > Environment. Output + Batch lets
you click FPS, type a whole number from 1 to 240 and press Return. Matching a
scene timeline keeps its fractional frame duration.

### Optional Render Setup for 3D runtime scenes

Type part of a folder name to filter the library. Select a scene to read its
camera, light, timeline and legacy material information. Use **One frame** for
frame zero or **Timeline** to take the authored range and frame rate. Both reset
resume. Check the current output directory before launching a production render.
F2 opens the optional setup view. **Advanced** or F2 returns to the main workspace.
Use the theme button or Command/Control + Shift + T or Y to cycle themes.

For ordinary legacy scenes, Start in Disney V3 retains glass and emission.
V3 samples native mesh emitters and converts RGB colors to approximate spectra
at render time. Transmission uses the effective alpha, index of refraction,
roughness, interface tint and absorption. The source scene stays unchanged.
F2 lists legacy materials. Explicit spectral materials and calibrated glass
keep their authored transport rules. Native checks
still apply to profiles, geometry, lights, media and processing limits.
An opaque study suppresses transmission and emission for the render only,
uses a separate opaque-study folder and skips automatic video export.
It is a composition check. It cannot reproduce legacy glass or emissive lighting.
Draft, Base and Fine set samples and depth to 1/3, 8/6 and 32/8. Exposure
adjusts the spectral display in stops. Layers enables linear component arrays
and can use substantial disk space. Saved spectral profiles own these settings.

Authored uses the original renderer policy. Flat, Smooth and Crease override
expanded mesh shading for this launch. Smooth and Crease average incident face
normals at shared vertex indices. Crease provides the angle control in place
of exposure. The Advanced import policy applies to asset compilation.
Opening the editor clears temporary review overrides. Editor
preview uses the editor's own settings.
