#include "render/runtime_surface_sampling.h"
#include "runtime_spectral_native_material.h"
#include "runtime_spectral_surface_path_internal.h"
#include "render/runtime_opaque_response_3d.h"

static SpectralFinish spectral_finish(RuntimeOpaqueResponse3D response, double nm, double area) {
    SpectralFinish f = {.area=area, .ggx=RuntimePrincipledBSDF3D_Default()};
    f.ggx.valid=true;
    f.rho = RuntimeSpectral_RGBBasis(response.baseColor, nm);
    f.diffuse = response.diffuseWeight;
    f.specular = response.specularWeight;
    f.ggx.roughness = response.roughness;
    f.opaque_dielectric = response.coatedDielectric;
    double f0 = response.dielectricF0;
    if (!response.coatedDielectric && f.specular > 0)
        f0 = RuntimeSpectral_RGBBasis(response.weightedSpecularF0, nm) / f.specular;
    f.ggx.specularF0R=f.ggx.specularF0G=f.ggx.specularF0B=fmin(1,fmax(0,f0));
    double sum=f.diffuse+f.specular;
    f.probability=sum>0 ? f.specular/sum : 0;
    return f;
}

static SpectralFinish effective_finish(const PathMaterial *m) {
    return (SpectralFinish){.rho=m->rho, .diffuse=m->diffuse, .specular=m->specular,
        .probability=m->probability, .ggx=m->ggx, .opaque_dielectric=m->opaque_dielectric, .area=1};
}

