import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from lunaengine import MAX_SOURCE_BYTES
from lunaengine.discovery import InspectionError, discover, inspect_file


SOURCE = b'__id__="simple"\n__name__="Example"\n'
FIXTURES = Path(__file__).parent / "fixtures"


class DiscoveryTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)

    def test_cli_reads_both_formats_without_running_code(self):
        marker = self.directory / "executed"
        text = f'from pathlib import Path\nPath({str(marker)!r}).touch()\n'.encode()
        source = text + SOURCE
        (self.directory / "json.py").write_bytes(source)
        fixture = (FIXTURES / "hello_world.plugin").read_bytes()
        (self.directory / "Hello.PLUGIN").write_bytes(fixture)
        (self.directory / "ignored.pyc").touch()
        (self.directory / "ignored.elyx").touch()
        result = self.cli(self.directory)
        self.assertEqual(result.returncode, 0, result.stderr)
        records = json.loads(result.stdout)
        self.assertEqual([r["file"] for r in records], ["Hello.PLUGIN", "json.py"])
        self.assertEqual(records[0]["metadata"]["__id__"], "hello_world")
        self.assertEqual(records[1]["sha256"], hashlib.sha256(source).hexdigest())
        self.assertFalse(marker.exists())

    def cli(self, directory):
        return subprocess.run(
            [sys.executable, "-I", "-m", "lunaengine", str(directory)],
            cwd=self.directory, capture_output=True, timeout=20,
        )

    def test_duplicate_ids_and_broken_file(self):
        for name, data in (
            ("a.py", SOURCE), ("b.plugin", SOURCE.replace(b"simple", b"Simple")),
            ("broken.py", b"def ("), ("valid.py", SOURCE.replace(b"simple", b"another")),
        ):
            (self.directory / name).write_bytes(data)
        result = self.cli(self.directory)
        self.assertEqual(result.returncode, 1)
        a, b, broken, valid = json.loads(result.stdout)
        self.assertEqual(a["error"], "duplicate plugin id")
        self.assertEqual(b["error"], a["error"])
        self.assertIn("error", broken)
        self.assertNotIn("error", valid)

    def test_bad_directory(self):
        self.assertEqual(self.cli(self.directory / "absent").returncode, 2)

    def test_directory_limits(self):
        for i in range(129):
            (self.directory / f"{i}.plugin").touch()
        with self.assertRaisesRegex(InspectionError, "128"):
            discover(self.directory)

    def test_oversized_file_and_directory_candidate(self):
        (self.directory / "large.py").write_bytes(b" " * (MAX_SOURCE_BYTES + 1))
        (self.directory / "folder.plugin").mkdir()
        with patch("lunaengine.discovery.subprocess.run") as run:
            records = discover(self.directory)
        run.assert_not_called()
        self.assertTrue(all("error" in r for r in records))

    @unittest.skipUnless(os.name == "posix", "POSIX file types")
    def test_link_and_fifo_are_never_opened(self):
        (self.directory / "link.plugin").symlink_to(FIXTURES / "hello_world.plugin")
        os.mkfifo(self.directory / "pipe.py")
        self.assertTrue(all("error" in r for r in discover(self.directory)))

    def test_worker_failure_is_local(self):
        path = self.directory / "ok.py"
        path.write_bytes(SOURCE)
        for failure, message in (
            (subprocess.TimeoutExpired("inspector", 5), "inspector timed out"),
            (subprocess.CalledProcessError(1, "inspector"), "inspector failed"),
            (OSError(), "unable to open source or start inspector"),
        ):
            with self.subTest(failure=failure):
                with patch("lunaengine.discovery.subprocess.run", side_effect=failure):
                    self.assertEqual(inspect_file(path), {"error": message})
        self.assertEqual(inspect_file(path)["metadata"]["__id__"], "simple")

    def test_invalid_worker_replies(self):
        path = self.directory / "ok.py"
        path.write_bytes(SOURCE)
        for output in (b"x", b"null", b'{"protocol":2}', b'{"protocol":1,"result":{}}',
                       b"x" * (128 * 1024 + 1)):
            with self.subTest(size=len(output)):
                reply = subprocess.CompletedProcess([], 0, stdout=output)
                with patch("lunaengine.discovery.subprocess.run", return_value=reply):
                    self.assertIn("error", inspect_file(path))

    def test_worker_accepts_one_bounded_frame(self):
        args = [sys.executable, "-I", "-m", "lunaengine.worker"]
        for data in (b"", b"a" * (MAX_SOURCE_BYTES + 1), b"__id__=lambda: 'x'"):
            with self.subTest(size=len(data)):
                result = subprocess.run(args, input=data, capture_output=True, timeout=10, check=True)
                self.assertIn("error", json.loads(result.stdout)["result"])
