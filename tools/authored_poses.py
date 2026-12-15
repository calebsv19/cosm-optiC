"""Ordered, independently authored stills. No inferred motion or solver clock."""
import hashlib
import json
from pathlib import Path

from spectral_scene_inputs import pose_dependencies, read_strict, require


class AuthoredPoses:
    def __init__(self, pairs, digest):
        self.digest = digest
        self.paths = [(Path(s).resolve(strict=True),Path(c).resolve(strict=True)) for s,c in pairs]
        require(self.paths, 'expected at least one scene and camera pair')
        self.rows = [self.inspect(i)[2] for i in range(len(self.paths))]
        self.pin = hashlib.sha256(json.dumps(self.rows,sort_keys=True).encode()).hexdigest()

    def inspect(self, index):
        return self._inspect_document(index)[:3]

    def _inspect_document(self, index):
        scene, view = self.paths[index]
        doc = scene.read_bytes()
        data = view.read_bytes()
        camera = read_strict(data)
        require(isinstance(camera,dict) and set(camera)=={'camera_position','camera_look_at','camera_zoom'},
                f'pose {index} requires camera_position, camera_look_at and camera_zoom only')
        assets = {}

        def bind(asset, expected=None):
            path = (scene.parent/asset).resolve(strict=True)
            if str(path) not in assets:
                assets[str(path)] = self.digest(path)
            require(expected is None or assets[str(path)] == expected, f'stale asset at pose {index}')

        document = read_strict(doc)
        pose_dependencies(document, bind)
        origin = dict(kind='authored_still', index=index, scene=str(scene), inspection=str(view),
                      scene_sha256=hashlib.sha256(doc).hexdigest(), camera_sha256=hashlib.sha256(data).hexdigest(),
                      assets=assets)
        return scene, camera, origin, document

    def frame(self, index, rgb=False):
        return self.frame_data(index,rgb)[:3]

    def frame_data(self, index, rgb=False):
        scene, camera, origin, document = self._inspect_document(index)
        require(origin == self.rows[index], f'changed scene, camera or asset at pose {index}')
        if rgb:
            origin = dict(origin, resources=None)
        return scene, camera, origin, document, None

    def verify(self):
        for index in range(len(self.paths)):
            self.frame(index)
