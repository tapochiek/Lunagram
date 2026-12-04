"""Read declarative plugin metadata from UTF-8 source."""

import ast
import re

from packaging.requirements import Requirement
from packaging.specifiers import SpecifierSet
from packaging.version import Version

from . import APP_VERSION, LUNA_API_VERSION, MAX_SOURCE_BYTES


CATEGORIES = {
    "appearance", "chats", "media", "privacy", "tools", "integrations", "fun", "libraries",
}
PERMISSIONS = {
    "messages.read", "messages.send", "messages.edit", "messages.delete", "history.read",
    "chat.commands", "ui.deleted_text_view", "account.read", "users.read", "media.access", "ui.modify", "clipboard.access", "api.request",
}
LIST_FIELDS = {"__commands__", "__category__", "__permissions__", "__requirements__"}
FIELDS = LIST_FIELDS | {
    "__id__", "__name__", "__description__", "__author__", "__version__", "__icon__",
    "__app_version__", "__sdk_version__", "__min_version__", "__cover__", "__website__",
    "__repository__", "__license__", "__platform__",
}


class MetadataError(ValueError):
    """The source or one of its declarations is invalid."""


def _string(node: ast.expr, field: str) -> str:
    if not isinstance(node, ast.Constant) or type(node.value) is not str:
        raise MetadataError(f"{field} requires a literal string")
    value = node.value
    limit = 8192 if field == "__description__" else 1024
    try:
        size = len(value.encode("utf-8"))
    except UnicodeEncodeError as error:
        raise MetadataError(f"{field} contains invalid Unicode") from error
    if size > limit or "\x00" in value:
        raise MetadataError(f"{field} contains invalid or oversized text")
    return value


def _value(node: ast.expr, field: str) -> str | list[str]:
    if field == "__category__" and isinstance(node, ast.Constant):
        return [_string(node, field)]
    if field not in LIST_FIELDS:
        return _string(node, field)
    limit = 3 if field == "__category__" else 32
    if not isinstance(node, ast.List) or len(node.elts) > limit:
        raise MetadataError(f"{field} requires a literal list with at most {limit} items")
    return [_string(item, field) for item in node.elts]


def _validate(fields: dict) -> None:
    if not re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_-]{1,31}", fields.get("__id__", "")):
        raise MetadataError("missing or invalid __id__")
    if not fields.get("__name__", "").strip():
        raise MetadataError("missing or empty __name__")
    commands = fields.get("__commands__", [])
    if bool(commands) != ("chat.commands" in fields.get("__permissions__", [])):
        raise MetadataError("chat.commands requires an explicit command list")
    if len(commands) != len(set(commands)) or any(not re.fullmatch(r"\.[a-z][a-z0-9_]{0,23}", c) for c in commands):
        raise MetadataError("invalid command name")
    fields.setdefault("__version__", "1.0")
    try:
        Version(fields["__version__"])
        if "__min_version__" in fields:
            minimum = Version(fields["__min_version__"])
            fields.setdefault("__app_version__", f">={minimum}")
        for field in ("__app_version__", "__sdk_version__"):
            if field in fields:
                if not fields[field].strip():
                    raise MetadataError(f"{field} requires a version constraint")
                SpecifierSet(fields[field])
    except ValueError as error:
        raise MetadataError("invalid version or version constraint") from error
    for requirement in fields.get("__requirements__", []):
        try:
            Requirement(requirement)
        except ValueError as error:
            raise MetadataError("invalid PEP 508 requirement") from error
    if "__category__" in fields:
        fields["__category__"] = [v for v in fields["__category__"] if v in CATEGORIES]
    if set(fields.get("__permissions__", [])) - PERMISSIONS:
        raise MetadataError("unknown __permissions__ entry")
    if "__platform__" in fields and fields["__platform__"] not in ("lunagram", "exteragram"):
        raise MetadataError("unknown __platform__ target")


def parse_metadata(source: bytes) -> dict:
    if len(source) > MAX_SOURCE_BYTES:
        raise MetadataError("source exceeds size limit")
    try:
        tree = ast.parse(source.decode("utf-8-sig"), feature_version=(3, 11))
    except (UnicodeError, SyntaxError, ValueError, RecursionError) as error:
        raise MetadataError("invalid UTF-8 or Python 3.11 syntax") from error
    fields = {}
    total_bytes = 0
    for statement in tree.body:
        if isinstance(statement, (ast.AnnAssign, ast.AugAssign)):
            if isinstance(statement.target, ast.Name) and statement.target.id in FIELDS:
                raise MetadataError("metadata requires a plain assignment")
        if not isinstance(statement, ast.Assign):
            continue
        if len(statement.targets) != 1 or not isinstance(statement.targets[0], ast.Name):
            for target in statement.targets:
                if any(isinstance(n, ast.Name) and n.id in FIELDS for n in ast.walk(target)):
                    raise MetadataError("metadata requires one named target")
            continue
        field = statement.targets[0].id
        if field not in FIELDS:
            continue
        if field in fields:
            raise MetadataError(f"duplicate declaration of {field}")
        value = _value(statement.value, field)
        items = value if isinstance(value, list) else [value]
        total_bytes += sum(len(item.encode("utf-8")) for item in items)
        if total_bytes > 16384:
            raise MetadataError("declared metadata exceeds 16 KiB")
        fields[field] = value
    _validate(fields)
    return fields


def version_status(fields: dict) -> str:
    if fields.get("__platform__") != "lunagram":
        return "unverified"
    for field, version in (("__app_version__", APP_VERSION), ("__sdk_version__", LUNA_API_VERSION)):
        if field in fields and not SpecifierSet(fields[field]).contains(version, prereleases=True):
            return "out-of-range"
    return "in-range"
