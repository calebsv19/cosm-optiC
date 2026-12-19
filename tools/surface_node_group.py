#!/usr/bin/env python3
"""Publish and instantiate self-contained procedural surface node groups."""
import argparse
import copy
import json
from pathlib import Path
import re
import subprocess
import tempfile

FORMAT = 'optic.surface_node_group_v1'
SLOTS = ('base', 'layer', 'top')
FINISH = ('coverage', 'color', 'roughness', 'reflection', 'dielectric_f0')
DETAIL = ('height', 'height_m', 'detail_coverage', 'detail_normal', 'detail_strength',
          'max_slope', 'step_m')
CAPS = {1: 'optic.surface_graph_v1', 2: 'optic.opaque_finish_mix_v1',
        3: 'optic.surface_mask_ramp_v1', 4: 'optic.finish_stack_v1'}


def ports(slot):
    if slot == 'base':
        return dict({'color': 'base_color', 'roughness': 'roughness', 'dielectric_f0': 'dielectric_f0'},
                    **{key: 'base_'+key for key in DETAIL})
    return {key: slot+'_'+key for key in FINISH+DETAIL}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def version(graph):
    v = graph['version']
    require(v in CAPS and graph['required_capability'] == CAPS[v] and graph['color_space'] == 'linear',
            'Expected a linear procedural graph')
    return v


def publish(graph, slot, name, controls):
    """Copy dependencies of the selected slot, including shared input defaults."""
    source = {node['id']: node for node in graph['nodes']}
    outputs = {k: graph['outputs'][v] for k,v in ports(slot).items() if v in graph['outputs']}
    require('color' in outputs if slot=='base' else 'coverage' in outputs, 'Slot is disconnected')
    needed = set()
    def visit(key):
        if key not in needed:
            needed.add(key)
            for child in source[key].get('inputs', []):
                visit(child)
    for key in outputs.values():
        visit(key)
    require(controls.keys() <= needed, 'A published control is outside the selected slot')
    return dict(format=FORMAT, name=name, slot=slot, version=version(graph),
                nodes=[copy.deepcopy(n) for n in graph['nodes'] if n['id'] in needed],
                controls=copy.deepcopy(controls), outputs=outputs)


def instantiate(graph, package, prefix, slot=None, edits=None, name=None):
    """Materialize an independent, namespaced copy without mutating either source."""
    require(package['format']==FORMAT, 'Unsupported node group format')
    require(re.fullmatch('[a-zA-Z][a-zA-Z0-9_]*',prefix), 'Invalid instance prefix')
    slot = slot or package['slot']
    require(slot in SLOTS and package['slot'] in SLOTS and
            (slot=='base')==(package['slot']=='base'), 'Incompatible slot')
    dest = copy.deepcopy(graph)
    v = max(version(graph), package['version'])
    require(package['version'] in CAPS, 'Unknown graph version')
    dest.update(version=v, required_capability=CAPS[v])
    taken = set(ports(slot).values()) & dest['outputs'].keys()
    require(not taken, 'Occupied slot. Disconnect its outputs before inserting a group')
    source = copy.deepcopy(package['nodes'])
    require(len(source)+len(dest['nodes'])<=64,'Graph exceeds 64 nodes after expansion')
    ids = {n['id']: prefix+'_'+n['id'] for n in source}
    require(len(ids)==len(source) and not set(ids.values()).intersection(n['id'] for n in dest['nodes']),
            'Duplicate node ID or instance prefix')
    require(not (set(edits or {}) - package['controls'].keys()), 'Unknown or private control')
    for n in source:
        key = n['id']
        if edits and key in edits:
            changes=edits[key]
            require(isinstance(changes,dict) and changes.keys() <=
                    n.keys()-{'id','kind','inputs'}, 'Edit parameters only')
            n.update(copy.deepcopy(changes))
        n['id']=ids[key]
        if 'inputs' in n:
            n['inputs']=[ids[x] for x in n['inputs']]
    dest['nodes'].extend(source)
    require(('color' if slot=='base' else 'coverage') in package['outputs'], 'Missing slot output')
    dest['outputs'].update({ports(slot)[key]: ids[value] for key,value in package['outputs'].items()})
    dest.setdefault('node_groups',[]).append(dict(name=name or package['name'],
        members=list(ids.values()), controls={ids[k]:v for k,v in package['controls'].items()}))
    return dest


def validate(cli, graph):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/'graph.json'
        path.write_text(json.dumps(graph,allow_nan=False))
        subprocess.run([cli,'--validate-surface-graph',path],check=True)


def apply_to_scene(scene, graph, object_id):
    """Update only a named, existing procedural or plain material row."""
    rows=scene['extensions']['ray_tracing']['authoring']['object_materials']
    matches=[r for r in rows if r['object_id']==object_id]
    require(len(matches)==1 and sum(o['object_id']==object_id for o in scene['objects'])==1,
            'Expected a unique scene object and existing material row')
    row=matches[0]
    conflicts={'material_graph','materialGraph','material_texture_stack','materialTextureStack',
               'surface_material_binding','authored_texture','procedural_texture','texture_id',
               'surface_sampling','surface_mapping'}
    require(not conflicts.intersection(row), 'Destination already has another material source')
    if 'surface_graph' in row:
        version(row['surface_graph'])
    version(graph)
    row['surface_graph']=copy.deepcopy(graph)
    return scene


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--renderer',type=Path,required=True)
    parser.add_argument('--graph',type=Path)
    parser.add_argument('--out',type=Path,required=True)
    commands=parser.add_subparsers(dest='operation',required=True)
    pub=commands.add_parser('publish')
    pub.add_argument('--slot',choices=SLOTS,required=True)
    pub.add_argument('--name',required=True)
    pub.add_argument('--controls',type=json.loads,default={})
    add=commands.add_parser('insert')
    add.add_argument('package',type=Path)
    add.add_argument('--slot',choices=SLOTS)
    add.add_argument('--name')
    add.add_argument('--prefix',required=True)
    add.add_argument('--edits',type=json.loads,default={})
    apply=commands.add_parser('apply')
    apply.add_argument('scene',type=Path)
    apply.add_argument('--object-id',required=True)
    args=parser.parse_args()
    try:
        if args.graph:
            graph=json.loads(args.graph.read_text())
            validate(args.renderer,graph)
        else:
            require(args.operation=='insert','Publishing and applying require --graph')
            graph=dict(version=1,required_capability=CAPS[1],color_space='linear',nodes=[],outputs={})
        if args.operation=='apply':
            require(args.out.resolve().parent==args.scene.resolve().parent,
                    'Write the scene copy beside the original to preserve relative assets')
            result=apply_to_scene(json.loads(args.scene.read_text()),graph,args.object_id)
        elif args.operation=='publish':
            result=publish(graph,args.slot,args.name,args.controls)
            probe=copy.deepcopy(graph)
            probe['node_groups']=[dict(name=args.name, members=[n['id'] for n in result['nodes']],
                                       controls=args.controls)]
            validate(args.renderer,probe)
        else:
            result=instantiate(graph,json.loads(args.package.read_text()),args.prefix,
                               args.slot,args.edits,args.name)
            validate(args.renderer,result)
        text=json.dumps(result,indent=2,allow_nan=False)+'\n'
        with args.out.open('x') as stream:
            stream.write(text)
    except (KeyError,ValueError,TypeError,AttributeError,OSError,subprocess.CalledProcessError) as exc:
        parser.error(str(exc))


if __name__=='__main__':
    main()
