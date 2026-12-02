#!/usr/bin/env python3
"""Native Render-panel, MCP and worker shutter workflow qualification."""
import argparse
import json
import os
import signal
from pathlib import Path
import subprocess

import test_headless_spectral_shutter as still

from shutter_delivery import adopt_inputs, build_delivery, export_inputs, verify_delivery
import shutter_sequence as scheduler
from shutter_sequence import file_digest, fill, frame_name, seal_sequence, verify, write_new


def native_editor(root, binary, cli, scene):
    root.mkdir()
    (root / "config").symlink_to(still.REPO / "config", target_is_directory=True)
    filename = root / "scene.json"
    write_new(filename, scene)
    env = dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(root),
               RAY_TRACING_INPUT_ROOT=str(still.REPO / "config"),
               OPTIC_TEST_SHUTTER_MCP=str(still.REPO / "tests/integration/check_shutter_mcp.py"))
    for mode in ("--shutter-workflow", "--shutter-reopen"):
        with (root / (mode[2:] + ".log")).open("w") as log:
            subprocess.run([str(binary), str(root), str(filename), mode], env=env,
                           stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)
    jobs = root / ".optic-renders"
    for job in ((root / "ui-id.txt").read_text().strip(), "shutter-default", "shutter-held"):
        original = jobs / job
        request = json.loads((original / "request.json").read_text())
        copy = root / ("headless-" + job)
        copy.mkdir()
        write_new(copy / "request.json", request)
        with (copy / "renderer.log").open("w") as log:
            subprocess.run([str(cli),"--shutter-request",str(copy / "request.json"),"--render"],
                           cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=30)
        profile = "capture"
        previous, current = original / profile, copy / profile
        for name in ("still.bmp","still.bmp.components.npy"):
            assert file_digest(previous / name) == file_digest(current / name)
        a = json.loads((previous / "exposure.json").read_text())
        b = json.loads((current / "exposure.json").read_text())
        a.pop("request_sha256")
        b.pop("request_sha256")
        assert a == b
        if job == "shutter-held":
            assert {still.number(sample["simulation_time_s"]) for sample in a["samples"]} == {still.Fraction(1,2)}
            assert len({tuple(sample["prepared"]["origin_m"]) for sample in a["samples"]})==4


def prepare_worker(root, scene, cli, worker_cli=None):
    root.mkdir()
    write_new(root / "source.json", scene)
    template = still.request(strata=4,spp=4)
    template["render"] = {"width":32,"height":20}
    template["scene"]["runtime_scene_path"] = "source.json"
    del template["output"],template["capture"]["timestamp_s"]
    schedule = {"schema":"optic_v3_shutter_sequence_v1","still_template":template,
                "first_frame":24,"frame_count":8,"rate":still.rat(24000,1001)}
    write_new(root / "schedule.json", schedule)
    local = root / "local"
    seal = seal_sequence(local,root/"schedule.json",cli,still.REPO/"config",30)
    export = root / "transfer"
    selected = export_inputs(local,export)["source_seal_sha256"]
    assert selected == seal["seal_sha256"]
    try:
        adopt_inputs(export,root/"wrong-source",cli,"0"*64,file_digest(cli),30)
    except ValueError as exc:
        assert "selected source seal" in str(exc) and not (root/"wrong-source").exists()
    else:
        raise AssertionError("worker accepted a different source seal")
    if worker_cli:
        try:
            adopt_inputs(export,root/"bare-worker",worker_cli,selected,file_digest(worker_cli),30)
        except ValueError as exc:
            assert "worker lacks the shutter capture capability" in str(exc), exc
            assert not (root / "bare-worker").exists()
        else:
            raise AssertionError("bare worker admitted a shutter task")
    # A worker must ignore stale attempt directories and keep prior frame bytes.
    result = exercise_worker(root,cli,export,selected)
    return {"source_seal_sha256":selected,**result}


def exercise_worker(root, cli, export, selected):
    adopted = root / "worker"
    admission = adopt_inputs(export,adopted,cli,selected,file_digest(cli),30)
    first = fill(adopted,cli,[31,24],30)
    assert first["completed"] == [24,31]
    snapshots = {i:file_digest(adopted/"frames"/frame_name(i)/"frame.json") for i in first["completed"]}
    # Kill the real scheduler between native completion and frame publication.
    # The renderer writes the complete terminal attempt, then the scheduler dies
    # while the generation lock is still held and the frame is still private.
    child = os.fork()
    if child == 0:
        render_native = scheduler.native

        def die_after_render(*args, **kwargs):
            render_native(*args, **kwargs)
            os.kill(os.getpid(), signal.SIGKILL)

        scheduler.native = die_after_render
        fill(adopted,cli,[29],30)
        os._exit(1)
    _, status = os.waitpid(child, 0)
    assert os.WIFSIGNALED(status) and os.WTERMSIG(status) == signal.SIGKILL
    [interrupted] = (adopted / "attempts").glob(f"{frame_name(29)}-*")
    attempt_receipt = interrupted / "output/exposure.json"
    attempt_digest = file_digest(attempt_receipt)
    assert verify(adopted)["completed"] == [24,31]

    try:
        build_delivery(adopted,root/"incomplete.tar.gz","ffmpeg","ffprobe")
    except ValueError as exc:
        assert "missing indexed photographs" in str(exc)
    else:
        raise AssertionError("delivery admitted gaps")
    rest = fill(adopted,cli,[29,25,31,30,26,28,27,24],30)
    assert rest["completed"] == list(range(24,32)) and rest["reused"] == [31,24]
    assert all(file_digest(adopted/"frames"/frame_name(i)/"frame.json") == digest for i,digest in snapshots.items())
    assert verify(adopted)["missing"] == []
    assert file_digest(attempt_receipt) == attempt_digest
    receipt = build_delivery(adopted,root/"delivery.tar.gz","ffmpeg","ffprobe")
    archive = root/"delivery.tar.gz"
    assert verify_delivery(archive,receipt["archive_sha256"])["indices"] == list(range(24,32))
    try:
        verify_delivery(archive,"0"*64)
    except ValueError as exc:
        assert "checksum differs" in str(exc)
    else:
        raise AssertionError("readback accepted a different archive identity")
    return {"admission":admission,"archive":receipt,"exact_sparse_continuation":True,"interrupted_attempt_preserved":True}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-root",type=Path,required=True)
    parser.add_argument("--cli",type=Path,required=True)
    parser.add_argument("--editor",type=Path)
    parser.add_argument("--bare-worker",type=Path)
    args=parser.parse_args()
    root=args.output_root.resolve()
    root.mkdir()
    scene=still.scene(object_speed=.9,camera_speed=.6)
    if args.editor:
        native_editor(root/"native",args.editor.resolve(),args.cli.resolve(),scene)
    result=prepare_worker(root/"delivery",scene,args.cli.resolve(),
                          args.bare_worker.resolve() if args.bare_worker else None)
    write_new(root/"verification.json",result)
    print(json.dumps(result,indent=2))


if __name__=="__main__":
    main()
