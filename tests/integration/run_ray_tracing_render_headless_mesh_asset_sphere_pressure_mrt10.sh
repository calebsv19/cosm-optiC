#!/usr/bin/env bash
set -euo pipefail
export RAY_TRACING_BVH_TRACE_STATS=1

ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
CLI="$ROOT_DIR/build/toolchains/clang/$(uname -m)/tools/cli/ray_tracing_render_headless"
if [[ ! -x "$CLI" ]]; then
  CLI="$ROOT_DIR/build/$(uname -m)/tools/cli/ray_tracing_render_headless"
fi

REQUEST="$ROOT_DIR/tests/fixtures/agent_render_mesh_asset_sphere_pressure_mrt10_request.json"
OUT_ROOT="$ROOT_DIR/build/agent_runs/ray_tracing/mesh_asset_sphere_pressure_mrt10"
SUMMARY="$OUT_ROOT/render_summary.json"
FRAME0="$OUT_ROOT/frames/frame_0000.bmp"

mkdir -p "$OUT_ROOT"
"$CLI" --request "$REQUEST" --render --summary "$SUMMARY" > "$OUT_ROOT/stdout_summary.json"

python3 - "$SUMMARY" <<'PY'
import json
import sys

summary_path = sys.argv[1]
with open(summary_path, "r", encoding="utf-8") as f:
    summary = json.load(f)

assert summary["schema_version"] == "ray_tracing_headless_summary_v1"
assert summary["scene_applied"] is True
assert summary["route_native_3d"] is True
assert summary["prepared_frame"] is True
assert summary["rendered_frames"] is True
assert summary["frames_rendered"] == 1

bvh = summary["bvh_summary"]
assert bvh["triangle_count"] == 65030, bvh["triangle_count"]
assert bvh["trace_calls"] > 0, bvh["trace_calls"]
assert bvh["node_visits"] > 0, bvh["node_visits"]
assert bvh["aabb_tests"] >= bvh["node_visits"], bvh
assert bvh["triangle_tests"] > 0, bvh["triangle_tests"]
assert bvh["trace_overflows"] == 0, bvh["trace_overflows"]
assert bvh["overflow_fallback_calls"] == 0, bvh["overflow_fallback_calls"]

cache = summary["prepared_scene_cache"]
assert cache["valid"] is True
assert cache["hits"] >= 1, cache
assert cache["misses"] == 1, cache
assert cache["stores"] == 1, cache
assert cache["cached_triangle_count"] == 65030, cache
assert cache["cached_bvh_node_count"] in (0, bvh["node_count"]), cache
assert cache["cached_bvh_leaf_count"] in (0, bvh["leaf_count"]), cache

accel = summary["prepared_acceleration"]
assert accel["enabled"] is True, accel
assert accel["active_trace_route"] == "tlas_blas", accel["active_trace_route"]
assert accel["requested_trace_route"] == "tlas_blas", accel["requested_trace_route"]
assert bvh["ready"] is False, bvh
assert bvh["node_count"] == 0, bvh["node_count"]
assert bvh["leaf_count"] == 0, bvh["leaf_count"]
assert bvh["total_bytes"] == 0, bvh["total_bytes"]
assert accel["prepared_accel_reuse_status"] in ("rebuilt", "reused"), accel
assert accel["blas_prepare_calls"] >= 1, accel
assert accel["blas_cache_misses"] == 1, accel
assert accel["blas_cache_invalidations"] == 0, accel
assert accel["blas_full_rebuilds"] in (0, 1), accel
assert accel["blas_full_rebuilds"] == 1 or accel["blas_persistent_cache_hits"] >= 1, accel
assert accel["blas_cached_asset_count"] == 1, accel
assert accel["tlas_node_count"] == 7, accel
assert accel["tlas_instance_count"] == 4, accel
assert accel["tlas_rebuilds"] >= 1, accel
assert accel["tlas_refits"] == 0, accel
assert accel["route_trace_calls"] > 0, accel["route_trace_calls"]
assert accel["route_tlas_trace_calls"] == accel["route_trace_calls"], accel
assert accel["route_tlas_trace_hits"] > 0, accel
assert accel["route_flattened_fallback_calls"] == 0, accel

audit = {entry["object_id"]: entry for entry in summary["object_audit"]}
entry = audit["obj_sphere_pressure_mrt10"]
assert entry["triangle_count"] == 65024, entry["triangle_count"]
assert entry["primary_hit_pixels"] > 0, entry["primary_hit_pixels"]
PY

test -s "$FRAME0"
test "$(dd if="$FRAME0" bs=1 count=2 2>/dev/null)" = "BM"
