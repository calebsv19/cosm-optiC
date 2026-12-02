"""Own the on-disk state and disposable files of one optiC preview review."""

from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile

from shutter_sequence import json_bytes, read_json, require, sync_dir

SCHEMA = "optic_animation_preview_review_v1"
SLOTS = ("accepted", "candidate", "working", "retiring")
RETENTION_ACTIONS = ("inventory", "keep", "unkeep", "prune-plan", "prune")


def read_state(root, schema=SCHEMA):
    state = read_json(root / "review.json")
    fields = {"schema", *SLOTS}
    require(type(state) is dict and fields <= state.keys() <= fields | {"kept", "archived", "handoffs"} and
            state["schema"] == schema, "invalid preview review or different review kind")
    state = {"kept": [], "archived": [], "handoffs": {}, **state}
    kept, archived, drafts = (state[key] for key in ("kept", "archived", "handoffs"))
    require(type(kept) is list and type(archived) is list and type(drafts) is dict,
            "invalid preview retention state")
    ids = [state[slot] for slot in SLOTS if state[slot] is not None] + archived
    require(all(type(job) is str and re.fullmatch(r"[0-9a-f]{32}", job) for job in ids + kept) and
            len(ids) == len(set(ids)), "invalid preview job identity")
    approved = [state["accepted"], *archived]
    require(len(kept) == len(set(kept)) and all(job in approved for job in kept) and
            all(Path(path).is_absolute() and type(job) is str and job in approved
                for path, job in drafts.items()), "invalid preview retention references")
    return state


def write_state(root, state):
    fd, name = tempfile.mkstemp(prefix=".review-", suffix=".tmp", dir=root)
    path = Path(name)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(json_bytes(state))
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(path, root / "review.json")
        sync_dir(root)
    finally:
        path.unlink(missing_ok=True)


def job_path(root, job):
    return root / f"run-{job}"


def tree_bytes(path):
    size = 0
    for entry in path.rglob("*"):
        info = entry.lstat()
        if stat.S_ISREG(info.st_mode):
            size += info.st_size
    return size


def retire(root, job):
    path = job_path(root, job)
    if os.path.lexists(path):
        require(stat.S_ISDIR(path.lstat().st_mode), "preview retirement target is not a directory")
        size = tree_bytes(path)
        shutil.rmtree(path)
        sync_dir(root)
        return size
    return 0


def recover(root, state):
    # A surviving native child holds the same writer lock. Recovery can run
    # only once all producers touching the interrupted work have exited.
    reclaimed = 0
    for slot in ("retiring", "working"):
        if state[slot]:
            reclaimed += retire(root, state[slot])
            state = change(root, state, **{slot: None})
    removed = False
    for temporary in root.glob(".review-*.tmp"):
        temporary.unlink()
        removed = True
    if removed:
        sync_dir(root)
    return state, reclaimed


def change(root, state, **slots):
    updated = {**state, **slots}
    write_state(root, updated)
    return updated


def handoffs_for(state, job):
    return sorted(path for path, target in state["handoffs"].items() if target == job)


def inventory(root, state):
    rows = []
    for slot, job in [*((slot, state[slot]) for slot in SLOTS),
                      *(("archived", job) for job in state["archived"])]:
        if job is None:
            continue
        path = job_path(root, job)
        size = 0
        if os.path.lexists(path):
            require(stat.S_ISDIR(path.lstat().st_mode), "preview result is not a directory")
            size = tree_bytes(path)
        handoffs = handoffs_for(state, job)
        kept = job in state["kept"]
        rows.append(dict(job_id=job, slot=slot, bytes=size, kept=kept, handoffs=handoffs,
                         can_prune=slot in ("accepted", "archived") and not kept and not handoffs))
    tracked = {job_path(root, row["job_id"]).name for row in rows}
    unknown = sorted(path.name for path in root.iterdir()
                     if path.name not in tracked | {"review.json", ".preview.lock"})
    return {"jobs": rows, "untracked_entries": unknown,
            "retained_bytes": sum(row["bytes"] for row in rows if row["slot"] in ("accepted", "candidate", "archived"))}


def replace_accepted(state, job):
    prior = state["accepted"]
    if prior and (prior in state["kept"] or handoffs_for(state, prior)):
        return dict(accepted=job, candidate=None, archived=[*state["archived"], prior])
    return dict(accepted=job, candidate=None, retiring=prior)


def manage_retention(root, state, action, job):
    row = next((row for row in inventory(root, state)["jobs"] if row["job_id"] == job), None)
    require(row and row["slot"] in ("accepted", "archived"), "expected a retained accepted job ID")
    if action == "prune-plan":
        return {**row, "prune_plan": True}
    if action in ("keep", "unkeep"):
        kept = set(state["kept"])
        if action == "keep":
            kept.add(job)
        else:
            kept.discard(job)
        change(root, state, kept=sorted(kept))
        return {**row, "kept": action == "keep", "can_prune": action == "unkeep" and not row["handoffs"]}
    require(row["can_prune"], "preview is kept or has a final handoff dependency")
    if row["slot"] == "accepted":
        state = change(root, state, accepted=None, retiring=job)
    else:
        state = change(root, state, archived=[item for item in state["archived"] if item != job], retiring=job)
    _, reclaimed = recover(root, state)
    return {"pruned": job, "retired_review_bytes": reclaimed}


@contextmanager
def review_lock(root, *, create=False, schema=SCHEMA, read_only=False):
    require(not root.is_symlink(), "preview review root is a symlink")
    created = False
    if create:
        try:
            root.mkdir(mode=0o700)
            created = True
            sync_dir(root.parent)
        except FileExistsError:
            pass
    require(root.is_dir() and not root.is_symlink(), "preview review directory is missing")
    # An existing directory must already belong to this tool. The lock file
    # is part of the fixed review format and is never replaced.
    if not created:
        require(os.path.lexists(root / "review.json"), "directory does not own a preview review")
    flags = (os.O_RDONLY if read_only else os.O_RDWR) | os.O_NOFOLLOW
    if created:
        flags |= os.O_CREAT | os.O_EXCL
    fd = os.open(root / ".preview.lock", flags, 0o600)
    try:
        require(stat.S_ISREG(os.fstat(fd).st_mode), "invalid preview writer lock")
        try:
            fcntl.flock(fd, (fcntl.LOCK_SH if read_only else fcntl.LOCK_EX) | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise ValueError("preview review has an active writer or reader") from exc
        if created:
            write_state(root, {"schema": schema, **dict.fromkeys(SLOTS)})
        state = read_state(root, schema)
        if read_only:
            yield state, 0, fd
            return
        state, reclaimed = recover(root, state)
        yield state, reclaimed, fd
    finally:
        os.close(fd)
