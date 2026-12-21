#include "tools/ray_tracing_render_headless_internal.h"

#include <stdio.h>

void ray_tracing_render_headless_usage(const char *argv0) {
    fprintf(stderr,
            "usage: %s --request <request.json> [--preflight|--render] [--summary <summary.json>] [--summary-file-only] [--compact-geometry] [--film-rows BEGIN END] [--job-id <id>] [--job-status <job_status.json>] [--photon-prepare-diagnostics --photon-path-ids <id,id,...>]\n",
            argv0 ? argv0 : "ray_tracing_render_headless");
    fprintf(stderr, "       %s --studio-batch|--studio-poses --preflight|--render INDEX [INDEX ...] (1-16 in fresh bundle directory)\n",
            argv0 ? argv0 : "ray_tracing_render_headless");
    fprintf(stderr, "       %s --shutter-request <request.json> [--preflight|--render]\n",
            argv0 ? argv0 : "ray_tracing_render_headless");
}