bool spectral_path_material(const RuntimeSpectralSurfacePath *context,
    HitInfo3D *hit, double nm, PathMaterial *out, SpectralPrimary *primary) {
    const RuntimeSpectralSurfacePathConfig *p=&context->profile->surface_path;
    PathMaterial m={0};
    m.ggx=RuntimePrincipledBSDF3D_Default();
    m.ggx.valid=true;
    int index = context->bindings[hit->primitiveIndex].material;
    const RuntimeSpectralPathMaterial *material = index < 0 ? NULL : &p->materials[index];
    if (!material || material->opaque_dielectric) {
        RuntimeMaterialPayload3D payload;
        RuntimeOpaqueResponse3D response;
        /* Only the exact paired camera hit shares its graph and finish.
         * Each wavelength still applies its own normal and spectral response. */
        if (primary && primary->resolved) {
            payload = primary->payload;
            response = primary->response;
        } else {
            if (!RuntimeMaterialPayload3D_ResolveFromHit(hit, &payload) ||
                !spectral_native_response(&payload, material ? &material->dielectric_f0 : NULL,
                                          context->native_transport, &response))
                return false;
            if (primary) {
                primary->payload = payload;
                primary->response = response;
                primary->resolved = true;
            }
        }
        if (context->native_transport && payload.emissive > 0)
            m.emission = spectral_native_emission(&payload, nm, context->native_normalization);
        if (context->native_transport && payload.transparency > 0) {
            m.transmission = payload.transparency;
            m.ior = payload.opticalIor;
            m.thin_walled = payload.thinWalled;
            m.glass_roughness = payload.bsdf.roughness;
            m.interface_tint = RuntimeSpectral_RGBBasis(vec3(payload.glassInterfaceTintR,
                payload.glassInterfaceTintG, payload.glassInterfaceTintB), nm);
            double tint = RuntimeSpectral_RGBBasis(vec3(payload.glassAbsorptionColorR,
                payload.glassAbsorptionColorG, payload.glassAbsorptionColorB), nm);
            m.absorption_per_m = -log(fmax(1e-9, tint)) / payload.absorptionDistance;
            m.two_sided = true;
        }
        if (payload.hasMicrodetailNormal &&
            !RuntimeMaterialPayload3D_ApplyShadingNormal(&payload, hit)) return false;
        if (p->trace_enabled || p->output_component >= VIEW_BASE_COLOR) {

            m.authored=true;
            m.base_color=response.baseColor;
            m.detail_active=payload.hasMicrodetailNormal;
            m.graph_detail=payload.graphDetail;
            m.height=payload.microdetailHeight;
            m.coverage=payload.detailCoverage;
            m.layer_coverage=payload.layerCoverage;
            m.limited=payload.detailLimited;
            m.slope_u=payload.microdetailSlopeU;
            m.slope_v=payload.microdetailSlopeV;
        }
        SpectralFinish base = spectral_finish(response,nm,1);
        /* A dielectric covering and a steel conductor share a filtered area.
         * Sample and evaluate both through the existing joint mixture. */
        if (payload.machined && !material && !payload.finishCount) {
            base.opaque_dielectric=true;
            base.diffuse=base.specular=1;
            base.probability=.5;
            base.ggx.specularF0R=base.ggx.specularF0G=base.ggx.specularF0B=.04;
            SpectralFinish steel={.rho=payload.steelF0,.specular=1,.probability=1,
                .area=payload.steelArea,.ggx=base.ggx};
            steel.ggx.specularF0R=steel.ggx.specularF0G=steel.ggx.specularF0B=payload.steelF0;
            steel.ggx.roughness=payload.steelRoughness;
            steel.ggx.anisotropy=payload.brushStrength;
            steel.ggx.machiningDirection=payload.machiningDirection;
            if (steel.area>=1) base=steel;
            else if (steel.area>0) {
                base.area=1-steel.area;
                m.finishes[0]=base;
                m.finishes[1]=steel;
                m.finish_count=2;
            }
        }
        m.rho=base.rho;
        m.diffuse=base.diffuse;
        m.specular=base.specular;
        m.ggx=base.ggx;
        m.opaque_dielectric=base.opaque_dielectric;
        /* A separate interface with its own GGX normal, Fresnel and width.
         * Here area is proposal probability. Attenuation is evaluated at
         * both actual directions for direct light and continuation alike. */
        RuntimeFinishCoat film;
        if (!payload.finishCount && !payload.machined && !m.transmission &&
            !payload.transparency && RuntimeSurfaceFinishCoat(hit,&film)) {
            m.film_coverage=film.coverage;
            m.film_depth=film.depth;
            double choose=.35*film.coverage;
            base.area=1-choose;
            SpectralFinish top={.area=choose,.ggx=base.ggx,.specular=1,.probability=1};
            top.ggx.specularF0R=top.ggx.specularF0G=top.ggx.specularF0B=film.f0;
            top.ggx.roughness=film.roughness;
            top.detail_normal=vec3_normalize(vec3_add(vec3_scale(hit->shadingNormal,1-film.level),
                                                       vec3_scale(hit->hasUnperturbedShadingNormal ? hit->unperturbedShadingNormal : hit->geometricNormal,film.level)));
            m.finishes[0]=base;
            m.finishes[1]=top;
            m.finish_count=2;
        }
        if (payload.finishCount) m.finish_count=payload.finishCount;
        for (int i=0; i<payload.finishCount; ++i) {
            RuntimeOpaqueResponse3D part=payload.finishes[i];
            if (material) {
                part.coatedDielectric=true;
                part.dielectricF0=material->dielectric_f0;
                part.specularWeight=part.dielectricF0>0;
                part.diffuseWeight=part.dielectricF0<1;
            }
            m.finishes[i]=spectral_finish(part,nm,payload.finishArea[i]);
            m.finishes[i].detail_normal=payload.finishNormal[i];
        }
    } else {
        m.rho=RuntimeSpectralCurve_Value(&material->reflectance,nm);
        m.mirror=material->mirror;
        m.diffuse=material->ggx ? 0 : 1; m.specular=material->ggx ? 1 : 0;
        m.ggx.roughness=material->roughness;
        m.ggx.specularF0R=m.ggx.specularF0G=m.ggx.specularF0B=m.rho;
        m.two_sided=material->two_sided;
    }
    int thermal = spectral_thermal_plane_index(context, hit->primitiveIndex);
    if (thermal >= 0 && p->growth[thermal].width) {
        double factor;
        m.rho = spectral_growth_reflectance(&p->growth[thermal], hit->position, nm, m.rho, &factor);
        m.ggx.specularF0R *= factor;
        m.ggx.specularF0G *= factor;
        m.ggx.specularF0B *= factor;
        for (int i=0; i<m.finish_count; ++i) {
            SpectralFinish *f=&m.finishes[i];
            f->rho=spectral_growth_reflectance(&p->growth[thermal],hit->position,nm,f->rho,&factor);
            f->ggx.specularF0R *= factor;
            f->ggx.specularF0G *= factor;
            f->ggx.specularF0B *= factor;
        }
    }
    double sum=m.diffuse+m.specular;
    m.probability=sum>0 ? m.specular/sum : 0;
    *out=m;
    return true;
}

/* The same view-conditioned normal is used to draw and evaluate a lobe.
 * Keep the true boundary normal for rejection, visibility and ray offsets. */
static const HitInfo3D *finish_hit(const SpectralFinish *f,const HitInfo3D *hit,
                                   Vec3 view,HitInfo3D *scratch) {
    if (vec3_dot(f->detail_normal,f->detail_normal)<1e-12) return hit;
    *scratch=*hit;
    scratch->shadingNormal=f->detail_normal;
    scratch->normal=HitInfo3D_ShadingNormalForDirection(scratch,view);
    scratch->shadingNormal=scratch->normal;
    return scratch;
}

