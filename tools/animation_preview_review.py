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


def read_state(root, schema=SCHEMA):
    state = read_json(root / "review.json")
    require(type(state) is dict and set(state) == {"schema", *SLOTS} and
            state["schema"] == schema, "invalid preview review or different review kind")
    ids = [state[slot] for slot in SLOTS if state[slot] is not None]
    require(all(type(job) is str and re.fullmatch(r"[0-9a-f]{32}", job) for job in ids) and
            len(ids) == len(set(ids)), "invalid preview job identity")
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


@contextmanager
def review_lock(root, *, create=False, schema=SCHEMA):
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
    flags = os.O_RDWR | os.O_NOFOLLOW
    if created:
        flags |= os.O_CREAT | os.O_EXCL
    fd = os.open(root / ".preview.lock", flags, 0o600)
    try:
        require(stat.S_ISREG(os.fstat(fd).st_mode), "invalid preview writer lock")
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise ValueError("preview review has an active writer") from exc
        if created:
            write_state(root, {"schema": schema, **dict.fromkeys(SLOTS)})
        state, reclaimed = recover(root, read_state(root, schema))
        yield state, reclaimed, fd
    finally:
        os.close(fd)
