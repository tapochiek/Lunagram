# Single-file plugin inspection

Run `python -I -m lunaengine DIRECTORY` after installing the development package. It inventories direct children ending in `.py` or `.plugin` (case-insensitive). Both contain UTF-8 Python source. The checked-in fixture is an input to this tool. Its source imports the public base_plugin module. Inspection does not import that module.

Each JSON record contains the filename and either a diagnostic or metadata, a version status and the SHA-256 of the bytes inspected. All contenders in a case-insensitive ID collision carry an error. Filenames determine display order only. Exit status 0 indicates a completed inventory without file errors, 1 indicates file errors, and 2 indicates a directory or command-line error. A version mismatch is a successful inspection.

## Declarations

Use one plain assignment per recognized field at module scope. String fields accept string literals, list fields accept literal lists of strings. Calls, f-strings and expressions in recognized declarations are rejected. Duplicate declarations, direct chained assignments, annotations and augmented assignments of these fields are rejected. Other code, nested blocks and unknown fields do not contribute metadata. A plugin could later construct arbitrary Python globals. A future installer must bind approvals to the inspected bytes and static manifest. In particular, the display name is read from the AST independently of the interpreter's module identity.

| Fields | Accepted value and meaning |
| --- | --- |
| `__id__` | Required. 2–32 ASCII letters, digits, underscores or hyphens, starting with a letter. |
| `__name__` | Required display name with at least one non-whitespace character. |
| `__version__` | PEP 440 string. Default `1.0`. |
| `__author__`, `__description__` | Unicode text. Markdown remains source text in the inventory. |
| `__icon__`, `__cover__` | Opaque resource references. Inspection performs no path resolution, image decoding or network fetch. |
| `__app_version__`, `__sdk_version__` | Nonempty PEP 440 specifier sets. Multiple constraints can be joined with commas. |
| `__min_version__` | Legacy version string converted to an inclusive lower app bound when the explicit app constraint is absent. |
| `__requirements__` | Up to 32 PEP 508 strings. Inspection checks syntax. Resolving dependencies, evaluating markers on the target host and approving downloads belong to installation. |
| `__category__` | String or up to three strings. The result keeps recognized categories in declaration order. |
| `__platform__` | Lunagram extension selecting the version namespace, currently `lunagram` or `exteragram`. Omission leaves the target unverified. |
| `__permissions__` | Lunagram extension, up to 32 capability names from the vocabulary below. These are requests only. |
| `__website__`, `__repository__`, `__license__` | Lunagram extension strings for display. No link is opened or trusted. |

Categories are `appearance`, `chats`, `media`, `privacy`, `tools`, `integrations`, `fun` and `libraries`. Unknown categories are ignored. The source limit is 256 KiB including a possible UTF-8 BOM. String values permit up to 1,024 UTF-8 bytes each, or 8,192 for the description. The combined declared value limit is 16 KiB. NULs and unpaired surrogates are rejected.

The initial permission vocabulary comprises `messages.read`, `messages.send`, `messages.edit`, `messages.delete`, `history.read`, `account.read`, `users.read`, `media.access`, `ui.modify`, `clipboard.access`, `api.request` and `ui.deleted_text_view`. The last capability enables the account-bound native viewer on explicit approval. Unknown names produce a diagnostic.

Explicit Lunagram targets receive `in-range` or `out-of-range` for their declared app and SDK constraints. The development app version is `0.1.0.dev0` and the LunaAPI version is `0.1.0.dev1`. Comparisons include prereleases. For example, `>=0.1.0` excludes this development build. All other targets return `unverified`. An in-range result describes only the declared version ranges. Source inspection does not test imports or runtime behavior.

## Inspection protocol 1

The parent opens a regular file, verifies its identity, reads a bounded snapshot and gives a fresh isolated-mode Python worker that snapshot on stdin. EOF completes the request. The worker writes one UTF-8-compatible JSON object on stdout and exits. Its envelope contains `protocol: 1` and `result`. Success contains `metadata` and `version_status`. Failure contains an `error` string. The parent validates the envelope and rejects replies over 128 KiB. The worker is trusted inspector code and its output size is bounded by the field limits. The process never imports the candidate or listens on a port.

Inspection rejects links, Windows reparse points and special files. Use a user-controlled directory. Discovery stops at 4,096 directory entries or 128 plugin candidates. At most one inspection worker runs at once per scan. A worker timeout after five seconds kills and reaps the worker and produces a per-file error. A subsequent scan reads the source again. The snapshot hash supports later integrity checks and carries no assertion about the publisher.
