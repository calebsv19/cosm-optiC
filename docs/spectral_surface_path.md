# V3 ordinary spectral surface and fog transport

Ordinary local Disney V3 uses `surface_path_v1` for supported opaque indirect
lighting in native rendering, editor jobs and v2 headless requests. It reuses the evaluated native camera, planes, boxes,
triangle meshes, spectral source sampler, CIE observer and GGX sampling code.
It traces camera paths with direct-light sampling and multiple importance
sampling (MIS); it does not gather or blur photon maps. The existing glass
photon-map and two-plane calibration routes remain separate controls.

## Opaque paint and plastic

New graph presets on default and glossy objects expose a **Coating F0** output
in the optiC material editor. Its constant scalar defaults to 0.04 (IOR 1.5
in air). Edit the scalar to change highlight strength independently of base
color and roughness. Copying the graph carries its response with it. Connecting
this output opts an older graph into the shared coating response. Disconnecting it restores that
graph’s legacy response. The saved connection is `outputs.dielectric_f0`.
The V3 render summary lists these objects in `authored_graph_dielectric_f0`.

In Material display mode the scene viewport shades authored coatings under a
fixed neutral directional light. It uses the graph's resolved base color,
roughness and scalar F0, the V3 GGX direct-reflection kernel, and the coating's
entry/exit diffuse attenuation. A disconnected coating uses the compatibility
preview for that material. The viewport uses sRGB display encoding. Use a V3
render to inspect scene lighting, indirect reflections, glass and render-specific
overrides.

The saved connection distinguishes an explicit zero from a missing value.
Older scenes keep their stored material fields and use compatibility conversion
at evaluation time. Direct Light and Diffuse Bounce inspect lighting and diffuse
transport. Material, Emission/Transparency and the original Disney integrator
use a scalar approximation of the coating. Disney V2 evaluates neutral GGX
per finite light sample, with separate colored diffuse and reflection terms.
The photon policy splits opaque coated hits using angle-dependent Fresnel.
V3 camera paths evaluate the coating spectrally. The separate V3 caustic map
still requires supported diffuse receivers.

On native opaque V3 hits, mapped normals and height slopes from the surface
sampler modify the shading normal. The geometry controls front-face tests,
ray offsets and hemisphere rejection. This is shading relief with a fixed
silhouette. Explicit spectral reflectance rows select their own response.

Run `make test-material-integrator-matrix` for the headless regression suite.
Use `make test-material-viewport-parity` on a graphical host for the additional
native viewport and swatch checks. The matrix script accepts `--save FILE`
and `--baseline FILE` for same-machine decoded pixel comparisons of previous
materials, including the saved RGB glass and mirror scenes.

For a render-specific override, add an object row to
`extensions.ray_tracing.spectral_transport_v1.surface_path_v1.materials`.

```json
{"object_id": "reservoir", "model": "opaque_dielectric", "ior": 1.5}
```

Use exactly one of `ior` (1–4, relative to air) and `f0` (0–1, linear
normal-incidence reflectance). IOR 1.5 gives F0 0.04 through
`((ior - 1) / (ior + 1))²`. The hit's authored surface graph supplies
base color and roughness. The GGX coating uses a wavelength-independent F0,
so a colored lamp produces a colored reflection. The diffuse base contributes
its color underneath the highlight. Entry and exit Schlick factors attenuate
the diffuse term. This single-scatter approximation omits internal coating
multiscattering. IOR 1 or F0 0 removes the coating. F0 1 removes the diffuse
term. The explicit row bypasses legacy reflectivity and its lobe weights.

The summary reports the resolved value per object in
`spectral_transport.opaque_dielectric_f0`. Unlisted opaque objects may use
their native materials alongside the explicit row. For a scene containing a
smooth glass globe, use camera-path transport (`caustics.passes = 0`).
An explicit row takes precedence over the graph output.

### Continuous procedural layers

In the surface graph panel, scroll below the relief controls. Connect
**Layer coverage** to enable the first overlay, then **Top coverage** for
the second. A disconnected coverage input disables its group, so you can
keep color and finish connections while auditioning the base. The two
groups work on procedural opaque materials. Image composition graphs keep
their separate channel and region bindings.

| First overlay | Second overlay | Input |
| --- | --- | --- |
| `layer_coverage` | `top_coverage` | Scalar field from 0 to 1 |
| `layer_color` | `top_color` | Linear RGB field |
| `layer_roughness` | `top_roughness` | Scalar field |
| `layer_reflection` | `top_reflection` | Constant scalar using the inherited reflection convention |
| `layer_dielectric_f0` | `top_dielectric_f0` | Constant untinted dielectric F0, 0 to 1 |

Use `surface_up` for the positive world Z component of the smooth surface
normal. Use `surface_elevation` with increasing `low_m` and `high_m` for a
clamped world Z ramp in meters. Multiply either field by object-rest noise
to vary the deposit at ray hits. Object-rest noise moves with the mesh.
World settling recomputes as the object moves or rotates.

#### Neighborhood fields

Add a node, edit `radius_m` in meters and connect its scalar output to a
coverage port or a mask. Start with a radius comparable to the width of the
feature you want to find. These measurements use the original smooth normal
and scene geometry before relief. They never trace other material graphs.

| Node | Measurement in the range 0 to 1 |
| --- | --- |
| `surface_cavity` | Positive mean height of neighbors above the tangent plane, divided by radius |
| `surface_convexity` | Negative mean height with sign reversed, clipped to positive values |
| `surface_curvature` | Mean absolute departure from the tangent plane divided by radius |
| `sky_visibility` | 1 when the vertical +Z ray is clear for this distance, otherwise 0 |
| `surface_proximity` | 1 minus distance to the first hit along the outward shading normal divided by radius, or 0 if clear |

The first three use eight evenly spaced samples around the hit. Each ray
starts one radius above the tangent plane and travels two radii back along
the normal. A miss or another object's face counts as an unsupported edge.
These are scale-dependent estimates. Thin sheets, boundaries, nearby parts
and coarse triangulation can influence them. Four distinct radii can reuse samples at one hit.
Additional radii replace the last cache entry. There is no sharing between
different positions, frames or scenes. Disabled multiplicative masks and
downward-facing hits with a mandatory up factor skip unused probes.
Diagnostic swatches without a scene hit assume an open flat surface.
Visibility treats glass as a physical obstacle. Proximity measures one
direction only. Multiply sky visibility by `surface_up` for falling dust.
Probe values stay fixed at the central hit when computing relief derivatives.

#### Opaque finish mixing

Each overlay inherits disconnected channels from the effective surface
beneath it. Use either reflection or dielectric F0 on each layer. Reflection
inherits the coating F0 or legacy specular weight convention. Dielectric F0
allows a matte, neutral reflection on an otherwise metallic-looking substrate.
An explicit V3 material F0 overrides the graph for all visible finishes.

V3 evaluates the base, first layer and top layer independently with areas
`(1-a)(1-b)`, `a(1-b)` and `b`. It samples one finish by area and uses
the density of the whole mixture for continuation and direct light. Each
finish can have its own shading normal. These are adjacent areas of an opaque surface,
without transmission between layers or thickness simulation. The effective
color and roughness views, older integrators and swatches retain the single
response approximation with reflection-weighted RMS roughness. Use direct
diffuse and specular views to inspect the actual V3 split.

Use the V3 `layer_coverage` view to inspect combined coverage
`a + (1 - a) * b` independently of light. When either mask is connected,
this value also gates shared relief unless you wire `detail_coverage` explicitly.

#### Per-finish relief

For independent relief, use the **Base**, **Layer** or **Top** version of the
seven procedural detail outputs below. In JSON, prepend `base_`, `layer_`
or `top_` to the output. For example, a casting texture supplies
`base_height`, a pitted finish supplies `layer_height`, and dust uses
`top_detail_normal`. Each can have its own `height_m`, `step_m`,
`max_slope`, `detail_strength` and `detail_coverage` with the same prefix.

A height or tangent normal connection selects that slot's detail settings.
A slot without either inherits the unprefixed relief, which defaults to a
smooth surface if absent. A connected height with zero strength explicitly
flattens that slot. The default local mask is 1. A deposit with 20% area
contributes 20% of its response at its full local slope. Connect a separate
local mask to vary the slope inside that deposit. No silhouette displacement
or change to ray origins is implied.

V3 orients each visible lobe for the view, uses that frame for sampling and
light evaluation, and keeps the geometric normal for boundary checks. The
normal and slope debug views and older integrators use an area-weighted
slope. Opposing slopes can cancel in that view while producing different
highlights. Test with the total or direct specular component as well.

#### Reusable groups

In the editor, open **Group controls...** in a grouped graph's node panel.
Select a published control by its group and label. Edit the node's parameters
as usual. The full node list remains available for rewiring. Group membership
is saved with the graph. To remove a grouped node, remove its membership and
any control binding first.

Use `tools/surface_node_group.py` to publish a complete slot or insert a
group into a graph JSON file. Use the renderer built from the same checkout.
For example, with an input graph that has a top overlay driven by a scalar
node named `load`, run these commands from the checkout.

```sh
python3 tools/surface_node_group.py --renderer "$RENDERER" --graph coated.json \
  --out dust.group.json publish --slot top --name "Settled dust" \
  --controls '{"load":"Dust amount"}'
python3 tools/surface_node_group.py --renderer "$RENDERER" --graph clean.json \
  --out dusty.json insert dust.group.json --prefix dust --slot layer \
  --edits '{"load":{"value":0.35}}'
python3 tools/surface_node_group.py --renderer "$RENDERER" --graph dusty.json \
  --out study/weathered.json apply study/scene.json --object-id substrate
```

