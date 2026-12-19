"""Append a closed overlay to an optiC graph, publishing just its input controls."""
import argparse
import copy
import json
import re
from pathlib import Path

from surface_node_group import CAPS, FORMAT, ports, require, validate, version


def append_instance(graph, package, key, prefix, edits=None):
    version(graph)
    require(package['format'] == FORMAT and package['slot'] in ('layer','top'),
            'Expected an overlay group')
    require(all(re.fullmatch('[a-zA-Z][a-zA-Z0-9_]{0,62}', x) for x in (key,prefix)),
            'Use short identifiers')
    require(prefix not in ('layer','top'), 'Reserved layer name')
    require({'coverage','color'} <= package['outputs'].keys(), 'Connect coverage and color')
    dest = copy.deepcopy(graph)
    instances = dest.setdefault('instances', [])
    require(len(instances)<4 and all(item['id']!=prefix for item in instances),
            'Full stack or duplicate instance')
    controls = package['controls']
    require((edits or {}).keys() <= controls.keys(), 'Unknown control')
    outputs = {ports('layer')[k]:v for k,v in package['outputs'].items()}
    outputs['base_color'] = outputs['layer_color']
    definition = dict(version=3, required_capability=CAPS[3], color_space='linear',
                      controls=controls, outputs=outputs, nodes=package['nodes'])
    require(dest.setdefault('definitions', {}).setdefault(key,copy.deepcopy(definition)) == definition,
            'Conflicting definition')
    bindings = {}
    labels = {}
    nodes = {n['id']:n for n in package['nodes']}
    for name,label in controls.items():
        node = copy.deepcopy(nodes[name])
        changes = (edits or {}).get(name,{})
        require('inputs' not in node and changes.keys() <= node.keys()-{'id','kind','inputs'},
                'Publish leaf parameters only')
        node.update(copy.deepcopy(changes))
        node['id'] = bindings[name] = prefix+'_'+name
        require(len(dest['nodes'])<64 and all(n['id']!=node['id'] for n in dest['nodes']),
                'Full root or duplicate parameter')
        dest['nodes'].append(node)
        labels[node['id']] = label
    if labels:
        dest.setdefault('node_groups',[]).append(dict(name=prefix.replace('_',' ').title(),
            members=list(labels),controls=labels))
    instances.append(dict(id=prefix,definition=key,bindings=bindings))
    dest.update(version=4,required_capability=CAPS[4])
    return dest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('graph','group','out'):
        parser.add_argument('--'+arg, type=Path, required=True)
    for arg in ('renderer','definition','prefix'):
        parser.add_argument('--'+arg, required=True)
    parser.add_argument('--edits',type=json.loads,default={})
    a = parser.parse_args()
    result = append_instance(json.loads(a.graph.read_text()),json.loads(a.group.read_text()),
                             a.definition,a.prefix,a.edits)
    validate(a.renderer,result)
    with a.out.open('x') as stream:
        json.dump(result,stream,indent=2,allow_nan=False)
