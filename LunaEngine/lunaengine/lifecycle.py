"""Execute one explicitly approved source snapshot in a dedicated worker."""

import ast
import hashlib
import logging
from logging.handlers import RotatingFileHandler
import os
from pathlib import Path
import sys
from types import MappingProxyType, ModuleType

from base_plugin import BasePlugin

from .discovery import _read_source
from .metadata import parse_metadata, version_status


class RecordFormatter(logging.Formatter):
    def format(self, record: logging.LogRecord) -> str:
        text = super().format(record).encode("utf-8", errors="replace")
        return text[:4096].decode("utf-8", errors="ignore")


def plugin_logger(directory: Path, plugin_id: str) -> logging.Logger:
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    handler = RotatingFileHandler(
        directory / f"plugin-{plugin_id}.log", maxBytes=65536, backupCount=1, encoding="utf-8",
    )
    handler.setFormatter(RecordFormatter("%(asctime)s %(levelname)s %(name)s %(message)s"))
    logger = logging.getLogger(f"plugin.{plugin_id}")
    logger.setLevel(logging.DEBUG)
    logger.propagate = False
    logger.addHandler(handler)
    return logger


class AdmissionError(ValueError):
    """A stable rejection code for the native host."""


def approved_source(path: Path, digest: str) -> tuple[bytes, dict]:
    if path.suffix.lower() not in (".py", ".plugin"):
        raise AdmissionError("UNSUPPORTED_FORMAT")
    source = _read_source(path)
    if hashlib.sha256(source).hexdigest() != digest:
        raise AdmissionError("DIGEST_MISMATCH")
    metadata = parse_metadata(source)
    check_target(metadata)
    return source, metadata


def check_target(metadata: dict) -> None:
    status = version_status(metadata)
    if (status == "out-of-range" or metadata.get("__platform__") == "exteragram"
            or (status == "unverified" and ("__app_version__" in metadata or "__sdk_version__" in metadata))):
        raise AdmissionError("INCOMPATIBLE_TARGET")
    if set(metadata.get("__permissions__", [])) - {"ui.deleted_text_view", "chat.commands"} or metadata.get("__requirements__"):
        raise AdmissionError("UNAVAILABLE_REQUIREMENTS")


def instantiate(source: bytes, path: Path, metadata: dict, logger: logging.Logger) -> BasePlugin:
    tree = ast.parse(source.decode("utf-8-sig"), filename=str(path))
    tree.body = [
        node for node in tree.body if not (
            isinstance(node, ast.Assign) and len(node.targets) == 1
            and isinstance(node.targets[0], ast.Name) and node.targets[0].id == "__name__"
        )
    ]
    module_name = f"_luna_plugin_{metadata['__id__']}"
    module = ModuleType(module_name)
    module.__file__ = str(path)
    sys.modules[module_name] = module
    exec(compile(tree, str(path), "exec", dont_inherit=True), module.__dict__)
    classes = {
        value for value in vars(module).values() if isinstance(value, type)
        and value.__module__ == module_name and issubclass(value, BasePlugin)
    }
    if len(classes) != 1:
        raise ValueError("expected exactly one locally defined BasePlugin subclass")
    plugin_class, = classes
    plugin_class.id = metadata["__id__"]
    plugin_class.name = metadata["__name__"]
    plugin_class.version = metadata["__version__"]
    plugin_class.metadata = MappingProxyType({
        key: tuple(value) if isinstance(value, list) else value for key, value in metadata.items()
    })
    plugin_class.logger = logger
    return plugin_class()


def run(control, replies, path: Path, digest: str, log_directory: Path, *, allow_view=False, allow_commands=False) -> int:
    def report(status: bytes) -> None:
        replies.write(b"LUNA/1 " + status + b"\n")
        replies.flush()

    try:
        source, metadata = approved_source(path, digest)
        wants_view = "ui.deleted_text_view" in metadata.get("__permissions__", [])
        if wants_view != allow_view or ("chat.commands" in metadata.get("__permissions__", [])) != allow_commands:
            raise AdmissionError("UNAVAILABLE_REQUIREMENTS")
    except AdmissionError as error:
        report(str(error).encode("ascii"))
        return 1
    except (ValueError, OSError, RecursionError):
        report(b"REJECTED")
        return 1
    try:
        logger = plugin_logger(log_directory, metadata["__id__"])
    except OSError:
        report(b"LOG_FAILED")
        return 1
    try:
        plugin = instantiate(source, path, metadata, logger)
        plugin._may_request_deleted_view = allow_view
        plugin._deleted_view_requested = False
        plugin.on_plugin_load()
        plugin._may_request_deleted_view = False
    except BaseException:
        logger.exception("Plugin load failed")
        report(b"LOAD_FAILED")
        return 1
    if allow_commands:
        from .chat_commands import serve
        try:
            serve(plugin, metadata, control, report)
        except (OSError, ValueError, KeyError, TypeError):
            report(b"BAD_COMMAND")
            return 1
        invalid_command = False
    else:
        report(b"LOADED_VIEW" if allow_view and plugin._deleted_view_requested else b"LOADED")
        invalid_command = control.read(1)
    try:
        plugin.on_plugin_unload()
    except BaseException:
        logger.exception("Plugin unload failed")
        report(b"UNLOAD_FAILED")
        return 1
    if invalid_command:
        report(b"BAD_COMMAND")
        return 1
    report(b"UNLOADED")
    return 0


def main() -> int:
    allow_view = sys.argv[4:] == ["--allow-deleted-view"]
    allow_commands = sys.argv[4:] == ["--allow-chat-commands"]
    if len(sys.argv) != 4 and not (allow_view or allow_commands):
        return 2
    path, digest, directory = sys.argv[1:4]
    with (os.fdopen(os.dup(0), "rb") as control,
          os.fdopen(os.dup(1), "wb") as replies,
          open(os.devnull, "r+b") as sink):
        for fd in (0, 1, 2):
            os.dup2(sink.fileno(), fd)
        return run(control, replies, Path(path), digest, Path(directory), allow_view=allow_view, allow_commands=allow_commands)


if __name__ == "__main__":
    sys.exit(main())
