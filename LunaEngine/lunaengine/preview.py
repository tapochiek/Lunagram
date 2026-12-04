"""Inspect one selected file for the native confirmation dialog."""

import hashlib
import json
from pathlib import Path
import sys
import unicodedata

from .discovery import _read_source
from .lifecycle import AdmissionError, check_target
from .metadata import parse_metadata


def preview(path: Path) -> dict:
    if path.suffix.lower() not in (".py", ".plugin"):
        raise ValueError("unsupported format")
    source = _read_source(path)
    metadata = parse_metadata(source)
    try:
        check_target(metadata)
        rejection = ""
    except AdmissionError as error:
        rejection = str(error)
    return {
        "id": metadata["__id__"],
        "name": "".join(c if unicodedata.category(c)[0] != "C" and c.isprintable() else " "
                        for c in metadata["__name__"])[:120],
        "version": metadata["__version__"],
        "permissions": metadata.get("__permissions__", []),
        "requirements": metadata.get("__requirements__", []),
        **({"commands": metadata["__commands__"]} if "__commands__" in metadata else {}),
        "digest": hashlib.sha256(source).hexdigest(),
        "rejection": rejection,
    }


if __name__ == "__main__":
    try:
        result = preview(Path(sys.argv[1]))
    except (OSError, ValueError, RecursionError):
        sys.exit(1)
    print(json.dumps(result, ensure_ascii=True))
