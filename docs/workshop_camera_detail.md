# Camera-dependent Workshop texture export

From the private optiC checkout, run the tool with a scene containing sampled UV3 assets, a camera sample file and an unused prefix.

    python3 -B tools/workshop_camera_detail.py /path/to/SourceH.json /path/to/Path.json TakeA

The path is a JSON object with positive integer width and height and an array named frames. Each entry contains camera, the same object as a headless request inspection block including camera_position, camera_look_at and camera_zoom. The exporter recomputes all levels. Preserve input order. It writes sibling runtime scenes and a manifest containing camera and level choices. Set the inspection block and runtime_scene_path in each matching request. Preflight the same request before rendering. This command does not start a job or modify the current editor.

For each sample the policy considers view direction, approximate projected extent, proximity to the look-at point, two future samples and the previous levels. Behind-camera objects retain a coarse reflection floor. This is a heuristic. The focus distance uses axis-aligned bounds and does not resolve occlusion. The exporter checks both the resident set and the union of adjacent immutable resource keys. Start from a fresh renderer. Default texture budget is 128 MiB with 30 MiB held back for staging. Other renderer allocations consume additional memory. An invalid source, incompatible plan or insufficient staging capacity fails before export. Retain the last working scene on refusal. Recompute after source edits, reordering, resolution changes or skipping frames. The union guarantee applies only to the ordered samples.

Run tests/check_camera_detail.py with the source and recorded path to check recorded level choices. The Field Workshop H proof separately exercises native texture preparation and release at every transition. Automatic in-app viewport updates and continuous fractional blending between residency levels are outside this exporter.

## Native two-band option in the Workshop build

For a UV3 mesh with graph composition, filtered sampled channels and positive footprint_gain, retain resident_mip as the base and add this member to surface_sampling.

    "camera_detail_v1": {"finest": 0, "near_m": 0.75, "far_m": 2.95, "reach_m": 0.45}

finest is a mip index smaller than resident_mip. Both pyramids come from the same validated source. The half-open staging region begins at 1.12 times far_m. The renderer uses distance to the binding origin less reach_m, clamped at zero, divided by zoom. The orthographic Material viewport uses the distance equivalent of 450 logical pixels at the projector scale. Smoothstep blends from the base at far_m to the finer pyramid at near_m. Both passes retain their own weight. The last demand from either pass keeps the fine set live. On failure the base continues to work. Budget for both levels of every simultaneously close surface. Staging is synchronous. No guarantee of a deadline on first access or immediate physical eviction when references drop. OPTIC_DETAIL_TRACE=1 logs the lane, total blend weight, live and resident bytes on preparation. OPTIC_START_MATERIAL_VIEW=1 selects Material as the initial viewport mode.

A separate optional member on a composed UV3 surface adds filtered hit detail and a finish response.

    "finish_fibres_v1": {"pitch_m": 0.0028, "stretch": 16, "axis": 0, "slope": 0.137, "contrast": 0.26, "gloss": 0.82, "f0": 0.046, "seal": 0.8, "seed": 27}

Use metre-calibrated rest coordinates. Axis 0, 1 or 2 stretches the primary detail. Pitch spans 0.00005 through 0.05 m, stretch 1 through 100, slope 0 through 0.5 and contrast 0 through 0.6. Gloss and seal range from zero to one. Normal-incidence reflectance f0 spans 0.01 through 0.12. Use a nonnegative signed 32-bit integer seed. Keep machining off. Fine slopes blend into roughness with footprint. This changes the existing dielectric response. It adds no displacement or independent clearcoat lobe. Author through scene data before opening. Older applications may ignore optional members.