Publication copies reachable dependencies, including inputs shared by
several slots. Publish the base slot to start a new graph, then insert it
without `--graph`. Either overlay can occupy an empty overlay slot. Use a
unique instance prefix and `--name` when inserting the same group twice.
All file outputs require a new path. The resulting graph goes in the
material row's `surface_graph`. Object identity, mesh assets, light rig and
row-level reflectivity stay with the destination. Unprefixed shared relief
is outside the portable slot. Move it to a slot before publishing if needed.

Groups expand into editable nodes with independent values. Files are
snapshots with no live link. The 64-node limit applies after expansion. Older 32-node readers reject larger graphs.
The `node_groups` array stores each unique name, its disjoint member IDs
and a controls object mapping member IDs to artist-facing labels. Each
instance can be saved, reopened and edited without a group file on disk.

#### Stacked finishes and weather

For larger graphs use version 4, capability `optic.finish_stack_v1`.
The root can have 64 nodes, including published controls. Its base, layer
and top are followed in order by up to four entries in `instances`.
Each instance names a closed v3 overlay in `definitions` and binds
published leaf IDs to root nodes of matching kind. Unbound inputs keep
their defaults. Each definition can contain another 64 nodes. Recursive
groups and image compositions are unsupported. Instances with identical
bindings to the same definition reuse the prepared layer and its sampled
coverage and finish. Different bindings prepare distinct programs. These
definitions are saved within the scene. The editor exposes root controls.
Use the JSON definition for internal rewiring.

Append a group with its own color and coverage to a procedural graph.
For a second instance use the same definition name and a different prefix.

```sh
python3 tools/surface_finish_stack.py --renderer "$RENDERER" --graph clean.json \
  --group dust.group.json --definition dust --prefix first_dust --out stack.json
```

In procedural graphs v3 and v4, the scalar `weather_field` samples a
world-aligned patch, a vertically stretched band and finer grain. Set
`scale_m` between 1e-6 and 1e6, `seed` to an unsigned 32-bit integer,
and `age`, `erosion` and `streak` between 0 and 1. Increasing age
fills in a fixed pattern. Increasing erosion subtracts more coverage in
gaps between grains. Streak increases vertical correlation. Use a separate
moisture scalar to mix pigment and roughness endpoints. This layer has
no flow history and stays in world space if the object moves.

For a static geometry study, use a dedicated scene with a single
translated, outward-wound, closed runtime mesh with generated smooth
normals in meters. Use a direct weather field for each coverage output.
Make a recipe such as
`{"object_id":"substrate","floor_z_m":0,"layers":[{"port":"pits","height_m":-0.012},{"port":"crust","height_m":0.016}]}`.
Ports reference instance IDs or root layer and top. List them from bottom
to top. Each coverage blends toward its signed height along the original
smooth normal. The optional floor guard preserves vertices within the
maximum absolute displacement of the floor.

```sh
python3 tools/surface_weather_bake.py --renderer "$RENDERER" \
  --scene original/scene.json --recipe recipe.json --out new-study
```

Requires NumPy and a C compiler. The tool creates a new scene, mesh, recipe
and measurements. It checks edge pairing and face orientation, updates
bounds and regenerates smooth normals. With no adaptive settings the bake keeps the input
triangulation. Always rebake from the original after changing fields.
Other external assets are outside the copy.

#### Mapped interior and physical wear

For a closed, consistently wound mesh with 1–256 named surface groups, use a UV composition with an inherited finish. Keep the pinned stock mesh and all derived assets with every saved copy.

1. Set the height amplitude to zero. Under **Assignment → Replace**, choose **Height map reveals substrate**. Black keeps the outer finish. White exposes the underlying surface. Restrict the area with **Limit finish to UV region** if needed.
2. Choose **Cut exposed stock** and edit **Exposure cut (mm)**. Version 4 inherits the incoming material response. **Assign cut interior** opts the cut into version 5. Adjust **Cut red**, **Cut green**, **Cut blue** in linear space and **Cut roughness**. The substrate still supplies the specular model and dielectric F0. The interior does not introduce a second clear film or a separate volume.
3. Use **Enable use stroke**. Set the endpoints in local metres and the radius, load and incision depth. Start with zero incision while positioning. Use **Store stroke and start next** for additional passes. Up to eight strokes share the same exposure mask. Each incision contributes its load times depth times radial falloff times mask coverage. The sum is added to the mapped base cut. An active cut that misses the sampled mask or exceeds the thickness guard rejects the edit.
4. To return to an inherited interior, zero the incision depths first. Recall saved strokes from an empty active stroke or use Undo. Choose **Inherit cut interior** to keep the mapped geometry. **Restore uncut stock** reconnects the original asset. Disable exposure separately to restore the outer finish.

The opt-in declaration uses version 5 with capability `optic.stock_interior_v5`. Its `interior_v1` object requires `interior_red`, `interior_green`, `interior_blue` in [0, 1] and `interior_roughness` in [0.02, 1]. Filtered exposure blends linear color and squared roughness. The stored stock record binds the derivation to the mapping, bounds, image, depth and history. Change strokes through the editor to regenerate the derived asset from the original. Older documents do not opt in automatically.

To author a separate procedural interior, choose **Convert interior to graph** on a version 5 cut. In **Sources → Interior**, edit the two starting nodes or add and connect procedural nodes. **Graph** continues to edit the outer surface. The new graph starts with the previous linear color and roughness. A scalar connected to **Coating F0** changes reflectance under filtered exposure. Disconnect it to inherit the underlying response. Undo the conversion to return to the four version 5 controls.

Version 6 requires `optic.stock_graph_v6` and `interior_graph`. It accepts base color, optional roughness and optional constant dielectric F0. The graph uses the hit coordinates and supports the typed procedural graph, mask and opaque mix capabilities. Separate image bindings, layer stacks and refractive interiors are outside this format. Save a separate copy for readers limited to earlier versions.

The geometry sampler uses the shallowest incident mask depth at shared vertices. The combined inward depth cannot exceed 4 mm or 18% of the measured local thickness. Interior cuts also check moved triangles for intersections, including coplanar overlap beyond a shared edge or vertex. Triangle groups retain their IDs and matching corner attributes when faces are regrouped after subdivision. The check rejects work beyond 32 million candidate pairs. It does not prove continuous collision freedom or detect every fold between incident faces. Subdivision can miss features smaller than the resolved triangles. These edits retain the original topology apart from subdivision. They cannot cut through the body.

#### Rest positions and adaptive weather meshes

New weather bakes store the original local vertex positions, creation
translation in meters and an index-order checksum on the object's
`extensions.ray_tracing.rest_surface_v1`. The renderer interpolates those
positions using the hit triangle's barycentric coordinates. The default
`weather_field` on this object uses the original translation plus the
interpolated point. Set its optional `space` to `world` to keep a live
projection. Without a saved rest surface, the field keeps the original
world-space behavior. Object-rest procedural coordinates also use the
interpolated point. Normals, elevation, sky and neighborhood queries
still describe the current geometry. This mapping requires the original
triangle order. A topology mismatch during file loading requires a fresh
bake. The checksum does not detect position-only edits.

For smooth, closed, single-group inputs, optionally add an `adaptive`
object to the recipe. An example for a one-meter test sphere follows.

```json
{
  "object_id": "substrate",
  "floor_z_m": 0,
  "layers": [
    {"port": "pits", "height_m": -0.036},
    {"port": "crust", "height_m": 0.048}
  ],
  "adaptive": {
    "max_edge_m": 0.091,
    "min_edge_m": 0.026,
    "tolerance_m": 0.003,
    "triangle_budget": 48000,
    "max_levels": 4
  }
}
```

The offline tool probes edge midpoints and face centers, compares their
signed heights with linear interpolation and marks long edges or areas
above tolerance. Shared edges get one new vertex, using a smooth tangent
correction. The minimum edge setting stops further splitting of short
edges. A split may create shorter child edges. The triangle budget is a
hard cap. A limited pass ranks midpoint residual, face error, endpoint
variation and edge length, weighted by a bounded estimate of adjacent area.
Positive buildup and negative pits use the same absolute error rule.
Inspect `bake.json` for the stop condition and remaining errors. Probes
measure the requested field before floor and clearance limits. They do
not certify an error bound everywhere, especially below the minimum edge
size.

The default is camera-independent. For a single fixed shot add
`--view-request request.json` to the bake command. The render request must
supply `inspection.camera_position` and `inspection.camera_look_at` in
world meters. Near edges, edges close to the view axis, and potential
silhouettes (oppositely facing adjacent triangles) receive more of a
limited budget. This heuristic does not trace occlusion or use camera zoom.
It changes which eligible edges split, without changing coverage or
overriding contact, clearance or budget limits. The recipe records
`view_origin_m` and `view_target_m` and the bake receipt reports
`priority` as `surface` or `view`. Reuse the default for multiple angles.

Adaptive mode also requires a C++17 compiler. A local ray test caps
vertex travel at 35% of the first nonincident triangle distance along
the movement direction. This does not certify global intersection
freedom. The tool rejects open edges, inverted displacement faces and
unsupported attributes. Use a new output folder and save the source.
Rebuild a static mesh after changes. Independent bakes may choose
different topology across animation frames.

#### Physical weather controls in the material panel

Select a procedural v3 or v4 `weather_field` in the material panel. For
a named finish, open **Group controls** and select its published weather
field. Scroll past Seed for **Buildup (m)** and **Pit depth (m)**. Each
accepts 0–1 meter and belongs to that field. The mesh settings below
are shared by the whole graph. **Separate sheets** accepts 0 or 1.
In a source build set `OPTIC_WEATHER_RENDERER` to the absolute path of the
matching headless render CLI and optionally `OPTIC_WEATHER_PYTHON` to a
Python interpreter with NumPy. C and C++17 compilers must be on PATH.
Use an undisplaced single smooth mesh with a saved pose. Save unrelated
scene changes first. The worker takes the current graph from the editor
and the rest of the scene from disk.

