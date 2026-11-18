"""Run the real stdio MCP bridge against the native shutter acceptance session."""
import json
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
scene = Path(sys.argv[1]).resolve()
with subprocess.Popen([sys.executable, "-B", str(ROOT/"tools/scene_editor_mcp.py"),
                       "--scene", str(scene)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                      text=True) as bridge:
    sequence = 0

    def rpc(method, params):
        global sequence
        sequence += 1
        bridge.stdin.write(json.dumps(dict(jsonrpc="2.0", id=sequence, method=method, params=params))+"\n")
        bridge.stdin.flush()
        while True:
            result = json.loads(bridge.stdout.readline())
            if result.get("id") == sequence:
                return result["result"]

    def call(tool, args=None, ok=True):
        reply = rpc("tools/call", dict(name=tool, arguments=args or {}))
        assert reply["isError"] is not ok, reply
        return json.loads(reply["content"][0]["text"]) if ok else reply

    def start(tool, request_id, settings=None, ok=True):
        args = dict(request_id=request_id, expected_revision=revision, width=32, height=20, frame=24)
        if settings is not None:
            args["shutter"] = settings
        return call(tool, args, ok)

    def wait(job_id, state="completed"):
        deadline = time.monotonic()+30
        while time.monotonic() < deadline:
            result = call("render_results", dict(job_id=job_id))["render"]
            if result["state"] not in ("preparing","rendering","canceling"):
                assert result["state"] == state, result
                assert result["artifact_integrity"] == (state=="completed"), result
                return result
            time.sleep(.03)
        raise TimeoutError(job_id)

    rpc("initialize", dict(protocolVersion="2025-06-18",capabilities={},clientInfo=dict(name="shutter-test",version="1")))
    revision = call("scene_read")["revision"]
    original = scene.read_bytes()
    defaults = call("render_shutter_read")["shutter"]
    assert defaults["mode"] == "physical" and defaults["alignment"] == "open"
    assert defaults["duration_s"] == dict(numerator=1,denominator=12), defaults
    ui = wait((scene.parent/"ui-id.txt").read_text().strip())
    start("render_shutter_start", "shutter-default")
    mcp = wait("shutter-default")
    assert ui["image_sha256"] == mcp["image_sha256"]
    held = dict(defaults, mode="held_world", held_simulation_time_s=dict(numerator=1,denominator=2))
    start("render_shutter_start_override", "shutter-held", held)
    wait("shutter-held")
    assert call("render_shutter_read")["shutter"] == defaults
    start("render_shutter_start_override", "shutter-off", dict(defaults,mode="off"))
    wait("shutter-off")
    start("render_shutter_start_override", "bad-duration", dict(held,duration_s=dict(numerator=0,denominator=1)), False)
    start("render_shutter_start_override", "bad-reconstruction", dict(held,rigid_subtick=True), False)
    start("render_shutter_start", "shutter-default", ok=False)
    call("render_shutter_start_override",dict(request_id="shutter-cancel",expected_revision=revision,
         width=200,height=160,frame=24,shutter=dict(defaults,camera_spp_per_stratum=200,time_strata=12)))
    call("render_cancel",dict(expected_revision=revision,job_id="shutter-cancel"))
    wait("shutter-cancel","canceled")
    film=Path(mcp["image_path"]+".components.npy")
    data=film.read_bytes()
    film.write_bytes(data[:-1])
    assert not call("render_results",dict(job_id="shutter-default"))["render"]["artifact_integrity"]
    film.write_bytes(data)
    assert wait("shutter-default")["artifact_integrity"]
    assert scene.read_bytes()==original and call("scene_read")["revision"]==revision
    bridge.stdin.close()
    assert bridge.wait(timeout=5)==0
print("Shutter MCP defaults, overrides, Off, cancellation and film readback passed")
