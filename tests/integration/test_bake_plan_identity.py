"""Consumer compatibility with compact holds and producer-normalized numeric tracks."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from deliver_scene_frames import check_bake, settings
from pinned_graph_history import baked_history_identity
from render_scene_frames import digest
from spectral_scene_inputs import Observations
from test_pinned_graph_history import write
from test_spectral_scene_inputs import refuse


def check(bake,tmp):
    shutil.copytree(bake,tmp)
    load = lambda name:json.loads((tmp/name).read_bytes())
    receipt = load('receipt.json')
    original = load('plan.json')
    root = tmp/'range'
    obs = Observations(root,receipt['frames_pin'],digest)
    film = settings(obs,None)
    check_bake(tmp,obs,film)
    history = deepcopy(original['history'])
    assert baked_history_identity(history)==obs.report['files']['graph_keys.json']
    assert history==original['history'] and digest(tmp/'plan.json')==receipt['plan_pin']
    if isinstance(original['mapping'],dict):
        rows = load('range/composition.json')
        assert len(rows)==film['count']==3 and rows==[original['mapping']['hold']]*3
        write(tmp/'plan.json',dict(original,mapping=rows))
        check_bake(tmp,obs,film)
        write(tmp/'plan.json',dict(original,mapping=dict(original['mapping'],unknown=0)))
        refuse(lambda:check_bake(tmp,obs,film),'compact hold')
        write(tmp/'plan.json',original)
        for bad in (rows[:2],rows+[rows[0]], [rows[0],dict(rows[1],material_index=1),rows[2]],
                    [rows[0],dict(rows[1],material_index=False),rows[2]]):
            # Isolate the plan-to-expanded-row check even with a refreshed file digest.
            obs.report['files']['composition.json'] = write(root/'composition.json',bad)
            write(tmp/'receipt.json',dict(receipt,map_pin=obs.report['files']['composition.json']))
            refuse(lambda:check_bake(tmp,obs,film),'expanded hold')
        return

    tracks = history['tracks']
    assert tracks[0]['control']>tracks[1]['control']
    assert any(type(v) is int for track in tracks for _,v in track['keys_ms'])
    for key in ([0,False],[0,True],[0.0,.1],[False,.1]):
        invalid = deepcopy(history)
        invalid['tracks'][0]['keys_ms'][0] = key
        refuse(lambda:baked_history_identity(invalid),'key order or value')
    invalid = deepcopy(history)
    invalid['tracks'][0]['keys_ms'].reverse()
    refuse(lambda:baked_history_identity(invalid),'key order or value')
    refuse(lambda:baked_history_identity(dict(history,tracks=tracks+[tracks[0]])),'duplicate')
    write(tmp/'plan.json',dict(original,mapping=original['mapping'][::-1]))
    refuse(lambda:check_bake(tmp,obs,film),'bake plan mapping')


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('hold',type=Path)
    parser.add_argument('reorder',type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.hold,Path(tmp)/'hold')
        check(args.reorder,Path(tmp)/'reorder')
    print('PASS compact hold, stale rows, raw plan, normalized controls, duplicate, order and clock refusals')
