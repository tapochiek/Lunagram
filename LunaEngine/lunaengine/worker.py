"""One inspection per private pipe. EOF terminates the input frame."""

import json
import sys

from . import MAX_SOURCE_BYTES
from .metadata import MetadataError, parse_metadata, version_status


def main() -> None:
    try:
        metadata = parse_metadata(sys.stdin.buffer.read(MAX_SOURCE_BYTES + 1))
        result = {"metadata": metadata, "version_status": version_status(metadata)}
    except (MetadataError, UnicodeError, RecursionError, MemoryError) as error:
        result = {"error": str(error) or "metadata parser resource limit"}
    print(json.dumps({"protocol": 1, "result": result}, ensure_ascii=True))


if __name__ == "__main__":
    main()
