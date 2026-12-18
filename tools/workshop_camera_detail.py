"""Bounded camera-dependent texture plans for optiC UV3 frame exports."""
from math import dist, isfinite, sqrt
from pathlib import Path
from copy import deepcopy
from struct import unpack
from workshop_residency import MIB, pyramid, xyz


def unit(a):
    length = sqrt(sum(v*v for v in a))
    if not isfinite(length) or length < 1e-8:
        raise ValueError("Invalid camera")
    return tuple(v/length for v in a)


def view(req):
    camera = req['inspection']
    eye = xyz(camera['camera_position'])
    forward = unit([a-b for a,b in zip(xyz(camera['camera_look_at']),eye)])
    w,h = (req['render'][k] for k in ('width','height'))
    focal = h*camera['camera_zoom']
    if min(w,h,focal)<=0 or not isfinite(focal):
        raise ValueError('Invalid viewport')
    return eye, forward, focal, .5*sqrt(w*w+h*h), xyz(camera['camera_look_at'])


def demand(bounds, camera):
    center, radius, area, half_size = bounds
    eye, direction, focal, half, aim = camera
    z = sum((x-e)*v for x,e,v in zip(center,eye,direction))
    distance = dist(center,eye)
    radial = sqrt(max(0.,distance**2-z*z))
    if z+radius<=0 or (radial-radius)*focal > 1.15*half*(z+radius):
        return 0.
    center_weight = 1/(1+(max(0,radial-radius)*focal/(half*max(.01,z)))**2)
    gap = sqrt(sum(max(0.,abs(x-y)-h)**2 for x,y,h in zip(aim,center,half_size)))
    footprint = max(.04,dist(eye,aim)*half/focal)
    attention = 1+14/(1+(gap/(.38*footprint))**4)
    return attention*center_weight*focal*area/max(.04,distance-.18*radius)


class CameraDetail:
    """Immutable input scene. Reuse descriptors across camera samples."""
    def __init__(self, scene, root, limit=128*MIB, reserve=30*MIB):
        if not 0<=reserve<limit:
            raise ValueError('Bad reserve')
        self.scene = deepcopy(scene)
        self.limit, self.target = limit,limit-reserve
        root = Path(root).resolve()
        self.rows = {}
        for o in self.scene['objects']:
            rt = o['extensions'].get('ray_tracing',{})
            s = rt.get('surface_sampling')
            if not s:
                continue
            k = o['object_id']
            if k in self.rows or rt['surface_mapping']['version']!=3:
                raise ValueError('Expected unique UV3 object')
            t = o['transform']
            box = o['extensions']['line_drawing']['local_bounds']
            lo,hi = xyz(box['min']),xyz(box['max'])
            scale = xyz(t['scale'])
            a,b,c = (abs((x-y)*z) for x,y,z in zip(lo,hi,scale))
            radius = sqrt(sum((max(abs(x),abs(y))*z)**2 for x,y,z in zip(lo,hi,scale)))
            bounds = xyz(t['position']),radius,sqrt(a*b+b*c+a*c),(a/2,b/2,c/2)
            dims = {}
            for channel,img in s['channels'].items():
                path = (root/img['path']).resolve(strict=True)
                if not path.is_relative_to(root):
                    raise ValueError('External image')
                with path.open('rb') as f:
                    header = f.read(24)
                if header[:8]!=b'\x89PNG\r\n\x1a\n' or header[12:16]!=b'IHDR':
                    raise ValueError('Expected PNG')
                pair = unpack('>II',header[16:])
                if any(n<1 or n>1024 or n&(n-1) for n in pair):
                    raise ValueError('Bad extent')
                dims[channel+'-'+img['color_space']+'-'+img['sha256']] = pair
            top = min(3,max(0,min(map(min,dims.values())).bit_length()-4))
            choices = [{name+'-'+str(i):pyramid(w>>i,h>>i) for name,(w,h) in dims.items()}
                       for i in range(top+1)]
            self.rows[k] = bounds, max(map(max,dims.values())), choices

    def resources(self,levels):
        return {a:b for k,i in levels.items() for a,b in self.rows[k][2][i].items()}

    def frame(self, request, previous=None, ahead=()):
        cameras = [view(r) for r in (request,*ahead)]
        old = (previous or {}).get('levels',{})
        held = self.resources(old)
        if previous and (old.keys()!=self.rows.keys() or held!=previous['resources']):
            raise ValueError('Previous plan belongs to a different source')
        levels = {k:len(row[2])-1 for k,row in self.rows.items()}
        def fits():
            live = self.resources(levels)
            union = held|live
            return (len(union)<=2048 and sum(union.values())<=self.limit
                    and sum(live.values())<=self.target)
        if not fits():
            raise MemoryError('Cannot stage minimum detail, retain active plan')
        queue = []
        for k,(bounds,size,choices) in self.rows.items():
            pixels = max(demand(bounds,c)*(.32**i) for i,c in enumerate(cameras))
            for i in range(levels[k],0,-1):
                ratio = pixels/(size>>i)
                if old.get(k,i)<i:
                    ratio *= 1.22
                if ratio>.78:
                    queue.append((-ratio,k,i))
        for _,k,i in sorted(queue):
            if levels[k]==i:
                levels[k]-=1
                if not fits():
                    levels[k]+=1
        live = self.resources(levels)
        return dict(levels=levels,resources=live,bytes=sum(live.values()),
                    stage_bytes=sum((held|live).values()),limit=self.limit)

    def apply(self, receipt):
        out = deepcopy(self.scene)
        for o in out['objects']:
            k = o['object_id']
            if k in self.rows:
                o['extensions']['ray_tracing']['surface_sampling']['resident_mip']=receipt['levels'][k]
        return out


def export_path(source, path, prefix, limit=128*MIB, reserve=30*MIB):
    """Materialize one independent runtime per sampled pose next to its assets."""
    import json
    if not prefix.isidentifier() or not 1 <= len(path['frames']) <= 512:
        raise ValueError('Use a new identifier and 1 to 512 samples')
    planner = CameraDetail(json.loads(source.read_bytes()),source.parent,limit,reserve)
    samples = [dict(inspection=f['camera'],render=dict(width=path['width'],height=path['height']))
               for f in path['frames']]
    previous = None
    result = []
    for i,request in enumerate(samples):
        receipt = planner.frame(request,previous,samples[i+1:i+3])
        result.append(dict(index=i,camera=request['inspection'],file=f'{prefix}_{i:04}.json',
                           **{k:receipt[k] for k in ('levels','bytes','stage_bytes')}))
        previous = receipt
    index = source.with_name(prefix+'.manifest.json')
    if index.exists() or any(source.with_name(x['file']).exists() for x in result):
        raise FileExistsError('Choose a fresh prefix')
    for record in result:
        with source.with_name(record['file']).open('x') as f:
            json.dump(planner.apply(record),f,separators=(',',':'),allow_nan=False)
    with index.open('x') as f:
        json.dump(dict(width=path['width'],height=path['height'],limit=limit,
                       reserve=reserve,frames=result),f,allow_nan=False)
    return index


if __name__=='__main__':
    import argparse
    import json
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('path',type=Path)
    parser.add_argument('prefix')
    args = parser.parse_args()
    print(export_path(args.source,json.loads(args.path.read_bytes()),args.prefix))
