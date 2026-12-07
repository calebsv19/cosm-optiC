"""Run from the solid-graph native harness after a shared inspector edit."""
import json
from pathlib import Path
import subprocess
import sys

scene = Path(sys.argv[1])
root = Path(__file__).resolve().parents[2]
objects = json.loads(scene.read_text())["objects"]
first, second = [obj["object_id"] for obj in objects]

with subprocess.Popen([sys.executable, "-B", str(root / "tools/scene_editor_mcp.py"), "--scene", str(scene)],
                      stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as server:
    seq = 0

    def rpc(method, params):
        global seq
        seq += 1
        server.stdin.write(json.dumps(dict(jsonrpc="2.0", id=seq, method=method, params=params)) + "\n")
        server.stdin.flush()
        reply = json.loads(server.stdout.readline())
        assert "error" not in reply, reply
        return reply["result"]

    def call(name, args=None, ok=True):
        result = rpc("tools/call", dict(name=name, arguments=args or {}))
        assert result["isError"] != ok, result
        return json.loads(result["content"][0]["text"]) if ok else None

    def revision():
        return call("scene_read")["revision"]

    def read(obj):
        return call("material_solid_graph_read", {"object_id": obj})["solid_graph"]

    def mutate(name, ok=True, **args):
        return call(name, dict(expected_revision=revision(), **args), ok)

    rpc("initialize", dict(protocolVersion="2025-06-18", capabilities={}, clientInfo=dict(name="solid-proof", version="1")))
    catalog = call("material_solid_catalog")["catalog"]
    assert any(n["kind"] == "smoothstep" and n["controls"][0]["less_than"] == "maximum" for n in catalog["nodes"])
    shared = read(first)
    assert shared == read(second)
    assert shared["graph"]["nodes"][3]["parameters"]["minimum"] == .27
    mutate("scene_undo")
    assert read(first)["graph"]["nodes"][3]["parameters"]["minimum"] == .52
    mutate("scene_redo")
    assert read(first) == shared
    def change_control(operation, ok=True):
        mutate("material_solid_graph_edit", ok, object_id=first, scope="object",
               graph_digest=read(first)["graph_digest"], operation=operation)

    change_control(dict(op="publish_control", definition=dict(id="coverage", label="Coverage",
                   node_id="snowline", parameter="minimum", minimum=0, maximum=0.5, default=0.27)))
    assert read(first)["controls"] == [dict(id="coverage",label="Coverage",type="number",
                                           minimum=0,maximum=.5,default=.27,value=.27)]
    change_control(dict(op="set_control", control_id="coverage", value="0.4"))
    assert read(first)["controls"][0]["value"] == .4
    assert read(first)["graph"]["nodes"][3]["parameters"]["minimum"] == .4
    rev = revision()
    change_control(dict(op="set_control", control_id="coverage", value="0.8"), False)
    assert revision() == rev and read(second) == shared
    change_control(dict(op="set_controls", values={"coverage": .46}))
    assert read(first)["graph"]["nodes"][3]["parameters"]["minimum"] == .46
    mutate("scene_undo")
    mutate("scene_undo")
    mutate("scene_undo")
    assert read(first) == shared
    edit = dict(object_id=first, scope="scene_shared", graph_digest=shared["graph_digest"],
                operation=dict(op="set_parameter", node_id="snowline", parameter="minimum", value="0.08"))
    mutate("object_set_flag", object_id=second, flag="locked", value=True)
    rev = revision()
    mutate("material_solid_graph_edit", False, **edit)
    assert revision() == rev and read(first) == shared
    mutate("scene_undo")
    edit["scope"] = "object"
    mutate("material_solid_graph_edit", **edit)
    local = read(first)
    assert local["scope"] == "object" and local["graph"]["nodes"][3]["parameters"]["minimum"] == .08
    assert read(second) == shared
    rev = revision()
    mutate("material_solid_graph_edit", False, **edit)
    assert revision() == rev
    mutate("scene_undo")
    assert read(first) == read(second) == shared
    mutate("scene_redo")
    assert read(first) == local and read(second) == shared
    # Topology and layer routing use the same history and per-instance ownership.
    for operation in [
        dict(op="add_node", node_id="low_snow", kind="invert", a="snowline"),
        dict(op="connect", node_id="low_snow", input="a", source="slope"),
        dict(op="set_layer_weight", material_id="snow_material", source="low_snow"),
    ]:
        mutate("material_solid_graph_edit", object_id=first, scope="object",
               graph_digest=read(first)["graph_digest"], operation=operation)
    wired = read(first)
    assert wired["graph"]["nodes"][-1]["inputs"]["a"] == "slope"
    assert wired["graph"]["layers"][1]["weight_node_id"] == "low_snow" and read(second) == shared
    rev = revision()
    mutate("material_solid_graph_edit", False, object_id=first, scope="object",
           graph_digest=wired["graph_digest"], operation=dict(op="connect", node_id="low_snow", input="a", source="low_snow"))
    assert revision() == rev
    for _ in range(3):
        mutate("scene_undo")
    assert read(first) == local
    mutate("scene_save")