- **Preview displacement** temporarily replaces the viewport mesh. It
  adds at most 24,000 triangles in one refinement pass. Additional weather
  parameter edits refresh it after a short pause. Unrelated document
  revisions invalidate it. The prepared mesh cache lasts one session.
- **Bake displacement** uses the full graph budget and creates an independent
  `weather-*/scene/scene.json` beside the source. Open that output for
  ray tracing. The viewport overlay alone does not change render inputs.
- **Revert to original** drops the viewport override and ignores pending
  results. A bake already launched can still finish writing its snapshot.
  Graph edits use normal undo. Closing the editor waits for the active job.

For an explicit floor guard or a scripted export run from the checkout.

```sh
python3 tools/surface_weather_bake.py --renderer "$RENDERER" \
  --scene source/scene.json --object-id substrate --floor-z-m 0 --out study-01
```

Replace substrate with the object's ID. Omit the floor option if no
floor guard is needed. This mode reads saved controls directly. The
older explicit recipe mode remains available. An editor change updates
the document, with undo and redo. Geometry changes take effect when
you run the bake and open the new scene. Preserve the original scene
and mesh. A baked mesh cannot be used as its own source.

Connect the field directly to the coverage of a layer, top finish or
bound overlay instance. By default each physical field contributes a signed target
of buildup minus pit depth. The layer's coverage blends from the
previous height to that target. Use separate coverage fields for
independent corrosion and buildup footprints. This model does not
store a history of material loss. Other material inputs such as
roughness and bump remain independent. A nonzero disconnected physical
field or live world-space physical projection is refused by the bake.
Unconfigured fields stay shading-only. Older scenes load with zero
displayed physical distances.

The saved graph's optional `refinement` object uses the same mesh keys
as the recipe's `adaptive` object. On a closed oriented triangle soup,
`separate_sheets: true` cancels oppositely wound copies, pairs balanced
incident sides by least normal turn, splits disconnected vertex fans
and subdivides parallel edge pairs. Refinement keeps linear midpoints
to preserve the input shape. Coincident contact vertices are pinned,
and local offsets are reduced if faces would fold. Inspect the repair,
clearance and fold counts in bake.json. The tool does not cap open
meshes, infer intended shell unions or remove all self-intersections.
Use this option only on a disposable derivative of a smooth,
single-group mesh without corner attributes.

#### Tracked substrate and cavity fill

Set **Track substrate loss (0/1)** to 1 on a weather field to enable
`refinement.track_stock` for the entire graph. Omitted or false preserves
signed-target blending for existing recipes. Use **Pit depth (m)** for
removed substrate and **Buildup (m)** for deposited thickness. These
distances apply at full mask coverage. For independent surface finishes
bind separate fields for the pitted metal and the overlying oxide. A
nonzero shading mask can remain visible at zero physical height.

The bake first adds all masked pit depths. A ray along each inward rest
normal measures distance to the nearest nonincident face. Travel is
limited to 35% of that distance. Unresolved inward rays cannot remove
steel. Fold and contact guards apply before a second measurement on the
eroded surface. These distances are local directional probes. They do
not certify minimum thickness or watertight solid geometry.

The second pass adds all masked buildup doses. With an authored pit
depth, capture ranges from 30% on intact surfaces to 100% where actual
loss reaches the sum of the authored pit depths. Without any pit setting
capture is 100%. The coating fills missing depth first and then rises
above the original surface. Clearance from the eroded mesh, the floor
and fixed per-face orientation bounds limit growth. Pit-driven refinement
stays fixed as buildup changes. When no pits are configured the deposit
drives refinement. Fine oxide variation may need a smaller maximum edge.

The bake writes `stock.npz` alongside the ordinary scene and mesh.
`topology` is the rest-surface index fingerprint. All other arrays use
the same vertex order. `initial_m` and `remaining_m` contain the
directional probe distances, with positive infinity for a missing hit.
`removed_m = filled_m + open_m` and `deposited_m = filled_m + above_m`.
The final signed offset is `above_m - open_m`. Load with NumPy and
`allow_pickle=False`. The file is an inspection record. Rebake from
the editable source to recalculate it. The renderer reads the outer
mesh, rest coordinates and graph, and does not simulate chemical rate,
mass conservation or cutting through deposited strata.

#### Wear through opaque coats

For a pre-coated part, enable **Track substrate loss** and **Expose coats**
on a weather node. Each direct weather coverage input now uses **Coat
thickness (m)** (`buildup_m`) for the intact layer. Give every coat a
positive thickness. The mesh represents the outside of the intact stack.
The order from the base outward is layer, top, then finish instances in
list order. Use **Pit depth** on any of the fields for additive wear.
Age and erosion change the wear pattern. They do not thin the intact coat.

A shared optional V groove runs through the object's local XZ projection.
**Cut angle** rotates from +X toward +Z. **Cut offset** moves the center
along the perpendicular in meters. **Cut width** is the full width in
meters. Zero depth disables the groove. It crosses both sides of a closed
object. The graph stores these settings under `refinement` as
`expose_layers`, `cut_angle_deg`, `cut_offset_m`, `cut_width_m` and
`cut_depth_m`. Preview or bake again after edits. Ordinary undisplaced
swatches cannot show the measured cut.

Preview and bake apply the existing contact, floor, wall and winding
limits. Each hit interpolates the **realized** removal from its three
vertices. Reaching a coat boundary reveals the next lower finish, with
its own roughness, color, reflection and detail. The baked
`rest_surface_v1` stores aligned `cut_m` and six cumulative `coat_depths_m`
entries, zero for unused slots. The exposure stock file stores
`removed_m`, `substrate_cut_m`, `coat_N_remaining_m`, `visible_slot`
(0 for base or N+1), coat depths and the wall measurements. There is
one displaced interface. This mode does not regrow or refill the cut.

To apply a saved graph to another supported mesh, add
`--preset graph.json` to the `--object-id` command above. The output
inherits the target material ID and reflectivity. The graph is replaced
in the new bake only. Use matching substrate settings for comparisons.

### Procedural relief

On a procedural surface graph, scroll past the color and finish outputs in
the material editor. Select a detail output and connect a node. The choice
is retained in the graph's `outputs` object. Disconnect it to restore the
default. Keep image compositions on their existing UV height and normal
channels. Procedural relief does not override those channels.

| Output | Node | Disconnected behavior |
| --- | --- | --- |
| `height` | Scalar field, normalized elevation | No height relief |
| `detail_coverage` | Scalar field, local relief weight | Combined layer coverage or full coverage without layers |
| `detail_normal` | Color encoding a tangent normal | No added normal |
| `height_m` | Constant scalar in meters | 0.0001 |
| `step_m` | Constant scalar in meters, at least 0.00000001 | 0.00005 |
| `max_slope` | Constant scalar, rise over run | 0.25 |
| `detail_strength` | Constant scalar, zero to one | 1 |

For fine dirt, connect the grain field to `height` and the shaped, weighted
grit mask to `detail_coverage`. To keep thin dust flat, set `detail_strength`
to zero. Use a separate coverage field for intact enamel if the paint film
has texture between worn patches. Coverage gates the **slope** at the hit.
A sharp coverage edge on a constant height creates no ridge. Wire color and
finish separately. The coverage port does not cut holes in the geometry.

The normal input uses RGB in [0,1] decoded to [-1,1], with (0.5,0.5,1) flat.
Nonpositive or nearly horizontal Z (at most 0.000001 after decoding) contributes
no tilt. The procedural tangent is the normalized cross product of world Z
and the smooth normal, using world Y when the absolute normal Z is at least
0.999. The second axis is the normal crossed with that tangent. This is a
local shading frame. Use the existing mapped path for a UV tangent normal map.

The renderer evaluates the height dependencies at the hit and at symmetric
offsets along each axis. It converts offsets into object-rest and world space,
keeping the gradient in physical units. When a pixel footprint is available,
the step along each axis is at least half the projected footprint. After
adding the normal slope, multiplying by strength and coverage, the vector
is divided by `sqrt(1 + (length / max_slope)^2)`. Zero limit disables both
inputs. An invalid hemisphere falls back to the smooth normal. The geometry,
offset normal and ray visibility rules stay unchanged.

### Inspecting an opaque surface

In a saved V3 `surface_path_v1` profile set `output_component` to one of
the following values. Use `total` to restore the ordinary render. These
views inspect camera hits on the ordinary opaque path. Glass and mirror
paths do not expose a primary opaque sample. Rendered previews use the
display transform. The linear components file still contains radiometric data.

- `base_color`, `roughness`, `specular_weight` show resolved response.
  Specular weight is the reflection weight, not an inferred metallic value.
- `layer_coverage`, `detail_coverage`, `detail_height_mm`, `detail_slope`, `detail_limited`
  show the procedural mask, absolute weighted height clipped at 1 mm,
  bounded slope magnitude and whether the requested slope exceeded the limit.
- `geometric_normal`, `smooth_normal`, `shading_normal` map XYZ to RGB
  with zero at 0.5. `normal_deviation` scales the change from the smooth
  normal by 90 degrees.
- `light_rejection` marks occluded samples blue, geometric rejection yellow,
  and a visible sample tilted away from the light by shading red. Other
  samples contribute black. Pixel averages may mix these categories.
- `direct_diffuse` and `direct_specular` split the primary surface's
  explicit direct light sample. Emission, indirect light and photon gathers
  are excluded.

For numerical inspection set `path_trace` to an object such as
`{"x":32,"y":24,"sample":0}`. Inspect `light_sample` events in
`spectral_transport.path_trace.events` for visibility, the three normals,
light dot products, and the procedural height and slopes when enabled.
Run `python3 tests/integration/test_procedural_relief.py --cli <renderer>`
for the planar regression.

