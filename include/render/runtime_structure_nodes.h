#pragma once
#include <string.h>
/* Scalar generators for optiC composition. Keep identifiers stable in saved graphs. */
#define STRUCTURAL_NODES "growth_band","radial_ray","yarn_crossing","grain_pore","stock_contact","tool_trace","wicking"
enum { FIELD_BAND=1,FIELD_RAY,FIELD_YARN,FIELD_PORE,FIELD_CONTACT,FIELD_TRACE,FIELD_WICK };
static inline int structure_kind(const char *kind){
    static const char *names[]={STRUCTURAL_NODES};
    for(unsigned i=0;kind && i<sizeof names/sizeof names[0];i++)
        if(!strcmp(kind,names[i]))return (int)i+1;
    return 0;
}
