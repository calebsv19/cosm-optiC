"""Keep ambiguous STL welds flat when publishing generated shading normals."""

import math


def isolate_ambiguous_corners(mesh):
    """STL has no sheet identities where more than two faces meet an edge."""
    if mesh.get('normal_provenance') not in ('generated_smooth', 'generated_crease_aware'):
        return False
    vertices = mesh['vertices']
    positions = [tuple(v[k] for k in 'xyz') for v in vertices]
    # The compiler splits vertex indices at creases. Count physical edges
    # using exact welded positions, including every face on every sheet.
    position_ids = {}
    welded = [position_ids.setdefault(p, i) for i, p in enumerate(positions)]
    incidence = {}
    ambiguous = set()
    for triangle in mesh['triangles']:
        a, b, c = (welded[triangle[k]] for k in 'abc')
        for i, j in ((a, b), (b, c), (c, a)):
            key = (i, j) if i < j else (j, i)
            count = incidence.get(key, 0) + 1
            incidence[key] = count
            if count == 3:
                ambiguous.update(key)
    if not ambiguous:
        return False

    # Replace all corners at either endpoint. This also removes influence
    # that could have propagated around the vertex through another edge.
    new_vertices, new_normals, remap = [], [], {}
    for triangle in mesh['triangles']:
        indices = [triangle[k] for k in 'abc']
        face_normal = None
        if any(welded[i] in ambiguous for i in indices):
            a, b, c = (positions[i] for i in indices)
            u = [q-p for p, q in zip(a, b)]
            v = [q-p for p, q in zip(a, c)]
            n = (u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0])
            length = math.hypot(*n)
            face_normal = tuple(x/length for x in n)
        for corner, i in zip('abc', indices):
            flat = face_normal if welded[i] in ambiguous else None
            key = (i, flat)
            if key not in remap:
                remap[key] = len(new_vertices)
                new_vertices.append(vertices[i])
                new_normals.append(dict(zip('xyz', flat)) if flat else mesh['normals'][i])
            triangle[corner] = remap[key]
    mesh.update(vertices=new_vertices, normals=new_normals, vertex_count=len(new_vertices),
                normal_count=len(new_normals))
    return True
