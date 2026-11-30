import hashlib
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from lunaengine.lifecycle import plugin_logger


PREAMBLE = """from base_plugin import BasePlugin
__id__ = "sample"
__name__ = "A friendly display name"
"""
EXAMPLE = Path(__file__).parent / "fixtures" / "hello_world.plugin"
HOST = os.environ.get("LUNA_LIFECYCLE_HOST")


class WorkerTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.path = self.root / "sample.plugin"

    def run_worker(self, source, *, digest=None, command=b""):
        self.path.write_text(source, encoding="utf-8")
        digest = digest or hashlib.sha256(self.path.read_bytes()).hexdigest()
        return subprocess.run(
            [sys.executable, "-I", "-m", "lunaengine.lifecycle", self.path, digest, self.root],
            input=command, capture_output=True, timeout=8,
        )

    def test_metadata_and_module_identity(self):
        result = self.run_worker(PREAMBLE + '''
from dataclasses import dataclass
@dataclass
class Record:
    text: str

class Sample(BasePlugin):
    def __init__(self):
        assert self.id == "sample" and self.version == "1.0"
        assert self.name == self.metadata["__name__"]
        assert self.name != __name__ == type(self).__module__
        assert self.create_settings() == []
    def on_plugin_load(self):
        print("ordinary stdout")
        import os
        os.write(1, b"native stdout")
        self.log(Record("loaded").text)
    def on_plugin_unload(self):
        self.logger.info("finished %s", self.id)
''')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(), [b"LUNA/1 LOADED", b"LUNA/1 UNLOADED"])
        log = (self.root / "plugin-sample.log").read_text(encoding="utf-8")
        self.assertIn("INFO plugin.sample loaded", log)
        self.assertIn("finished sample", log)

    def test_rejection_precedes_execution(self):
        marker = self.root / "ran"
        source = PREAMBLE + f'from pathlib import Path\nPath({str(marker)!r}).touch()\n'
        for declaration, digest, expected in (
            ("", "0" * 64, "DIGEST_MISMATCH"),
            ('__permissions__=["messages.read"]', None, "UNAVAILABLE_REQUIREMENTS"),
            ('__requirements__=["packaging"]', None, "UNAVAILABLE_REQUIREMENTS"),
            ('__platform__="lunagram"\n__sdk_version__=">=1"', None, "INCOMPATIBLE_TARGET"),
            ('__min_version__="11.0"', None, "INCOMPATIBLE_TARGET"),
            ('__version__=None', None, "REJECTED"),
        ):
            with self.subTest(expected=expected, declaration=declaration):
                result = self.run_worker(source + declaration, digest=digest)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(result.stdout.strip(), f"LUNA/1 {expected}".encode())
                self.assertFalse(marker.exists())

    def test_import_constructor_and_callback_errors(self):
        for body, message, status in (
            ('raise ValueError("import failed")', "import failed", "LOAD_FAILED"),
            ("class A(BasePlugin): pass\nclass B(BasePlugin): pass", "one locally defined", "LOAD_FAILED"),
            ('class A(BasePlugin):\n def __init__(self): raise KeyError("constructor")',
             "constructor", "LOAD_FAILED"),
            ('class A(BasePlugin):\n def on_plugin_load(self): raise SystemExit(42)', "42", "LOAD_FAILED"),
            ('class A(BasePlugin):\n def on_plugin_unload(self): raise RuntimeError("unload")',
             "unload", "UNLOAD_FAILED"),
        ):
            with self.subTest(message=message):
                result = self.run_worker(PREAMBLE + body)
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(result.stdout.splitlines()[-1], f"LUNA/1 {status}".encode())
                path = self.root / "plugin-sample.log"
                log = path.read_text(encoding="utf-8")
                self.assertIn("Traceback", log)
                self.assertIn(message, log)
                path.unlink()

    def test_unknown_input(self):
        result = self.run_worker(PREAMBLE + 'class A(BasePlugin): pass', command=b'?')
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(result.stdout.splitlines(), [b"LUNA/1 LOADED", b"LUNA/1 BAD_COMMAND"])

    def test_log_limits(self):
        logger = plugin_logger(self.root, "rotation")
        try:
            for i in range(90):
                logger.warning("row %d %s", i, "🌙" * 2000)
        finally:
            for handler in logger.handlers[:]:
                logger.removeHandler(handler)
                handler.close()
        files = list(self.root.glob("plugin-rotation.log*"))
        self.assertEqual(len(files), 2)
        for path in files:
            self.assertLess(path.stat().st_size, 70_000)


@unittest.skipUnless(HOST, "set LUNA_LIFECYCLE_HOST to the built Qt executable")
class NativeLifecycleTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)

    def cycle(self, source, *options, timeout_ms=5000):
        path = self.root / "trusted.py"
        path.write_text(source, encoding="utf-8")
        return subprocess.run(
            [HOST, "--approve-sha256", hashlib.sha256(path.read_bytes()).hexdigest(),
             "--timeout-ms", str(timeout_ms), *options, sys.executable, path, self.root],
            capture_output=True, timeout=20,
        )

    def test_reload_uses_fresh_worker_and_unloads_once(self):
        source = PREAMBLE + '''
import os
class Sample(BasePlugin):
    def on_plugin_load(self): self.logger.info("starting %d", os.getpid())
    def on_plugin_unload(self): self.logger.info("stopped %d", os.getpid())
'''
        result = self.cycle(source, "--reload")
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = (self.root / "plugin-sample.log").read_text(encoding="utf-8").splitlines()
        self.assertEqual([s.split()[-2] for s in lines], ["starting", "stopped"] * 2)
        pids = [s.split()[-1] for s in lines]
        self.assertEqual(pids[::2], pids[1::2])
        self.assertNotEqual(pids[0], pids[2])

    def test_load_and_shutdown_deadlines(self):
        for hook, expected in (("on_plugin_load", b"load"), ("on_plugin_unload", b"shutdown")):
            with self.subTest(hook=hook):
                source = PREAMBLE + f'class A(BasePlugin):\n def {hook}(self):\n  import time\n  time.sleep(60)'
                result = self.cycle(source, timeout_ms=1500)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(expected + b" timed out", result.stderr)
        result = self.cycle(EXAMPLE.read_text(encoding="utf-8"))
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_leaked_thread_cannot_keep_host_waiting(self):
        source = PREAMBLE + '''
import threading
class Sample(BasePlugin):
    def on_plugin_load(self):
        threading.Thread(target=threading.Event().wait, daemon=False).start()
'''
        result = self.cycle(source, timeout_ms=1500)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"shutdown timed out", result.stderr)

    def test_worker_crash_is_reported(self):
        result = self.cycle(PREAMBLE + 'import os\nos._exit(42)')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"without completing", result.stderr)

    def test_missing_interpreter(self):
        result = subprocess.run(
            [HOST, "--approve-sha256", "0" * 64, self.root / "absent", EXAMPLE, self.root],
            capture_output=True, timeout=10,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"Could not start", result.stderr)
