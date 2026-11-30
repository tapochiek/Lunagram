"""Discover single-file plugins on demand, without importing them."""

import hashlib
import json
import os
from pathlib import Path
import stat
import subprocess
import sys

from . import MAX_SOURCE_BYTES


class InspectionError(ValueError):
    """Inspection could not complete within the configured limits."""


def _is_reparse_point(info: os.stat_result) -> bool:
    return bool(getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)


def _read_source(path: Path) -> bytes:
    before = path.lstat()
    if _is_reparse_point(before) or not stat.S_ISREG(before.st_mode):
        raise InspectionError("expected a regular file")
    if before.st_size > MAX_SOURCE_BYTES:
        raise InspectionError("source exceeds size limit")
    flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_NONBLOCK", 0)
    fd = os.open(path, flags | getattr(os, "O_BINARY", 0))
    with os.fdopen(fd, "rb") as stream:
        opened = os.fstat(stream.fileno())
        if not stat.S_ISREG(opened.st_mode) or not os.path.samestat(before, opened):
            raise InspectionError("source changed while opening")
        source = stream.read(MAX_SOURCE_BYTES + 1)
    if len(source) > MAX_SOURCE_BYTES:
        raise InspectionError("source exceeds size limit")
    return source


def _read_reply(output: bytes) -> dict:
    if len(output) > 128 * 1024:
        raise InspectionError("inspector reply exceeds size limit")
    envelope = json.loads(output)
    if not isinstance(envelope, dict) or envelope.get("protocol") != 1:
        raise InspectionError("unknown inspector protocol")
    result = envelope.get("result")
    if isinstance(result, dict):
        if set(result) == {"error"} and isinstance(result["error"], str):
            return result
        if (set(result) == {"metadata", "version_status"}
                and isinstance(result["metadata"], dict)
                and isinstance(result["metadata"].get("__id__"), str)
                and isinstance(result["metadata"].get("__name__"), str)
                and result["version_status"] in ("unverified", "out-of-range", "in-range")):
            return result
    raise InspectionError("invalid inspector reply")


def inspect_file(path: Path) -> dict:
    try:
        source = _read_source(path)
        worker = subprocess.run(
            [sys.executable, "-I", "-m", "lunaengine.worker"],
            input=source,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            timeout=5,
            check=True,
        )
        reply = _read_reply(worker.stdout)
        if "error" not in reply:
            reply["sha256"] = hashlib.sha256(source).hexdigest()
        return reply
    except InspectionError as error:
        return {"error": str(error)}
    except OSError:
        return {"error": "unable to open source or start inspector"}
    except subprocess.TimeoutExpired:
        return {"error": "inspector timed out"}
    except (subprocess.CalledProcessError, ValueError, RecursionError):
        return {"error": "inspector failed"}


def discover(directory: Path) -> list[dict]:
    root = directory.lstat()
    if _is_reparse_point(root) or not stat.S_ISDIR(root.st_mode):
        raise InspectionError("expected a plugin directory")
    paths = []
    with os.scandir(directory) as entries:
        for index, entry in enumerate(entries):
            if index >= 4096:
                raise InspectionError("directory exceeds 4096 entries")
            path = Path(entry.path)
            if path.suffix.lower() in (".py", ".plugin"):
                paths.append(path)
                if len(paths) > 128:
                    raise InspectionError("directory exceeds 128 plugin candidates")

    records = []
    by_id = {}
    for path in sorted(paths, key=lambda p: (p.name.casefold(), p.name)):
        record = {"file": path.name, **inspect_file(path)}
        records.append(record)
        if "metadata" in record:
            key = record["metadata"]["__id__"].lower()
            by_id.setdefault(key, []).append(record)
    for matches in by_id.values():
        if len(matches) > 1:
            for record in matches:
                record["error"] = "duplicate plugin id"
    return records
