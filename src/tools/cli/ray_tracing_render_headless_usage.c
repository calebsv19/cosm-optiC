#include "tools/ray_tracing_render_headless_internal.h"

#include <stdio.h>

void ray_tracing_render_headless_usage(const char *argv0) {
    fprintf(stderr,
            "usage: %s --request <request.json> [--preflight|--render] [--summary <summary.json>] [--summary-file-only] [--job-id <id>] [--job-status <job_status.json>] [--photon-prepare-diagnostics --photon-path-ids <id,id,...>]\n",
            argv0 ? argv0 : "ray_tracing_render_headless");
    fprintf(stderr, "       %s --shutter-request <request.json> [--preflight|--render]\n",
            argv0 ? argv0 : "ray_tracing_render_headless");
}
