#!/usr/bin/env python3
"""Focused PSG-15 graph authoring, determinism, and undo flow."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path


def run(command: list[str], expect_ok: bool = True) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(command, text=True, capture_output=True,
                            check=False)
    if expect_ok and result.returncode:
        raise AssertionError(
            f"command failed: {' '.join(command)}\n"
            f"{result.stdout}{result.stderr}")
    if not expect_ok and not result.returncode:
        raise AssertionError(f"command unexpectedly passed: {' '.join(command)}")
    return result


def receipt(command: list[str]) -> dict:
    return json.loads(run(command).stdout.splitlines()[0])


def check_published_controls(tool: str, graph: Path, digest: str) -> None:
    source = graph.read_bytes()
    definition = graph.with_suffix(".control.json")
    values = graph.with_suffix(".values.json")
    def edit(command, *args, ok=True):
        return run([tool, command, "--graph", str(graph), "--expected-digest", digest, *args], expect_ok=ok)
    for param, key, initial in (("minimum", "low", .52), ("maximum", "high", .72)):
        definition.write_text(json.dumps(dict(id=key, label=key.title(), node_id="snowline",
                                             parameter=param, minimum=0, maximum=1, default=initial)))
        digest = json.loads(edit("expose", "--definition", str(definition)).stdout)["graph_digest_sha256"]
    before = graph.read_bytes()
    edit("expose", "--definition", str(definition), ok=False)
    for bad in ({"unknown": .5}, {"low": "0.5"}, {"low": .95}, {"low": -1}, {"low": .4, "high": 2}):
        values.write_text(json.dumps(bad))
        edit("set-controls", "--values", str(values), ok=False)
        assert graph.read_bytes() == before
    # The lower edge temporarily exceeds the old upper edge if applied sequentially.
    resulting = []
    for assignment in ({"low": .81, "high": .95}, {"high": .95, "low": .81}):
        graph.write_bytes(before)
        values.write_text(json.dumps(assignment))
        resulting.append(json.loads(edit("set-controls", "--values", str(values)).stdout)["graph_digest_sha256"])
    assert resulting[0] == resulting[1] and resulting[0] != digest
    graph.write_bytes(source)


def check_catalog_edits(tool: str, graph: Path, snapshot: Path, original: str) -> None:
    catalog = receipt([tool, "catalog"])
    kinds = {node["kind"]: node for node in catalog["nodes"]}
    assert len(kinds) == len(catalog["nodes"]) == 23
    assert kinds["noise"]["parameters"] == ["scale", "offset", "seed"]
    assert kinds["multiply"]["inputs"] == ["a", "b"]
    assert kinds["smoothstep"]["inputs"] == ["a"]
    assert kinds["height"]["inputs"] == []
    guard = original

    def edit(op: str, *options: str) -> None:
        nonlocal guard
        guard = receipt([tool, op, "--graph", str(graph), "--expected-digest",
                         guard, *options])["graph_digest_sha256"]

    def reject(op: str, *options: str, expected: str | None = None) -> None:
        before = graph.read_bytes(), snapshot.read_bytes()
        error = run([tool, op, "--graph", str(graph), "--expected-digest",
                     expected or guard, "--snapshot", str(snapshot), *options], expect_ok=False)
        assert json.loads(error.stderr)["status"] == "error"
        assert (graph.read_bytes(), snapshot.read_bytes()) == before

    # Construct every advertised kind using its own required sockets.
    for kind, definition in kinds.items():
        options = []
        for port in definition["inputs"]:
            options.extend(["--input-" + port, "height"])
        if "region_kind" in definition["parameters"]:
            options.extend(["--region-kind", "cut" if kind == "region" else "upper"])
        edit("add-node", "--node", "test_" + kind, "--kind", kind, *options)
    edit("set", "--node", "test_noise", "--parameter", "seed", "--value", "-23")
    edit("set", "--node", "test_named_selector", "--parameter", "region_kind", "--value", 'seam"A')
    edit("set-layer-weight", "--material-id", "snow_material", "--source", "test_multiply")
    rows = [json.loads(line) for line in run([tool, "inspect", "--graph", str(graph)]).stdout.splitlines()]
    nodes = {row["node_id"]: row for row in rows if "node_id" in row}
    assert nodes["test_noise"]["seed"] == -23
    assert nodes["test_named_selector"]["region_kind"] == 'seam"A'
    assert rows[-1]["weight_node_id"] == "test_multiply"
    reject("add-node", "--node", "missing", "--kind", "multiply", "--input-a", "height")
    reject("add-node", "--node", "unknown", "--kind", "invert", "--input-a", "absent")
    reject("add-node", "--node", "x" * 64, "--kind", "height")
    reject("add-node", "--node", "extra", "--kind", "height", "--input-b", "slope")
    reject("connect", "--node", "height", "--input", "b", "--source", "slope")
    reject("connect", "--node", "snow_mask", "--input", "a", "--source", "snow_mask")
    reject("set", "--node", "height", "--parameter", "scale", "--value", "2")
    reject("set", "--node", "test_noise", "--parameter", "seed", "--value", "1.5")
    reject("set-layer-weight", "--material-id", "missing_material", "--source", "slope")
    reject("set-layer-weight", "--material-id", "snow_material", "--source", "absent")
    reject("set-layer-weight", "--material-id", "snow_material", "--source", "slope", expected=original)
    # All workers submit the same guard but different edits. Only one may publish.
    commands = [[tool, "set", "--graph", str(graph), "--expected-digest", guard,
                 "--node", "test_constant", "--parameter", "value", "--value", str(i / 10)]
                for i in range(1, 9)]
    workers = [subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
               for cmd in commands]
    winners = []
    for worker in workers:
        out, err = worker.communicate()
        if worker.returncode == 0:
            winners.append(json.loads(out)["graph_digest_sha256"])
        else:
            assert json.loads(err)["field"] == "expected_base_digest"
    assert len(winners) == 1
    guard = winners[0]
    edit("restore", "--snapshot", str(snapshot))
    assert guard == original


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_procedural_solid_psg15_flow.py GRAPH_TOOL")
    tool = str(Path(sys.argv[1]).resolve())
    binding_digest = "a" * 64
    with tempfile.TemporaryDirectory(prefix="psg15_flow_") as temporary:
        root = Path(temporary)
        graph = root / "graph.json"
        snapshot = root / "snapshot.json"
        initialized = receipt([
            tool, "init", "--template", "snow_accumulation",
            "--graph-id", "snow_test", "--binding-id", "binding_test",
            "--binding-digest", binding_digest, "--output", str(graph)])
        inspected = receipt([tool, "inspect", "--graph", str(graph)])
        assert initialized["graph_digest_sha256"] == (
            inspected["graph_digest_sha256"])
        added = receipt([
            tool, "add-node", "--graph", str(graph), "--expected-digest",
            initialized["graph_digest_sha256"], "--node", "agent_bias",
            "--kind", "constant", "--snapshot", str(snapshot)])
        assert added["node_count"] == initialized["node_count"] + 1
        edited = receipt([
            tool, "set", "--graph", str(graph), "--expected-digest",
            added["graph_digest_sha256"], "--node", "agent_bias",
            "--parameter", "value", "--value", "0.35"])
        assert edited["graph_digest_sha256"] != added["graph_digest_sha256"]
        connected = receipt([
            tool, "connect", "--graph", str(graph), "--expected-digest",
            edited["graph_digest_sha256"], "--node", "snow_mask",
            "--input", "b", "--source", "agent_bias"])
        compiled = receipt([tool, "compile", "--graph", str(graph)])
        assert compiled["graph_digest_sha256"] == (
            connected["graph_digest_sha256"])
        stale = run([
            tool, "set", "--graph", str(graph), "--expected-digest",
            initialized["graph_digest_sha256"], "--node", "agent_bias",
            "--parameter", "value", "--value", "0.4"], expect_ok=False)
        assert "stale_base" not in stale.stdout or stale.returncode != 0
        restored = receipt([
            tool, "restore", "--graph", str(graph), "--snapshot",
            str(snapshot), "--expected-digest",
            connected["graph_digest_sha256"]])
        assert restored["graph_digest_sha256"] == (
            initialized["graph_digest_sha256"])
        # Freeze the original writer's digests, including a previously accepted
        # connection to an inactive socket. A newer writer can still reopen it.
        legacy = root / "legacy.json"
        result = receipt([tool, "init", "--template", "snow_accumulation", "--graph-id", "snow",
                          "--binding-id", "test", "--binding-digest", binding_digest, "--output", str(legacy)])
        assert result["graph_digest_sha256"] == "d64e662ca45a48bb6b2de36127c492d76b22ed4331bd7d333d96329ef1ea2afe"
        document = json.loads(legacy.read_text())
        height = next(node for node in document["nodes"] if node["node_id"] == "height")
        height["inputs"]["b"] = "slope"
        legacy.write_text(json.dumps(document))
        result = receipt([tool, "compile", "--graph", str(legacy)])
        assert result["graph_digest_sha256"] == "882ef29bbc7b3129004fa725697d4715b5c14b16b0d4a7ca7f1f899e7ee1bb70"

        check_published_controls(tool, graph, initialized["graph_digest_sha256"])
        check_catalog_edits(tool, graph, snapshot, initialized["graph_digest_sha256"])
        repeat = root / "repeat.json"
        repeated = receipt([
            tool, "init", "--template", "snow_accumulation",
            "--graph-id", "snow_test", "--binding-id", "binding_test",
            "--binding-digest", binding_digest, "--output", str(repeat)])
        assert repeated["graph_digest_sha256"] == (
            initialized["graph_digest_sha256"])
        cycle = run([
            tool, "connect", "--graph", str(repeat), "--expected-digest",
            repeated["graph_digest_sha256"], "--node", "snow_mask",
            "--input", "a", "--source", "snow_mask"], expect_ok=False)
        assert cycle.returncode != 0
    print("PSG-15 focused agent flow passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
