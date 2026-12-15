"""Check presentation addresses independently of the material observation clock."""
from fractions import Fraction
import math

from pinned_surface_history import check


def sha(value):
    return isinstance(value, str) and len(value) == 64 and all(c in '0123456789abcdef' for c in value)


def ratio(value):
    check(isinstance(value, list) and len(value)==2 and all(type(n) is int for n in value)
          and value[0]>=0 and value[1]>0, 'invalid presentation clock')
    return Fraction(*value)


def material_shots(report):
    origin = report.get('origin') or {}
    if 'material_shots' not in origin:
        return None
    link = origin['material_shots']
    check('macro' not in origin and 'ages.json' in report['files'] and 'presentation' in report
          and set(link)=={'source_pin','bake_pin'} and all(sha(v) for v in link.values()),
          'invalid material shot provenance')
    verify_presentation(report)
    return link


def verify_presentation(report):
    timeline = report['presentation']
    rows = timeline['frames']
    rate = ratio(timeline['rate'])
    check(rate>0 and rows and len(rows)==len(report['frames']) and
          timeline['camera_unit'] in ('mm','cm','m') and len(timeline['translation_m'])==3 and
          all(type(v) in (int,float) and math.isfinite(v) for v in timeline['translation_m'])
          and sha(timeline['adapter']) and sha(timeline['producer']), 'invalid material presentation')
    seen, shots = {}, set()
    previous = None
    for i,(row,frame) in enumerate(zip(rows,report['frames'])):
        name, offset = row['shot'],row['shot_offset']
        camera, sample = row['camera_id'],row['camera_sample']
        meta = timeline['cameras'][camera]
        check(meta['camera_id']==camera and sha(meta['pin']) and type(meta['fps']) is int
              and meta['fps']>0 and type(sample) is int and sample>=0 and sha(row['sample_sha256'])
              and ratio(row['camera_s'])*meta['fps']==sample, f'wrong camera address at {i}')
        check(type(row['frame']) is int and row['frame']==rows[0]['frame']+i and
              ratio(row['pts_s'])*rate==row['frame'] and ratio(row['simulation_s'])==
              ratio(report['observations'][frame['observation']]['seconds']),
              f'wrong presentation time at {i}')
        check(isinstance(name,str) and name and type(offset) is int and offset>=0, 'invalid shot')
        if name in shots:
            check(previous['shot']==name and previous['shot_offset']+1==offset and
                  previous['camera_id']==camera, f'inconsistent shot at {i}')
        else:
            check(i==0 or offset==0, f'wrong cut offset at {i}')
            shots.add(name)
        previous = row
        identity = row['sample_sha256'],frame['camera']
        check(seen.setdefault((camera,sample),identity)==identity, f'changed camera sample at {i}')
