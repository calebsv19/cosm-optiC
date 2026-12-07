#ifndef PROCEDURAL_SOLID_MATERIAL_PROJECTION_H
#define PROCEDURAL_SOLID_MATERIAL_PROJECTION_H
#include "procedural/procedural_solid_material_runtime_program.h"

/* Project a prepared mesh onto its local XY bounds, selecting the top hit.
   Caller provides width*height doubles per buffer. Uncovered depth is -DBL_MAX. */
typedef double (*ProceduralSolidMaterialProjectedValue)(void *,const ProceduralSolidMaterialRuntimeSampleV1 *);
bool ProceduralSolidMaterialProjectTop(const CoreMeshAssetRuntimeDocument *mesh,
    const ProceduralSolidMaterialRuntimeProgramV1 *program,int width,int height,double *depth,double *values,
    ProceduralSolidMaterialProjectedValue sample_value,void *context,ProceduralSolidMaterialGraphReport *report);
/* Evaluate one node on hit geometry from an already validated runtime program. */
double ProceduralSolidMaterialPreparedNodeValue(const ProceduralSolidMaterialGraphV1 *graph,
    size_t node,const ProceduralSolidMaterialGeometryInputs *geometry);
#endif
