"""Plan opt-in native UV3 image residency before a scene update.

No rendering, image conversion, or mutation of the authoring package. The
caller supplies the active plan when preparing a replacement in the same cache.
"""
from copy import deepcopy
from pathlib import Path
from math import sqrt, dist, isfinite
import struct

MIB=1024**2


def pyramid(w,h):
    n=0
    while True:
        n+=w*h*16
        if w==h==1:
            return n
        w,h=max(w//2,1),max(h//2,1)


def xyz(v):
    return tuple(v[k] for k in 'xyz')


def screen_extent(obj,request):
    """Projected area proxy using a conservative enclosing sphere distance."""
    t=obj['transform']
    box=obj['extensions']['line_drawing']['local_bounds']
    camera=request['inspection']
    scale=xyz(t['scale'])
    lo,hi=xyz(box['min']),xyz(box['max'])
    a,b,c=[abs((y-x)*s) for x,y,s in zip(lo,hi,scale)]
    radius=sqrt(sum((max(abs(x),abs(y))*s)**2 for x,y,s in zip(lo,hi,scale)))
    gap=dist(xyz(camera['camera_position']),xyz(t['position']))-radius
    focal=request['render']['height']*camera['camera_zoom']
    if not all(map(isfinite,(gap,focal,a,b,c))) or min(focal,a+b+c)<=0:
        raise ValueError('Invalid camera or extent')
    return focal*sqrt(a*b+b*c+a*c)/max(.001,gap)


def plan(scene,root,request,limit,active=None,fixed=None,focus=(),reserve=0):
    """Return a derived scene and resource receipt, or refuse without changes."""
    root=Path(root).resolve()
    out=deepcopy(scene)
    rows={}
    focus=set(focus)
    held=dict((active or {}).get('resources',{}))
    if not isinstance(limit,int) or limit<=0 or fixed not in (None,0,1,2,3):
        raise ValueError('Invalid cache plan')
    for o in out['objects']:
        rt=o.get('extensions',{}).get('ray_tracing',{})
        s=rt.get('surface_sampling')
        if not s:
            continue
        if rt['surface_mapping']['version']!=3 or not s.get('channels'):
            raise ValueError('Only UV3 image composition is supported')
        oid=o['object_id']
        if oid in rows:
            raise ValueError('Duplicate object')
        dims={}
        for channel,image in s['channels'].items():
            path=(root/image['path']).resolve(strict=True)
            if not path.is_relative_to(root):
                raise ValueError('External texture')
            with path.open('rb') as f:
                data=f.read(24)
            if data[:8]!=bytes.fromhex('89504e470d0a1a0a') or data[12:16]!=b'IHDR':
                raise ValueError('Invalid PNG')
            w,h=struct.unpack('>II',data[16:])
            if not 0<min(w,h)<=max(w,h)<=1024 or w&(w-1) or h&(h-1):
                raise ValueError('Invalid dimensions')
            dims[channel+'-'+image['color_space']+'-'+image['sha256']]=(w,h)
        extent=screen_extent(o,request)
        maximum=min(3,max(0,min(min(d) for d in dims.values()).bit_length()-4))
        choices=[{k+'-'+str(i):pyramid(w>>i,h>>i) for k,(w,h) in dims.items()}
                 for i in range(maximum+1)]
        level=0
        pixels=max(max(d) for d in dims.values())
        while level<maximum and pixels>>(level+1)>=max(32,extent):
            level+=1
        if oid in focus:
            level=0
        if fixed is not None:
            if fixed>maximum:
                raise ValueError('Fixed policy exceeds texture bounds')
            level=fixed
        rows[oid]=(s,choices,level,extent)
    if not isinstance(reserve,int) or reserve<0 or reserve>=limit:
        raise ValueError('Invalid staging reserve')
    if focus-rows.keys():
        raise ValueError('Focus must identify sampled objects')
    # Admit the complete coarse set first. Upgrade the largest projected
    # demands first, charging identical immutable resources only once.
    levels={k:(v[2] if fixed is not None else len(v[1])-1) for k,v in rows.items()}
    def resources():
        return {key:n for k,i in levels.items() for key,n in rows[k][1][i].items()}
    def fits():
        union=held|resources()
        return (len(union)<=2048 and sum(union.values())<=limit and
                (not reserve or sum(resources().values())<=limit-reserve))
    if not fits() and fixed is None:
        # Tightly packed live data can itself supply the fallback. Do not
        # refuse a warm view simply because creating coarse copies costs more.
        for k,(_,choices,want,_) in rows.items():
            for i,choice in enumerate(choices):
                if choice.items()<=held.items():
                    levels[k]=i
                    break
    if not fits():
        raise MemoryError('Cannot stage minimum detail. Retain the active scene.')
    for k in sorted(rows,key=lambda k:(k not in focus,-rows[k][3],k)):
        old=levels[k]
        for i in range(rows[k][2],old+1):
            levels[k]=i
            if fits():
                break
    for k,(s,choices,want,extent) in rows.items():
        s['resident_mip']=levels[k]
    final=resources()
    return out,dict(levels=levels,resources=final,bytes=sum(final.values()),
                    stage_bytes=sum((held|final).values()),limit=limit,
                    fallback=sorted(k for k,v in levels.items() if v>rows[k][2]),
                    retained_finer=sorted(k for k,v in levels.items() if v<rows[k][2]))


if __name__=='__main__':
    import argparse,json
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scene',type=Path)
    parser.add_argument('request',type=Path)
    parser.add_argument('output',type=Path,help='New sibling JSON in a private working package')
    parser.add_argument('--mib',type=int,default=128,choices=range(1,1025),metavar='N')
    parser.add_argument('--focus',action='append',default=[],help='Give this sampled object first choice under pressure')
    parser.add_argument('--reserve-mib',type=int,default=0,help='Leave this much space above the new resident set')
    parser.add_argument('--active',type=Path,help='Previous .plan.json for this process')
    args=parser.parse_args()
    if args.output.parent.resolve()!=args.scene.resolve().parent or args.output.suffix!='.json':
        parser.error('Choose a sibling scene to preserve relative asset references.')
    scene,receipt=plan(json.loads(args.scene.read_bytes()),args.scene.parent,
                       json.loads(args.request.read_bytes()),args.mib*MIB,
                       json.loads(args.active.read_bytes()) if args.active else None,focus=args.focus,reserve=args.reserve_mib*MIB)
    proof=args.output.with_suffix('.plan.json')
    if args.output.exists() or proof.exists():
        parser.error('Choose a fresh destination.')
    with proof.open('x') as fp:
        json.dump(receipt,fp,sort_keys=True)
    with args.output.open('x') as fp:
        json.dump(scene,fp,allow_nan=False)
    print('Planned bytes',receipt['bytes'],'staging bytes',receipt['stage_bytes'])
