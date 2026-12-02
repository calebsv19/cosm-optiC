"""Drive the same native Preview Range session through the public stdio catalog."""

import json
from pathlib import Path
import subprocess
import sys
import time

repo = Path(__file__).resolve().parents[2]
scene = Path(sys.argv[1])
with subprocess.Popen([sys.executable, "-B", str(repo / "tools/scene_editor_mcp.py"),
                       "--scene", str(scene)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                      text=True) as bridge:
    counter = 0

    def rpc(method, params=None):
        global counter
        counter += 1
        bridge.stdin.write(json.dumps(dict(jsonrpc="2.0", id=counter, method=method, params=params or {})) + "\n")
        bridge.stdin.flush()
        while True:
            response = json.loads(bridge.stdout.readline())
            if response.get("id") == counter:
                assert "error" not in response, response
                return response["result"]

    def call(tool, args=None, ok=True):
        reply = rpc("tools/call", dict(name=tool, arguments=args or {}))
        assert reply["isError"] is not ok, reply
        if ok:
            return json.loads(reply["content"][0]["text"])

    def preview(tool, ok=True, **settings):
        params = settings if tool == "status" else dict(expected_revision=revision, **settings)
        response = call("preview_" + tool, params, ok)
        return response["preview"] if ok else None

    def wait(state="completed"):
        until = time.monotonic() + 40
        while time.monotonic() < until:
            reply = preview("status")
            if reply["state"] not in {"running", "canceling"}:
                assert reply["state"] == state, reply
                return reply
            time.sleep(.05)
        raise TimeoutError(reply)

    rpc("initialize", {"protocolVersion": "2025-06-18"})
    revision = call("scene_read")["revision"]
    saved = scene.read_bytes()
    options = call("render_read")["render"]
    if "--optics" in sys.argv:
        motion = json.loads((scene.parent / "optical-preview-motion.json").read_text())
        optical = json.loads((scene.parent / "optical-preview-ui.json").read_text())
        status = preview("status")
        assert status["review"]["accepted"]["job_id"] == motion["job_id"]
        assert status["optical_review"]["accepted"]["job_id"] == optical["job_id"]
        assert status["plan"]["pins"] == [12, 24, 36]
        settings = dict(frame=24, mode="both", quality="fine", duration="", alignment="saved")
        started = preview("optics_start", plan_id=status["plan"]["plan_id"], options=settings)
        assert started["optical_operation"]
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            progress = preview("status")["progress"] or {}
            if progress.get("phase") == "rendering optical stills":
                break
            time.sleep(.02)
        else:
            raise TimeoutError("Optical still never began")
        preview("cancel", operation_id=started["operation_id"])
        canceled = wait("canceled")
        assert canceled["optical_review"]["accepted"]["job_id"] == optical["job_id"]
        assert canceled["optical_review"]["candidate"] is None
        preview("optics_start", plan_id=status["plan"]["plan_id"], options=settings)
        result = wait()["optical_review"]["candidate"]
        receipt = json.loads(Path(result["receipt"]).read_text())
        assert [row["quality"] for row in receipt["rows"]] == ["quick", "fine", "quick"]
        assert [row["frame"] for row in receipt["rows"]] == [12, 24, 36]
        preview("optics_results", job_id=result["job_id"])
        assert wait()["result"] == result
        preview("optics_accept", job_id=result["job_id"])
        accepted = wait()
        assert accepted["optical_review"]["accepted"]["job_id"] == result["job_id"]
        assert accepted["review"]["accepted"]["job_id"] == motion["job_id"]
        assert not Path(optical["image"]).exists()
        clip = json.loads((scene.parent / "transition-preview-ui.json").read_text())
        preview("transition_results", job_id=clip["job_id"])
        assert wait()["result"] == clip
        assert (clip["first"], clip["last"], clip["frame_count"]) == (22, 26, 5)
        preview("final_check", options={"mode":"physical", "width":512, "height":288,
                                         "strata":24, "spp":4, "duration":"1/24"})
        assert "duration differs" in wait("failed")["diagnostic"]
        preview("final_check", options={"mode":"physical", "width":512, "height":288,
                                         "strata":24, "spp":4, "duration":"1/48"})
        final = wait()["result"]
        assert final["first"] == 10 and final["last"] == 38
        assert final["accepted"]["motion"]["job_id"] == motion["job_id"]
        assert final["accepted"]["optics"]["job_id"] == result["job_id"]
        assert final["shots"][0]["camera_id"] == "camera/main"
        assert call("render_read")["render"] == options
        assert call("scene_read")["revision"] == revision and scene.read_bytes() == saved
        print("Optical Preview MCP refinement, transition readback, final plan and drift refusal: PASS")
        sys.exit(0)

    native = json.loads((scene.parent / "preview-ui-plan.json").read_text())
    ui_candidate = json.loads((scene.parent / "preview-ui-candidate.json").read_text())
    assert preview("status")["review"]["accepted"]["job_id"] == ui_candidate["job_id"]
    fields = dict(first=11, last=18, pins=[12], step=3, width=256, height=144, ambient=.65)
    preview("plan", **fields)
    plan = wait()["plan"]
    assert native == plan, (native, plan)
    cli = json.loads(subprocess.check_output([sys.executable, "-B", str(repo / "tools/animation_preview.py"),
                       "plan", "--scene", str(scene), "--first", "11", "--last", "18", "--pin", "12", "--ambient", ".65"]))
    sys.path.insert(0, str(repo / "tools"))
    from shutter_sequence import value_digest
    assert value_digest(cli) == plan["plan_id"]
    preview("start", ok=False, plan_id="0" * 64)
    started = preview("start", plan_id=plan["plan_id"])
    preview("cancel", ok=False, operation_id=started["operation_id"] + 1)
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        progress = preview("status")["progress"] or {}
        if progress.get("phase") == "rendering":
            assert progress["total"] == 7
            break
        time.sleep(.02)
    else:
        raise TimeoutError("Native preview frame never began")
    preview("cancel", operation_id=started["operation_id"])
    assert wait("canceled")["review"]["accepted"]["job_id"] == ui_candidate["job_id"]
    preview("start", plan_id=plan["plan_id"])
    rendered = wait()
    candidate = rendered["review"]["candidate"]
    assert candidate["plan_sha256"] == plan["plan_id"]
    preview("results", job_id=candidate["job_id"])
    assert wait()["result"] == candidate
    movie = Path(candidate["video"])
    assert {p.name for p in movie.parent.iterdir()} == {"preview.json", "preview.mp4"}
    preview("discard", job_id=candidate["job_id"])
    assert wait()["review"]["candidate"] is None
    assert not movie.parent.exists()
    kept_id = ui_candidate["job_id"]
    preview("storage", kind="motion", operation="keep", job_id=kept_id)
    assert wait()["result"]["kept"]
    preview("storage", kind="motion", operation="prune-plan", job_id=kept_id)
    assert not wait()["result"]["can_prune"]
    preview("storage", kind="motion", operation="prune", job_id=kept_id)
    assert "kept" in wait("failed")["diagnostic"]
    preview("storage", kind="motion", operation="unkeep", job_id=kept_id)
    assert not wait()["result"]["kept"]
    preview("storage_inventory", kind="motion")
    storage = wait()["result"]
    assert storage["jobs"][0]["job_id"] == kept_id and storage["jobs"][0]["can_prune"]
    assert call("scene_read")["revision"] == revision
    assert scene.read_bytes() == saved
    assert call("render_read")["render"] == options
print("Preview Range MCP: CLI/UI/MCP plan parity, operation guard, cancel and discard PASS")
