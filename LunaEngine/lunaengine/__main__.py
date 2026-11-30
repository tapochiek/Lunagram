"""Print one JSON inventory for the requested plugin directory."""

import argparse
import json
from pathlib import Path
import sys

from .discovery import InspectionError, discover


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        records = discover(args.directory)
    except (OSError, InspectionError) as error:
        print(f"Cannot inspect directory: {error}", file=sys.stderr)
        return 2
    print(json.dumps(records, indent=2, ensure_ascii=True))
    return int(any("error" in record for record in records))


if __name__ == "__main__":
    sys.exit(main())