## Default quality and explicit reductions

Selecting this route activates the versioned `surface_path_v1` quality profile.
No separate switch is needed for indirect reflection, wavelength-aware response,
pixel jitter, direct-light MIS or scattering in a supplied medium. Omission of
`quality_profile` means `surface_path_v1`; explicitly naming it pins that policy.
Unknown profile names and malformed settings fail validation.

| Setting | Default | Explicit override |
| --- | --- | --- |
| Camera samples per pixel | 512 | `surface_path_v1.samples`: 1–8192 |
| Maximum surface interactions | 12 | `surface_path_v1.max_depth`: 1–12; 1 is direct-only surface transport |
| Camera sampler | `hashed_v1` | `scrambled_path_v1` is experimental; see the [sampling audit](spectral_error_diagnostics.md#camera-sampling-and-sample-attribution) |
| Medium sampler | `analog` | `surface_path_v1.medium_sampling: "split_first"` is experimental; see [bounded estimators](spectral_estimator.md) |
| Continuation roulette | `throughput` | `fog_survival` is experimental; see [qualification](spectral_estimator.md#november-13-continuation-roulette-after-fog-scattering) |
| Repeated-volume direction/light proposal | `phase` | `surface_path_v1.volume_direction_sampling`: `light_mis` is experimental and `light_only` is its angular-light-only ablation, and `rectangle_mis` tests a tighter solid-angle proposal; see [qualification](spectral_estimator.md#november-13-repeated-scatter-angular-light-and-direction-mis) |
| Wavelength sampler | `shifted_source_cdf_v1` | `surface_path_v1.wavelength_sampler` also accepts `observer_cdf_v1` and `paired_observer_v1` |
| Seed | 19 | `surface_path_v1.seed`: 0–2147483647 |
| Exposure | 1 | `spectral.exposure`: positive finite value |
| Display | `spectral_soft_v1` | `spectral.display_transform: "legacy_clip"` |
| Displayed component | `total` | `direct`, `surface_indirect`, `volume` |

The optional `observer_cdf_v1` camera sampler weights the source proposal by
0.05 + X + Y + Z from the CIE observer, retaining discrete spectral lines and
subdividing continuum intervals to at most 5 nm. Transport still evaluates the
original spectrum and divides by the new sampling density or line mass.
The receipt records the selection in `spectral_transport.quality.wavelength_sampler`.
Use independent seeds to assess noise, especially for small bright reflections.
Changing samplers changes the sampled wavelengths and the resulting pixels.

The optional `paired_observer_v1` sampler shares camera and transport random
numbers across two separated observer wavelength strata. Each wavelength
still traces its own path with its own density. An odd sample count leaves one
unpaired path. This trades independent spatial samples for less color noise
when the paths remain similar. Compare luminance and color across independent
seeds. Per-pixel error estimates ignore pair correlation.

In the Desktop Render workspace, choose Disney V3 Spectral and Scene transport.
With shutter off, Worker cap cycles through 1 (default), 2, 4 and 8. Spectrum
cycles through Scene (saved choice), Source, Observer and Paired. These are
job overrides for ordinary surface transport. Check `film_threads` and
`quality.wavelength_sampler` in the completed transport report for the
resolved settings. The available CPU budget and film height can limit workers.

For ordinary local headless frames, `resources.max_workers` opts into parallel
bands. Pixel samples depend on coordinates and seed. The coordinator commits
bands in scanline order. Film-wide floating-point diagnostic sums may differ
from serial accumulation due to grouping. See the [CLI guide](headless_agent_render_cli.md).


Russian roulette starts after the fourth path event with survival compensation.
A hard limit of 32 surface/volume events also applies. Finite depth and sample
limits are approximations. A finished fixed-budget image has no automatic
`converged` status. The request work guard is
`width * height * samples * max_depth * maximum_camera_branches <= 1200000000`; it refuses excess work
rather than silently reducing quality.

`spectral_quality`, `spectral_execution` and `spectral_surface_path` in the
summary report the effective profile, seed, exposure, display, sampling,
component and depth/sample counts. Keep the request, scene and mesh assets with
the summary when archiving a result. A seed alone cannot reproduce changed
geometry or spectra. The profile is deterministic for the same build and inputs;
cross-platform bit equality is not promised.

Selecting Disney V3 activates these defaults. Saved scene policy, native RGB
source/material adapters, editor job controls and shared diagnostics follow the
[transport backend contract](spectral_transport_backend.md). The glass caustic
estimator remains separate. Historical calibration and V2/Direct Light behavior
are unchanged.

## Modeled cameras and Live View

For a metric V3 scene choose **Render frame → V3 Spectral → Scene transport →
Lens**. Select **Original 135 mm** (two elements) or **Solar III 135 mm**
(three elements). **Live View** shows the render camera at the selected
frame, with shutter off. Switch designs to compare them at the same focus and
iris. The ordinary solid modeling view is unchanged.

Drag Focus from 0.30 to 100 m or enter an exact value in Lens up to 1,000,000 m.
Iris sets the side of the square stop from 4 to 28 mm. Reducing the opening
reduces light throughput. These designs use analytic glass surfaces and
wavelength-dependent refraction. By default, zoom and field of view define
a virtual gate at a nominal 135 mm. Choose a physical sensor in Build to
override that gate. Both presets support editable copies. Ghosts and
diffraction are outside this model.

Live View shows the last verified frame while updating. Drafts use six samples
per pixel within 100 × 56. After 450 ms idle, refinement uses 24 within
256 × 144. Both preserve the requested aspect ratio to pixel precision.
A new adjustment interrupts refinement. Use a final render to judge fine
detail. The original Quick Preview remains available for Off and Thin Lens.

| Starting point | Focus | Square opening |
| --- | ---: | ---: |
| Close-up | 0.40 m | 10 mm |
| Tabletop | 0.60 m | 28 mm |
| Portrait | 2 m | 24 mm |
| Distant | 100 m | 14 mm |

**Reset** restores the entry settings. Cycle **Slot A** through A, B and C.
**Store** writes the model, focus and iris to a hidden file in the scene
folder, for example `.optic-lens-A-v1.json`. Press Store again within three
seconds to replace a valid occupied slot. **Recall** loads the slot into the
draft. Scenes sharing a folder share these slots. Return with **< Lens**
and choose **Apply lens defaults**, then save the scene to persist the active
setting independently of the slot.

Under `surface_path_v1`, use the following object. Distances in the file
are meters. Substitute `solar_pair` for the Original. A shutter request
can also override `camera_lens` at the top level.

```json
{
  "camera_lens": {
    "mode": "solar_iii",
    "focus_distance_m": 0.6,
    "aperture_diameter_m": 0.028
  }
}
```

A modeled taking lens requires camera-band transport. For an explicit
physical camera assembly using deposited XYZ on a screen, leave the
taking lens off. Earlier readers may reject the new camera modes.

For a native desktop check, build `make scene-editor-workspace-visual-test`
and run `python3 -B tests/integration/test_editor_modeled_lenses.py` with
`--editor` pointing to the built `tests/scene_editor_workspace_visual_test`
and `--output-root` pointing to an unused directory.

### Design a lens in Live View

Choose **Original** or **Solar III**, set focus and iris, then choose
**Lens design**. The drawing runs from the front stop on the left toward
the sensor on the right. Both axes share a scale. Blue highlights the
selected glass and gold marks its active face. The drawing shows glass
surfaces at their clear radii, with the shorter face extended radially at
its rim for display if the two clear radii differ.

- Click a glass element or cycle **Element**. Drag a later element
  horizontally to move both faces together. The first vertex is fixed,
  so dragging the first element changes its thickness instead.
- Choose **Front** or **Back**. Use the arrows beside the property name
  to cycle glass index at 546 nm, dispersion, preceding air gap (stop gap
  for the first element), thickness, clear radius and surface shape. A
  spherical face has one signed radius. A polynomial face has A, B and C.
- Drag the blue value horizontally or use **−** and **+**. Each step
  changes index by 0.001, dispersion or a sag coefficient by 0.01,
  gap or thickness by 0.05 mm, clear radius by 0.1 mm or sphere radius by
  1 mm. Values that violate construction or central focus limits leave
  the last accepted draft in place.
- The first accepted edit creates a custom draft. **Reset** restores
  the construction from entry to Lens design. **< Live** keeps the draft
  and returns to focus, iris and slot controls. Use **Store** to keep a
  preset, or go back to **Apply lens defaults** and save the scene. Selecting
  a named lens replaces the current draft. Save edits before switching.

The readout follows the proposed construction while the last rendered
image remains visible during refinement. **EFL** is paraxial effective
focal length in air at infinity. **Film z** is the focused image plane
relative to the first vertex at the current object distance. Both are in mm.
The bench samples 33 × 33 points across the square stop at 546 nm and
reports energy-weighted RMS spot radius in micrometers about each centroid,
plus the percentage of geometric rays reaching the film. Smaller spots
indicate a tighter focus. Check the percentage too, since clipping can
reduce measured spot size. The 24.7° field is a fixed bench angle independent
of the viewport crop. Dispersion edits can affect the spectral image while
leaving this single-wavelength measurement unchanged.

Run `python3 -B tests/integration/test_editor_lens_section.py` with
`--editor` pointing to the native visual test harness and `--output-root`
pointing to a fresh directory for the two native edit and measurement cases.

### Build an optical stack and choose a sensor

Open **Lens design → Build**. Select glass in the drawing or cycle the
element number. The arrows move the selected element toward the stop or
the film. **New** replaces the draft with a positive singlet. **+ Convex**,
**+ Concave** and **Copy** insert after the selection. **Remove** keeps at
least one element. The limit is eight. Each existing element carries its
glass, faces, thickness and preceding air gap. Insertions start with 3 mm
of air. The editor opens gaps as needed to clear adjacent surfaces and
rejects a construction without usable central focus. Choose **Edit** to
fine-tune the selected element. **Reset** restores the entire entry draft.

Cycle **Sensor** through Scene FOV, full frame (36 × 24 mm), APS-C
(23.6 × 15.7), Micro 4/3 (17.3 × 13), 44 × 33, 6 × 6 (56 × 56) and
4 × 5 (120 × 96). Width and height adjust in 0.1 mm steps starting from
full frame when automatic. From Custom, cycle once to return to Scene FOV.
Live View keeps the physical size when switching Original and Solar III.
Store saves the size with the construction.

A physical size replaces the nominal projector gate for modeled V3 rays.
The whole sensor fits the output using square pixels with black margins.
Smaller formats sample a narrower field. **Film** draws the sensor width.
A fixed-angle test spot may fall outside the active area. The bench
measures the glass independently of that crop. Larger sensors can reveal
vignetting. These controls set geometry only. They leave the scene camera
pose, sampling resolution, spectral response and exposure model unchanged.

### Measure the image circle and sensor corners

In **Lens design**, open **Build** and choose a physical **Sensor**, then
select **Coverage** above Live View. Switch formats while keeping the lens,
focus and iris fixed. **Spots** returns to the spectral plot. Scene FOV
has no explicit sensor dimensions, so the panel prompts for a format.

The amber rectangle shows the active sensor. The blue circle estimates
the diameter where illumination first drops below half of the on-axis
value at 546 nm. A dashed circle and lower bound indicate the scan ended
before a crossing. Red corner marks flag an oversized diagonal or a side
or corner below half illumination. The drawing rescales for each lens.
Compare the numbers in mm when changing optics.

- **Diag** gives the sensor diagonal. **Corner** is the illumination at the
  actual corner relative to center for uniform incoming radiance.
- **RMS** measures the corner spot radius about its centroid in micrometers.
  Smaller is sharper. The chief ray through the pupil center sets the
  object direction for a 33 × 33 forward trace at the chosen distance.
  **Dist** compares its image height with the paraxial prediction at that
  distance. Negative values indicate barrel distortion. If the chief ray
  is blocked, the panel withholds those measurements.
- Wider panels show the long-axis side illumination and radial falloff.
  The horizontal guide marks 50% and the amber line marks the corner
  radius. The curve samples the dimmest of 0°, 22.5° and 45° because
  the pupil is square. The corner readout uses the sensor's own angle.

The interactive estimate uses the V3 camera connection weights at 9 × 9
pupil midpoints. It scans 24 radial intervals out to 141.42 mm and refines
the first sampled crossing by bisection. It can miss narrow dips. A pass
indicates light coverage only. Check the spot size separately. These
geometric results omit diffraction, housing obstructions and detector
response. Coverage refreshes after releasing a drag and leaves scene
sampling and the rendered frame unchanged.

### Inspect sharpness and modulation transfer

In **Lens design → Build**, select a physical **Sensor** and open **MTF**.
Wide windows keep the scene above the plots. Compact windows show a smaller
Live View beside the map. **Spots** returns to the spectral view. Use
**Coverage** (**Cover** in compact windows) to check light falloff separately.

- The map samples 17 × 17 positions from edge to edge. Click a cell or
  cycle **Corner**, **Center** and **Side**. The white marker and RMS
  readout track the selected position. The right edge is the side preset.
  Blue through teal, amber and red correspond to 5, 50, 500 and 5,000 µm
  on a fixed logarithmic scale. Smaller radii indicate tighter focus.
  Gray means no valid spot. The spot can extend past the sensor boundary.
- The curve shows normalized geometric contrast from zero at the bottom
  to one at the top. Blue is radial spatial frequency and dashed gold is
  tangential. At center they use horizontal and vertical. The percentages
  below the plot report the midpoint frequency marked with @. **Range**
  cycles the upper limit among 20, 50 and 5 line pairs per mm. A dip
  followed by a rise can reflect a contrast reversal. Inspect the whole
  curve before comparing lenses.
- The opening button steps down through 28, 14, 8 and 4 mm, then returns
  to 28 mm. It changes the Live View draft. Use the Live iris slider for
  intermediate openings. Moving the marker and changing the plot range
  leave the exposure alone.

The initial MTF and RMS views measure 546 nm at the current film plane. The centered glass
and square pupil allow reflection of one quadrant across both axes.
Each cell uses the existing 33 × 33 energy-weighted spot calculation at
the field angle found by tracing back through the stop center. The MTF
uses a separate 128 × 128 stratified square pupil at that angle. It sums
weighted complex phases of the transmitted hits at 101 frequencies, then
takes the magnitude and divides by the zero-frequency response. This
normalizes out light loss. If the chief ray is blocked the plot stays empty.
Results near zero are sensitive to sampling. The curves omit diffraction,
continuous spectral integration and sensor sampling. They cannot determine a real
camera's optimum aperture.

### Compare color focus and chromatic aberration

In **Lens design → Build**, choose a physical sensor and open **MTF**.
Use the two buttons below the plot controls independently.

- **546 nm >** cycles through Poly, Lateral, Axial, 450 nm, 650 nm and
  back to 546 nm. Changing this diagnostic keeps the current exposure.
- **Focus** cycles the actual sensor plane from 546 to 450 to 650 nm
  and back to 546 nm. Live View re-renders the full scene spectrum at the
  new plane. The focus distance and glass stay fixed. Save the setting
  with Store or Apply lens defaults. In an editable definition, set
  `focus_nm` to any wavelength from 450 to 650. The dispersion model
  interpolates between the three anchors. A real rear focus is required.

For a first experiment, use Solar III at Tabletop with a 36 × 24 mm
sensor. Select Poly, click the map center and cycle Focus. Compare the
color blur against the 546 nm view. Then select Lateral and move the
marker toward a corner. Change the glass dispersion in Edit and compare
the maps again.

**Poly** uses equal incident energy at 450, 546 and 650 nm. All bands
use the same object direction from the 546 nm chief ray at the selected
film coordinate. The RMS radius includes separation between centroids.
MTF sums the complex responses using one film origin before taking
magnitude and normalizing by total transmitted energy. The result can
show contrast loss even where each band individually resolves detail.
This three-band diagnostic is independent of scene lighting and detector
sensitivity. Live View continues using the scene spectrum.

**Lateral** shows the largest pairwise distance between the three spot
centroids on the current film plane. Its logarithmic scale runs from
0.5 to 500 µm. **Axial** shows the span of the three local minimum-RMS
planes along the optical axis. Its linear Auto legend fits the measured
range in µm to show small field differences on top of a large axial shift.
Compare numeric values across different axial maps.
For each wavelength, the displacement to minimum variance is the negative
position–slope covariance divided by the exit-slope variance, summed over
both transverse dimensions. This finite-pupil measurement can differ from
the paraxial plane selected by Focus. Both maps show unsigned distances.
Read the numeric value for cells outside the color scale. Gray marks
missing bands or an undefined focus. Both views retain the Poly curves.

### Trace rays and inspect spectral spots

Use the three buttons below the selected value in **Lens design**. These
diagnostics follow the current draft and do not change the camera or launch
another exposure when switching views.

| Control | What changes |
| --- | --- |
| **Rays → Film → Glass** | Rays shows the local paths inside the construction. Film fits the complete path from the square stop to the white film line. Glass hides the fan for editing. |
| **Center / 24.7 deg** | Switch the meridional ray fan and spot plot between an axial subject and a fixed off-axis field. |
| **RGB → 450 → 546 → 650** | Cycle the combined view and individual wavelengths in nm. Blue, green and red are display colors for three discrete samples. |

The nine rays are a section through the center of the same 33 × 33
square pupil grid used for spot measurements. RGB interleaves wavelengths
across the fan so overlapping paths remain visible. An individual band
shows all nine rays at that wavelength. An amber square marks the last
successful intersection (or the stop) of an interrupted ray. The diagram
follows the directly transmitted path. It omits reflections and diffraction.

All three bands hit the **same film plane**, focused at 546 nm by default. The plot
uses a shared horizontal and vertical scale and the green centroid as its
origin. If green is blocked it uses the first passing band. A color shift
between centroids indicates lateral color. Plot width in mm updates with
the design and field angle, so compare the numerical radii across edits.
Changing only the band filter keeps the plot scale fixed. For clarity the
plot draws every fourth accepted hit. Each RMS radius in micrometers uses
all accepted hits of that wavelength, weighted by transmitted energy and
measured about that band's own centroid. Blocked bands have no radius.

In compact windows use **Bench** and **Spots** to switch the lower readout.
For a quick experiment choose Solar III at Tabletop, switch to Film and
24.7 deg, then edit the first element's dispersion. Check the red and
blue spots against green and use Reset to compare with the starting lens.
The Live View image uses the scene's actual spectrum and progressively
refines independently of the three diagnostic wavelengths.

### Edit a native lens as JSON

1. In Live View select a lens and choose **Make editable copy**. The model
   becomes a custom lens with the same glass, focus and aperture. The two
   built-in buttons always restore the standard designs.
2. Select a spare slot and choose **Store**. Open its hidden JSON file
   next to the scene, for example `.optic-lens-B-v1.json`. On macOS,
   Command-Shift-Period shows hidden files in Finder.
3. Edit a value, save the file and choose **Recall**. For example, move
   both vertices of the Original's second element from 9 and 15 mm to
   10 and 16 mm to increase the air gap by 1 mm. Recall reads a snapshot.
   Editing the file alone does not change an exposure in progress.
4. Compare to the built-in design at the same settings. Use **< Lens**,
   **Apply lens defaults** and save to embed the edited construction in
   the scene. Keep the original scene if it must open in older versions.

[Original](../assets/lenses/original.json) and
[Solar III](../assets/lenses/solar_iii.json) are complete `camera_lens`
objects. Use either as a slot, a scene value or a shutter override. Each
uses `mode` = `prescription` with a `definition` containing the following.

| Field | Version 1 meaning |
| --- | --- |
| `version` | Integer 1 |
| `stop_z_mm` | Square pupil plane from −500 mm up to, excluding, 0. Camera pose and focus are measured at this plane. |
| `focus_nm` | Optional paraxial focus wavelength in nm, 450–650 inclusive. The default is 546. |
| `sensor_mm` | Optional [width, height] in mm, each 1–200. Omit to inherit Scene FOV. |
| `elements` | One to eight air-spaced elements, ordered toward the sensor |
| `ior_546`, `dispersion_scale` | Element index at 546 nm (1.05–3) and scale (0–5) for the existing dispersion model. Index offsets are +0.006 at 450 nm, zero at 546 nm and −0.00372 at 650 nm before scaling, linearly interpolated and clamped outside. |
| `front`, `back` | Surface objects with absolute `vertex_mm` (0–1000, first vertex at 0), `clear_radius_mm` (positive, at most 100) and exactly one shape |
| `sphere_radius_mm` | Signed spherical radius, magnitude above clear radius and at most 1,000,000 mm. Positive centers lie toward the sensor. |
| `sag_mm` | Three coefficients [a, b, c] each within ±100 mm. For q = (radius / 30 mm)² the surface offset is a q + b q² + c q³. Three zeros define a plane. |

Slots have a 32 KiB limit. The loader conservatively requires strictly
separated axial surface bounds, including clearance from the stop.
Rendering requires a real rear focus at the selected distance. Passing
validation does not guarantee useful corner coverage or good image quality.
The sensor position follows the chosen paraxial focus wavelength. The chosen gate
stays fixed as the glass changes. This format describes the native taking
lens. It does not rebuild separate ground-glass mesh assemblies.

Developers changing the two shipped assets should run
`python3 -B tools/compile_lens_presets.py` to regenerate the embedded
prescriptions. The named modes retain the current camera settings.
Run `python3 -B tests/integration/test_spectral_lens_definitions.py`
with `--cli` pointing at the native render CLI and `--output-root` at a
fresh directory to check preset synchronization, saved scene and shutter
parity, an optical edit and invalid inputs.

## Thin-lens stills

In the Render workspace, open **Render frame**, select **V3 Spectral**
with **Scene transport**, and open **Lens**. The sub-panel shares the
Render panel footprint and keeps its render controls available. **Lens: Off**
uses the pinhole camera. **Lens: Thin lens** accepts focus distance in meters
and aperture diameter in millimeters. Turning on an unset lens starts at
5 m focus and a 30 mm diameter. A change is marked **This render only**.
**Use saved lens** drops the override. A submitted render consumes the
override and the next draft inherits the saved default.

Use **Quick Preview** for a small native V3 still at the Render panel's
selected frame. It preserves the output aspect to preview-pixel precision
and limits the image to 320 × 144 and 24 samples per pixel with shutter Off.
**Pick Focus** opens the same preview and enables surface picking. Click the
subject in the camera image. The editor sets focus to the nearest surface's
depth along the camera forward axis, then refreshes the preview. It uses
the prepared scene and pinhole ray at that image pixel. Empty pixels keep
the current focus, and edits to the scene or a different render frame
require a fresh preview. Picking while Lens Off enables Thin Lens and uses
the last thin-lens aperture for the session.

Use **Lens settings** to return to the controls. The pick is a one-render
override until applied as a default. Preview jobs retain their own
receipts and leave the final render dimensions, sampling, shutter, and
latest final result intact.

### Focus keys

Apply Thin Lens defaults to an authored scene, choose a render frame,
and use **Pick Focus**. After clicking the subject, use **Key Focus**
beneath the image. It creates or updates the selected camera's
**Focus Distance (m)** channel at the corresponding whole camera-clock
frame. The preview then follows the channel. Change the render frame
and repeat to rack focus between subjects. Keys begin with linear
interpolation in meters and use the existing timeline interpolation,
curve, undo, and save controls. The first and last distances hold
outside their keys. Aperture comes from the saved lens. Lens Off makes
the channel inactive, and a one-render lens override temporarily
takes precedence over the channel.

Agents can call `animation_key_focus` with the presentation `frame`,
`focus_distance_m`, and current document revision. It uses the same
authoring command as the preview. `animation_read` and
`animation_track_read` expose the resulting channel and keys. A
retimed camera can be keyed through this command at render frames
that land on whole camera-clock frames.

**Apply lens defaults** edits only the lens setting in the ordinary V3
profile, with Undo and Redo through the scene document. Use the ordinary
**Save** action to persist it. For shutter jobs, the document must satisfy
the existing saved-scene admission. The desktop job receipt records
`camera_lens` as the effective lens and includes
`settings.camera_lens_override` when the job carried an override.
Lens controls are available for metric ordinary V3 surface transport.
The separate photon-deposition and calibration render routes use their
existing camera policies.

Add the following object to `surface_path_v1` in a V3 headless request or
saved spectral profile.

```json
{
  "camera_lens": {
    "mode": "thin_lens",
    "focus_distance_m": 0.8,
    "aperture_diameter_m": 0.028
  }
}
```

Focus distance is measured along the camera's forward axis. The saved
projector's field of view and zoom determine framing. The camera samples
a uniform circular aperture for each primary ray and sends that ray
through the corresponding point on the focus plane. Neighboring ray
differentials use the same sampled aperture point. The lens keeps the
existing exposure normalization and uses a deterministic sample stream
independent of the pixel and transport streams.

The accepted ranges are `1e-6` to `1e6` meters for focus distance and
`1e-6` to `100` meters for aperture diameter. Omission and
`"camera_lens": {"mode": "off"}` both select the pinhole camera.
The active lens setting appears in the spectral transport quality report.
The same saved lens setting can be used with an ordinary V3 physical shutter
capture. The shutter evaluates the scene and camera at each planned time,
then samples the lens in that camera frame. See the
[shutter lens contract](v3_physical_shutter.md#thin-lens-exposures).

Run `make test-headless-spectral-thin-lens` for the three-depth, two-aperture
sweep, exact Lens Off parity, and a native shutter exposure compared with
independently posed thin-lens stills. To include a separate
pre-change renderer, run the same integration script with `--baseline`
and pass `--output-root` to retain the native renders and measurements.

## Scene and source contract

Use a static meter-scale runtime scene with `world_scale: 1`
and 1–32 native planes, rectangular prisms or triangle mesh instances. Material rows bind by `object_id`. A list consisting entirely of
explicit spectral reflectance materials must cover every primitive. An
`opaque_dielectric` row or a smooth-glass camera-path scene can use native
opaque materials for unlisted objects. Unused and duplicate material rows
fail validation. Omitting `materials` selects native RGB approximation. Mesh references use the normal native asset loader.

The path configuration may contain `light`, `materials`, `samples`,
`max_depth`, `seed`, `probes`, `path_trace`, `sample_audit`, `camera_sampler`,
`medium`, `medium_sampling`, `continuation_roulette`, `volume_direction_sampling`, `output_component`, `caustics`, `linear_components`, and `camera_lens`. Omitted
`light` uses the native incident sources; a supplied explicit source requires
an empty scene light list. An explicit source is one of:

```json
{
  "type": "area",
  "origin_m": [0, 0.75, 1.96],
  "axis_u": [1, 0, 0],
  "axis_v": [0, -1, 0],
  "width_m": 0.65,
  "height_m": 0.65,
  "spectrum": {"continuum": [[380, 0.018], [780, 0.018]]}
}
```

An area source emits from the `axis_u × axis_v` side with constant radiance.
Axes must be nonzero and orthogonal. Alternatively use
`{"type":"sky_cap","axis":[0,0,1],"half_angle_deg":90,"spectrum":...}`.
The cap is uniform radiance inside its cone and dark outside; 180 degrees gives
an all-sphere reference environment. It is prescribed spectral illumination,
not an atmospheric sunset simulation.

For sharp surface paths, `studio_disks_v1` combines distant circular sources.
Use this object as `surface_path_v1.light`. All disks share one spectrum.
With smooth glass set `caustics.passes` to zero. Omit the caustics block on
opaque-only scenes.

```json
{
  "type": "studio_disks_v1",
  "spectrum": {"continuum": [[380, 0.007], [780, 0.007]]},
  "disks": [
    {"axis": [0, 0, 1], "half_angle_deg": 90, "gain": 0.024},
    {"axis": [-0.45, 0.6, 1], "half_angle_deg": 39, "gain": 0.57},
    {"axis": [0.95, -0.15, 0.45], "half_angle_deg": 26, "gain": 0.14}
  ]
}
```

Supply 1–8 nonzero world directions pointing toward sources. Angular radii
span 1–180 degrees and radiance gains span 0.000001–10000. Radiance adds in
overlaps. Camera, reflected, transmitted and shadow rays see the same angular
field. Sources have no finite position, distance falloff or parallax.
The sampler selects a disk in proportion to gain times solid angle and samples
uniformly within it. At any direction the density is the sum of gains of all
covering disks divided by `studio_integrated_gain_sr`. Both direct sampling
and continuation use this density for multiple importance sampling.
The receipt groups disks as one environment source and reports
`environment_policy`, `studio_disk_count` and the integrated gain.

Use this lighting with vacuum surface paths and ordinary roulette. Media,
thermal sources, photon maps, guided continuation, optical splitting and
physical shutter are excluded. Compare a few poses before committing to a
sequence. Broad fill can soften highlights and reduce color separation.
For a matched comparison keep exposure, sample count, camera sampler and
wavelength sampler fixed across profiles.

Source `lines` are up to 16 `[vacuum_nm, integrated_radiance]` pairs, in
W/(m² sr) per line. `continuum` is 2–32 piecewise-linear
`[vacuum_nm, radiance_per_nm]` knots, in W/(m² sr nm). Both may coexist.
Wavelengths must be strictly increasing in 380–780 nm; strengths are nonnegative.
Elastic reflection/scattering preserves the sampled wavelength.

Materials use `{"object_id":"wall","model":"diffuse","reflectance":...}`.
Reflectance is a piecewise-linear curve with 2–32 knots including 380 and 780 nm,
bounded in [0,1]. The cosine-sampled Lambertian continuation multiplies throughput
by reflectance once. Optional `two_sided:true` models an opaque thin sheet;
the default is one-sided.

`model:"ggx"` additionally requires `roughness` in [0.03,1]. Its reflectance
curve supplies spectral Schlick F0. This is a single specular microfacet lobe,
not a complete coated dielectric, measured conductor or full Disney material.
The scene testbench includes a matte sphere and a neutral GGX reflector.

`model:"mirror"` supplies an ideal delta reflector for planes in vacuum.
The same spectral reflectance curve multiplies the reflected continuation
once. The plane contributes through the reflected ray and supports the
optional `two_sided` setting. To integrate authored mirror or subject
translation, see [V3 physical shutter](v3_physical_shutter.md).

## Smooth glass and surface caustics

### Primitive bindings and explicit rows

Ordinary V3 prepares a lookup per evaluated primitive. Parallel bands
borrow the same lookup until the frame finishes. Geometry can exceed 32
primitives while the explicit `surface_path_v1.materials` array still has
a combined limit of 32 rows, including glass. Rows bind by object ID.
Keep a separate binding for each glass instance, even when sharing a mesh.
The ordinary native path evaluates repeated opaque surfaces using their
own hit data and native materials. Omit the material array for all-native
opaque scenes. In a smooth-glass camera path with zero caustic passes, list
the glass objects and any explicit overrides and leave other opaque objects
unlisted. Those receivers use the native RGB basis approximation. Distinct
spectral reflectance rows are never merged merely because their colors match.

Native sources remain limited to 32 enabled lights. A separate diagnostic
table holds 32 authored graph dielectric F0 entries. An explicit
`opaque_dielectric` row overrides that object's graph F0 and uses an
explicit material slot instead. Scenes exceeding the readback table are
refused with the first excess ID. Native import limits, work budgets,
physical shutter admission and calibration routes remain independent.

### Separate closed glass objects in sharp camera paths

For multiple glass bodies include one row per
stable mesh object ID in the saved `surface_path_v1` profile. This fragment
uses two instances that may share the same mesh asset.

```json
{
  "caustics": {"passes": 0},
  "materials": [
    {"object_id": "lens", "model": "smooth_glass", "absorption_per_m": 0.2},
    {"object_id": "bead", "model": "smooth_glass", "glass": "constant", "ior": 1.39,
     "absorption_450_550_650_per_m": [8, 2, 0.1]}
  ]
}
```

The three coefficients give Beer–Lambert extinction per meter at 450, 550
and 650 nm. The renderer interpolates linearly and holds the endpoint values
outside that range. Supply either the scalar or the three coefficients.
With zero passes, native opaque objects can remain unlisted. Use native lighting
or one explicit area source. Inspect `spectral_transport.smooth_glass.objects` for the full
binding list. The legacy glass ID and model describe its first row.
Camera event counts combine all bodies.

The multi-object and three-coefficient options require closed meshes, exterior
camera and emitter, and ordinary Fresnel roulette. They exclude area
continuation, media, thermal emitters, split branches and physical shutter.
For photon mapping, use a single rectangular area emitter and diffuse plane
or explicitly bound mesh receivers. The emitter must have a separating projection from each glass
bounding box along a world or emitter axis with over one micrometer clearance.
The default gather radius uses the largest individual extent. Guided launch
encloses the combined bounds. The map key includes each element's stable ID,
index model and extinction, independent of material row order. Inspect
`photon_interfaces` for all sampled glass hits and `multi_glass_deposits` for
records transmitted into at least two distinct elements before deposition.

In vacuum a triangle mesh can act as an opaque stop. Bind it explicitly as
`diffuse` with `"reflectance":[[380,0],[780,0]]`. All coefficients must be
zero. Intercepted photons terminate and appear in `stop_absorbed_w` when
positive. This includes a black retainer that clips a lens rim. Absorption
along the glass segment is applied before the stop. The mesh receives no deposits. A two-sided diffuse plane reflects
on each incident side independently. It cannot transmit a rear projection.

The camera aperture and each glass pair must clear a one-micrometer
margin. Overlapping world bounds trigger a separating-plane search that
projects every relevant triangle vertex. It starts along the center axis,
then uses extreme vertices to refine the direction. The aperture uses an
enclosing ball. The search stops after 24 directions per pair or 16 million
triangle visits across unresolved pairs per admission. This conservative
check can reject separated shapes, particularly with overlapping convex
hulls. Tangency, overlapping
interiors and nesting remain unsupported. A faceted sphere can have clearance
where ideal spheres touch. Verify admission on every evaluated pose.

### Mesh receivers and rear projection

For a reflective two-sided triangle mesh select `diffuse_mesh` and supply a
spectral reflectance curve. For a transmitting screen select `ground_glass`.
Each model uses the evaluated geometric normal and requires vacuum and a
rectangular area light. The following example assigns illustrative optical
coefficients to a three-millimeter screen.

```json
{
  "object_id": "screen",
  "model": "ground_glass",
  "reflectance": [[380, 0.12], [780, 0.12]],
  "transmittance": [[380, 0.76], [780, 0.76]],
  "thickness_m": 0.003
}
```

Use matching vacuum wavelength knots from 380 to 780 nm. Reflection and
transmission are nonnegative and sum to at most one at each knot. The
remainder is absorbed. Both responses are Lambertian and reciprocal. These
effective coefficients describe the whole diffuser. There is no internal
volume scattering, refractive walk or lateral diffusion inside the screen.

Omit `thickness_m` for one sheet, either a mesh or a plane. For a slab mesh
with outward winding, specify the normal separation of the two parallel
faces in meters (0.000001 through 1). Each side traces inward to the first
hit. Only an opposing face on the same primitive at that spacing can
transmit. The tolerance is the greater of one nanometer and 0.001% of the
thickness. Rims, blockers and unmatched faces absorb the transmission share.
Place the viewing camera beyond the rear face and point it toward the screen.

Photon gathers use separate spatial cells for each mesh instance, wavelength
band and incident side. A deposit contributes only within its connected
coplanar patch. Adjacent triangles must share an exact edge with opposite
traversal. The quadratic kernel is normalized over that patch using its
oriented boundary. Creases and disconnected islands keep separate support.
Use nonoverlapping, consistently wound triangulations. Very small facets
can be noisy. When mesh deposits exist, `smooth_glass.mesh_caustics`
reports the incident, reflected, transmitted and absorbed watts summed
over those deposits. This partitions part of the existing receiver ledger.
Direct area lighting and ordinary camera continuations remain separate.

### Single glass with photon mapping

Add one smooth glass material to the saved `surface_path_v1.materials` list.
Its object must be a closed runtime mesh. The other objects can be matte
planes, explicit mesh receivers or black mesh stops. Use an explicit rectangular spectral area light and start
the camera and emitter outside the glass.

```json
{"object_id":"glass_ball","model":"smooth_glass"}
```

The material defaults to clear SCHOTT N-BK7. Set `"glass":"constant","ior":1.52`
for a wavelength-independent index, or set `"absorption_per_m":2.5` for
achromatic Beer–Lambert absorption. The camera and forward photons use the
same wavelength-dependent Snell and Fresnel interfaces, including internal
reflection. Camera radiance and photon power use their respective transport
weights. The editor loads the full optical mesh when applying this profile.

One map is built for the prepared render and is shared by the film. It covers
light from the area emitter through a chain of smooth specular events to the
first matte plane. The camera handles direct light and other paths, and
continues from the map contribution across diffuse bounces. A reverse camera
hit through the same specular chain is assigned to the map once. Each diffuse
plane receives photons by geometry and side, so the scene needs no receiver
list.

Omit `caustics` to use four batches of 16,384 photons, seed 19, 48 continuum
bands, and a fixed support radius equal to 3% of the glass mesh's largest
world-space extent. Optional controls are saved under `surface_path_v1`.

```json
{"caustics":{"passes":16,"photons_per_pass":16384,"seed":19,"bins":48}}
```

The budget is capped at 262,144 photons per map. The passes extend one
deterministic launch stream into one cumulative map. Camera samples are a
separate budget. The default reconstruction uses fixed spatial support and
source-weighted continuum bands, with separate exact line atoms. A fixed
budget has finite spatial and wavelength resolution. For a camera-only
comparison set `passes` to zero. A saved `radius_m` overrides the geometric
default.

Two independent saved sampling choices are available in the same
`caustics` object:

```json
{
  "caustics": {
    "passes": 16,
    "photons_per_pass": 16384,
    "seed": 19,
    "bins": 48,
    "photon_launch": "glass_guided",
    "camera_fresnel": "split_first"
  }
}
```

`glass_guided` mixes a proposal aimed at a sphere enclosing the glass with
the original cosine hemisphere sampler. Each photon carries the ratio of
physical cosine density to proposal density. Launches whose origin lies
inside the enclosing sphere use the cosine sampler. The map key includes the
proposal, and the weighted launch-power ledger is an estimate of emitted flux.

For a directly illuminated 3D subject imaged on a screen, use
`"photon_launch": "diffuse_glass_guided"` with `max_depth: 1`, positive
passes, one area light, vacuum and ordinary Fresnel roulette. Give each
colored subject a `diffuse_mesh` material and spectral reflectance curve.
An emitted cosine ray must first reach a diffuse mesh. Its hit launches
an independent cosine/cone mixture from the illuminated hemisphere,
weighted by the spectral Lambertian reflectance and proposal correction.
A subsequent smooth-glass interaction is required before deposition.
Opaque blockers and the area light can occlude this path.

This mode estimates one reflected-light path family. The power ledger
begins at the illuminated mesh. It excludes the directly backlit glass
paths of `glass_guided`, interreflection between subject surfaces and
multiple scattering at the screen. Camera direct lighting remains enabled.
The single camera vertex prevents a second estimate through the screen.
For a pure projection check the direct and caustic XYZ components separately.

`split_first` traces both Fresnel branches when the camera ray starts by
hitting the smooth glass. Each branch carries its Fresnel probability, and
subsequent interfaces use roulette. This choice preserves the photon map key.
The transport report separates primary camera paths from extra split
continuations. The work limit counts up to two branches per camera sample.

`split_bounded` additionally splits up to three internal interfaces and avoids
roulette on split specular chains. It is experimental: see [weights, ownership,
branch limits and qualification](spectral_estimator.md). Combined with the
independent medium split it admits at most six branches per primary sample.

`split_camera_exit` reserves one additional exit split for an unscattered
camera path, with at most four branches when first-segment medium splitting
is enabled. It remains experimental: equal-time beam/edge gates still fail.

Omitting the choices selects `cosine` and `roulette`, which also work as
explicit values. File Save retains both choices for subsequent ordinary jobs.

`output_component` can display `caustic` or `caustic_bounce` for this profile.
The first is gathered on the first matte surface of a camera path. The second
is gathered after a prior matte interaction, such as light bouncing from a
focused spot on a floor onto a wall. The normal `total` combines both with
the ordinary path components. The transport report records the effective
radius, map identity, launch and deposit counts, power by band, glass events
and reverse source hits assigned to the map.

The bounded profile supports one closed smooth dielectric, one rectangular
area light, diffuse plane receivers, and an optional homogeneous exterior
medium. Rough transmission, nested dielectrics, and general mesh receivers
require additional qualification. The existing specialized photon instrument
continues to handle its documented configurations.

## Medium and diagnostics

Optional `medium` describes one homogeneous axis-aligned box:

```json
{
  "bounds_min_m": [-0.99, 0.01, 0.001],
  "bounds_max_m": [0.99, 1.99, 1.99],
  "sigma_a_per_m": [[380, 0.015], [780, 0.015]],
  "sigma_s_per_m": [[380, 0.25], [780, 0.25]],
  "g": 0.25
}
```

Coefficient curves cover 380–780 nm and are nonnegative. Pure absorption uses
Beer–Lambert transmission. Camera continuation uses exponential free flight,
analog absorption/scattering selection and Henyey–Greenstein directions,
including subsequent surface/volume interactions. The exterior medium stops
at the smooth dielectric boundary. Its coefficients do not apply inside the
solid. VF3D, nested media, curves and the existing atmosphere provider use
other routes.

With smooth glass, the forward pass attenuates the ballistic deposits using
wavelength-dependent extinction. It also deposits the probability-weighted
first medium scatter reached through a specular chain. The camera integrates
that volume estimate with the phase function and camera-side extinction. It
samples ordinary direct-lit fog and continued surface/volume paths separately.
Reverse emitter hits through a specular chain are assigned once to the
appropriate map. The fog cell width is 0.04 m by default. Override it with
`medium.caustic_cell_m` from 0.005 to 1 m. The existing surface radius and
spectral bin settings still control the surface map.

`output_component: "volume_caustic"` displays the focused fog contribution,
which the report includes as `volume_caustic_subset` inside `volume`. A
nonzero medium changes the weighted map key. The `ballistic_launch_key`
identifies the dry launch schedule for matched comparisons. Zero-density fog
preserves the dry surface map and image. Per-band diagnostics account for
medium absorption and scattering alongside receiver, escape and glass power.
The volume estimate uses cell averaging at finite spatial and spectral
resolution.

Up to eight probes record `{name,x,y}`. Linear, unexposed XYZ is partitioned into
`direct_xyz` (no medium scatter, no prior surface continuation),
`surface_indirect_xyz` (additional surface interactions, no medium scatter), and
`volume_xyz` (any path with a medium scatter). These sum to `total_xyz`.
`surface_order_Y` resolves non-volume contributions by additional surface count.
Changing displayed component leaves the sampled paths and probe totals intact.
The standard-error field is a sample-second-moment estimate; stratified spectral
samples and a single seed do not establish a confidence interval. Event counters
are diagnostics, not an emitted-watt conservation ledger.

## Reproduce

For a matched visible-source and selective-reflector matrix through saved scenes,
including same-white spectra and direct-shadow controls, see the
[spectral material response bench](spectral_material_response.md).

From the checkout, build the normal headless CLI and run:

```sh
make ray-tracing-render-headless
python3 tools/spectral_room_testbench.py \
  --cli build/toolchains/clang/arm64/tools/cli/ray_tracing_render_headless \
  --output /tmp/optic-room-demo --width 256 --height 192 --samples 1024
make test-headless-spectral-surface-path
```

Use the actual CLI path printed by the build on other toolchains/platforms.
Use `--view shadow`, `--wall orange|neutral|black`, `--component direct|surface_indirect|volume|total` and `--fog` for matched diagnostics. `--seed`, `--exposure` and `--max-depth` are explicit overrides. Keep camera, source, exposure, seed and depth fixed when comparing wall colors or components.

The tool stages a portable request, runtime scene and existing native sphere
mesh. It writes the summary, native BMP and lossless PNG. Choose a fresh output
root; existing case directories are preserved. No denoising or reconstruction
change is involved.

Qualification covers an independent four-dimensional colored-panel integral,
source scaling and spectral selection, black controls, analytical absorption,
multiple-scattering constant-radiance equilibrium, surface→fog and fog→surface
controls, broadband source × selective-material response, and twelve GGX
hemisphere references. These are scoped physical checks, not whole-engine
certification or proof that a fixed budget converges in arbitrary scenes.

The ordinary summary also exposes disjoint non-scattered indirect path classes
and a surface-light PDF consistency ledger; see
[the diagnostic contract](spectral_error_diagnostics.md#non-scattered-indirect-classes-and-sampling-balance).
These observational subsets do not change the beauty-film component schema or
require a scene opt-in. Experimental volume light proposals apply at volume
vertices, never at later surface vertices merely because the path contains fog.

### Progressive local camera passes

For a static scene directory containing `scene.json`, `request.json` and its
resources, use Python with NumPy and a fresh output directory.

```sh
python3 tools/spectral_progressive.py --cli "$CLI" --base "$SCENE" \
  --output "$NEW_OUTPUT" --passes 8 --spp 8 --seconds 120 --adaptive
```

This tool reads the saved V3 surface profile. The request must reference
`scene.json` directly without a spectral override. Use a plain camera film
without probes, tracing or sample audits. Smooth glass requires zero photon
passes. The runner writes unexposed float64 `XYZ.npy` after each complete
production pass and records seed and pass counts in `progress.json`. The time
limit bounds render subprocesses. Setup, writing results and termination can
add overhead. A timed-out pass contributes nothing. If no production pass
completes, increase the budget or reduce samples per pass.

Without `--adaptive`, each pass uses the requested samples throughout the film.
With it, two independent pilots of up to four samples each measure disagreement
in XYZ. Their pixels never contribute to the production estimate. The frozen
`surface_path_v1.sample_grid` string has 256 binary digits in row-major order.
Each of the 16 by 16 cells uses either the requested count (`1`) or half rounded
up (`0`). The upper half by mean squared disagreement, including ties, gets
full sampling. The maximum still governs work admission. All production passes
use the same allocation and are averaged equally. Pilot overhead can exceed
savings on short runs. Rare paths can be missed by both pilots.

### Glass and indirect lighting

For a single rectangular area emitter, smooth glass, vacuum and zero photon
passes, `caustics.continuation` optionally accepts `area_mis` in place of
`bsdf`. At an opaque camera hit whose segment to the window center crosses the glass
bounds, the sampler chooses a direction
toward the rectangle with probability 0.25 and the ordinary material proposal
otherwise. Both techniques use their joint probability density, including
the competing density for direct lighting. An intervening dielectric still
refracts or reflects the path, and an opaque blocker still blocks it.
This experimental option can reduce noise in window-lit shadows while
increasing variance where the source is a poor directional guide.

With this single-emitter `area_mis` configuration, set
`caustics.dielectric_interface_reserve` to an integer from 0 through 4.
The default is zero. A positive reserve requires `max_depth` of at least 2,
and their sum must be at most 12. For example, `max_depth` 7 with reserve 4
allows a branch to reach 11 surface interactions if it encounters four
glass interfaces. Each reflection or transmission earns one credit until the
reserve runs out. An opaque-only path still stops at 7. Reflected and
transmitted branches inherit credits used along their common prefix.
Work admission charges the maximum possible depth. For a positive reserve,
`spectral_transport.quality` reports `ordinary_surface_budget`,
`dielectric_interface_reserve` and the total `max_surface_interactions`.

A hollow globe may consume four surface interactions on the way to the
background alone. Compare depth limits on the raw film before tuning opacity.
For a constant-index reference use `"glass":"constant","ior":1.5168` on the
smooth glass material. The default dispersive glass uses Schott N-BK7.