static double finish_eval(const SpectralFinish *m,const HitInfo3D *hit,
    Vec3 view,Vec3 direction,double *pdf) {
    if (vec3_dot(hit->geometricNormal,direction)<=0) {
        *pdf=0;
        return 0;
    }
    HitInfo3D local;
    hit=finish_hit(m,hit,view,&local);
    double cosine=fmax(0,vec3_dot(hit->normal,direction));
    double f=m->diffuse*m->rho*cosine/M_PI;
    if (m->opaque_dielectric && m->specular > 0.0) {
        /* Diffuse light crosses the untinted coating on entry and exit. */
        double f0 = m->ggx.specularF0R;
        f *= RuntimeOpaqueResponse3D_DiffuseTransmission(f0, cosine, vec3_dot(hit->normal,view));
    }
    *pdf=(1-m->probability)*cosine/M_PI;
    if (m->specular>0) {
        f+=m->specular*RuntimeSpecularBSDF3D_EvaluateCos(&m->ggx,hit,view,direction).x;
        *pdf+=m->probability*RuntimeSpecularBSDF3D_Pdf(&m->ggx,hit,view,direction);
    }
    return f;
}

/* Evaluate every visible lobe, including the joint density used by MIS. */
double spectral_path_material_eval(const PathMaterial *m,const HitInfo3D *hit,
    Vec3 view,Vec3 direction,double *pdf) {
    if (!m->finish_count) {
        SpectralFinish f=effective_finish(m);
        return finish_eval(&f,hit,view,direction,pdf);
    }
    if (m->film_coverage>0) {
        double p0,p1;
        const SpectralFinish *top=&m->finishes[1];
        double substrate=finish_eval(m->finishes,hit,view,direction,&p0);
        double reflection=finish_eval(top,hit,view,direction,&p1);
        *pdf=m->finishes[0].area*p0+top->area*p1;
        HitInfo3D tmp;
        const HitInfo3D *coat=finish_hit(top,hit,view,&tmp);
        double li=fmax(0,vec3_dot(coat->normal,direction));
        double lo=fmax(0,vec3_dot(coat->normal,view));
        double transmitted=0;
        if(li>0 && lo>0)
            transmitted=RuntimeOpaqueResponse3D_DiffuseTransmission(top->ggx.specularF0R,li,lo)
                       *exp(-m->film_depth*(1./fmax(.001,li)+1./fmax(.001,lo)));
        double coverage=m->film_coverage;
        return (1.-coverage+coverage*transmitted)*substrate+coverage*reflection;
    }
    double sum=0;
    *pdf=0;
    for (int i=0; i<m->finish_count; ++i) {
        const SpectralFinish *part=&m->finishes[i];
        double density;
        sum+=part->area*finish_eval(part,hit,view,direction,&density);
        *pdf+=part->area*density;
    }
    return sum;
}

bool spectral_path_material_sample(const PathMaterial *m,const HitInfo3D *hit,
    Vec3 view,PathRandom *rng,Vec3 *direction,double *pdf,double *weight) {
    SpectralFinish fallback;
    const SpectralFinish *part;
    if (m->finish_count) {
        int k=0;
        if (m->finish_count>1) {
            double choice=spectral_path_random(rng);
            while (k+1<m->finish_count && choice>=m->finishes[k].area)
                choice-=m->finishes[k++].area;
        }
        part=&m->finishes[k];
    } else {
        fallback=effective_finish(m);
        part=&fallback;
    }
    HitInfo3D local;
    const HitInfo3D *chosen=finish_hit(part,hit,view,&local);
    bool specular=part->probability==1 || (part->probability>0 && spectral_path_random(rng)<part->probability);
    double u=spectral_path_random(rng),v=spectral_path_random(rng);
    if (specular) {
        RuntimeSpecularBSDF3DSample sample=RuntimeSpecularBSDF3D_Sample(&part->ggx,chosen,view,1,u,v);
        if (!sample.valid) return false;
        *direction=sample.direction;
        if (m->finish_count<2 && part->probability==1) { *pdf=sample.pdf; *weight=part->specular*sample.throughputR; return true; }
    } else {
        *direction=spectral_path_direction(chosen->normal,sqrt(u),2*M_PI*v);
        if (vec3_dot(hit->geometricNormal,*direction)<=0) return false;
        if (m->finish_count<2 && part->probability==0) { *pdf=fmax(0,vec3_dot(chosen->normal,*direction))/M_PI; *weight=part->diffuse*part->rho; return true; }
    }
    double f=spectral_path_material_eval(m,hit,view,*direction,pdf);
    *weight=*pdf>0 ? f/ *pdf : 0;
    return *pdf>0 && isfinite(*weight);
}
