# Scene asset storage and cache identity

## Runtime geometry and offline recovery

Keep the runtime mesh, scene and every referenced material, field, curve and
attachment with the project. optiC derives decoded mesh packs (cache schema 5)
and local triangle acceleration records (BLAS schema 3) from the complete file
SHA-256. Revisions with identical bytes can reuse a local record. Formatting
changes also change this digest. Source paths, mtimes and references to
paint programs stay outside the persistent geometry identity.

Keys include the mesh schema, cache schema and pointer ABI. BLAS keys also
cover builder, triangle and BVH layouts and acceleration policy. Records use
a SHA-256 trailer to catch damage and publish by renaming a unique temporary
file. A cache is local trusted scratch. A checksum cannot authenticate it.
Earlier cache names remain untouched. Public mesh documents and standalone
pack formats are unchanged. Ordinary vertex normals and per-corner UV frames
survive warm reads. Procedural surfaces keep their existing exclusions and
the active material owner supplies the binding.

For an independent recovery render, set
`RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE=disabled` and start a fresh
optiC process. A writable fresh directory supplied to both
`RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT` and
`RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT` isolates new records.
Preserve existing caches during rollback. Older renderers continue using
their own cache names and original scene inputs.

## Snapshot sharing

Local workflow previews share decoded meshes and BLAS records in the project's
`.mesh_cache` directory by default. Explicit cache roots still take precedence.
Revision files and exports exclude this directory. Each preview keeps its own
inputs, logs and outputs. Older per-run caches are left in place.

Capture, preview staging and bundle export use independent APFS copy-on-write clones where
supported, with ordinary copy fallback for other source filesystems. Mutable
hard links are not used. Existing dependency containment, source/destination
hash checks, immutable revision identity and preview/final acceptance continue
to apply. Existing scene and asset files are not migrated or rewritten.

`tools/scene_asset_storage.py` also provides new task-owned generated staging.
Successful producer work removes its own staging; exceptions preserve useful
intermediates/diagnostics. The Prismatic Aquarium UV producer uses this helper
for OBJ, unwrapped OBJ and compiled UV carrier output. It retains original mesh,
final UV mesh, authoring parameters, compiler/unwrap hashes, geometry-preservation
receipt and compact compile log. The UV producer also releases projected text and compiled geometry before final
attachment, avoids deep-copying the native mesh, and checks streaming hashes of
vertices/normals/triangles before and after attachment. Pre-existing UV evidence directories are not
adopted or removed by this helper.

An earlier local test showed that two relocated 65,024-triangle scenes write/reuse one native mesh
pack. The first render writes once and the second reuses the record. Both renders
match the pre-storage-change BMP hash. A separate actual 3,968-triangle UV producer
run preserves vertices/normals/triangles exactly, emits 11,904 UV corners and
removes only its new successful staging. Worker distribution and canonical
source adoption remain separate from Main Edit implementation.


## Local reuse and dependency reporting

Run from the optiC checkout with trusted sealed scene workflow bundles.
The first argument is the desired revision. Repeat `--have` for locally
available bundles. Omit `--output` for a read-only estimate.

```sh
python3 -B tools/scene_bundle_reuse.py project/revisions/paint \
    --have project/revisions/base --output fresh-bundle --cache local-cache
```

The command verifies each manifest and dependency, counts new content by
SHA-256 including the new manifest, assembles a complete independent bundle
at a fresh path when requested and checks it before publication. Counts are
logical payload estimates. Filesystem allocation, network protocol overhead
and compressed wire bytes require separate measurements. No worker is
contacted. A matching cache filename indicates an available verified input.
It says nothing about active consumers, archive completeness or deletion
safety. The report retains every record, including unknown and partial files.

## Native placement compatibility

Mesh placements have separate IDs, transforms and hit addresses. The loader
supports 1,024 distinct assets and 1,024 independent visible object slots across
all geometry types. Hidden objects, 3D authoring helpers and validated shared
material placements do not use independent slots. Over-limit inputs fail before
scene publication. Dense sharing and the mesh preview support up to 8,192
placements. Headless object audit rows follow independent scene slots.
Use the Disney v2 pixel probe's `placement_id`, `primitive` and
`local_triangle` for a hit. A material slot may serve multiple placements.

Use `extensions.ray_tracing.instance_material_owner` only for a peer with
identical geometry reference, flags and supported finish. Detach a placement
from its owner before changing its material independently. Give independent
mesh edits their own asset identity. Reusing bytes never implies linked edits.

An optional zero-based `extensions.ray_tracing.direct_light_sample_group`
integer preserves the old primitive's contribution to direct-light sampling.
To split an existing ordered mesh batch, preserve the global triangle order
and assign its former primitive index to each member. This has no effect on
the placement ID, material slot or local triangle. Without this field the
existing primitive index selects samples. Keep the legacy batch route for
older consumers and for cases without verified ordering and binding parity.
The renderer still creates world triangles for compatibility.
