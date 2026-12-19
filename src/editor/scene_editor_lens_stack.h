/* Rebuild from a snapshot so a failed edit never partially moves a surface.
   Each element carries its preceding air gap. The stop belongs to the camera. */
typedef enum {
    STACK_NEW,
    STACK_POSITIVE,
    STACK_NEGATIVE,
    STACK_COPY,
    STACK_REMOVE,
    STACK_LEFT,
    STACK_RIGHT
} StackAction;

static bool stack_edit(SpectralPrescription *p, int *selected, StackAction action) {
    int i = *selected, n = p->count, dest = i;
    if (!SpectralPrescriptionValid(p) || i < 0 || i >= n)
        return false;
    int order[SPECTRAL_LENS_ELEMENTS];
    for (int j = 0; j < n; j++)
        order[j] = j;
    switch (action) {
    case STACK_NEW:
        order[0] = -1;
        n = 1;
        dest = 0;
        break;
    case STACK_REMOVE:
        if (n == 1)
            return false;
        --n;
        for (int j = i; j < n; j++)
            order[j] = j + 1;
        if (dest == n)
            dest--;
        break;
    case STACK_LEFT:
    case STACK_RIGHT:
        dest += action == STACK_LEFT ? -1 : 1;
        if (dest < 0 || dest >= n)
            return false;
        order[i] = dest;
        order[dest] = i;
        break;
    case STACK_COPY:
    case STACK_POSITIVE:
    case STACK_NEGATIVE:
        if (n == SPECTRAL_LENS_ELEMENTS)
            return false;
        for (int j = n; j > i + 1; j--)
            order[j] = j - 1;
        order[++dest] = action == STACK_COPY ? i : -1;
        n++;
        break;
    default:
        return false;
    }
    SpectralPrescription q = {.count = n,
                              .stop_z_mm = action == STACK_NEW ? -1 : p->stop_z_mm,
                              .focus_nm = p->focus_nm,
                              .sensor_width_mm = p->sensor_width_mm,
                              .sensor_height_mm = p->sensor_height_mm};
    double previous = 0;
    for (int j = 0; j < n; j++) {
        int k = order[j];
        SolarFace *a = q.faces + 2 * j;
        double gap = 3;
        if (k < 0) {
            double r = action == STACK_NEW ? 140 : action == STACK_NEGATIVE ? -300 : 300;
            a[0] = (SolarFace){.r = 20, .sphere = r};
            a[1] = (SolarFace){.z = 6, .r = 20, .sphere = -r};
            q.ior_546[j] = 1.52;
            q.dispersion_scale[j] = 1;
        } else {
            const SolarFace *old = p->faces + 2 * k;
            if (k && !(action == STACK_COPY && j == dest))
                gap = old->z - old[-1].z;
            a[0] = old[0];
            a[1] = old[1];
            a[1].z -= a[0].z;
            q.ior_546[j] = p->ior_546[k];
            q.dispersion_scale[j] = p->dispersion_scale[k];
        }
        double lo, hi;
        if (!SpectralFaceBounds(a, &lo, &hi))
            return false;
        // Open only gaps that would otherwise violate conservative surface clearance.
        a->z = j ? fmax(a[-1].z + gap, previous - lo + .01) : 0;
        if (!j && q.stop_z_mm + 1e-6 >= lo)
            q.stop_z_mm = lo - .01;
        a[1].z += a->z;
        if (!SpectralFaceBounds(a + 1, &lo, &hi))
            return false;
        previous = a[1].z + hi;
    }
    if (!SpectralPrescriptionValid(&q))
        return false;
    *p = q;
    *selected = dest;
    return true;
}
