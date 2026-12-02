import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


HOST = os.environ.get("LUNA_LIFECYCLE_HOST")


@unittest.skipUnless(HOST, "requires the native Qt host")
class PreviewTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.path = self.root / "sample.plugin"
        self.marker = self.root / "executed"
        self.source = (
            f"from pathlib import Path\nPath({str(self.marker)!r}).touch()\n"
            '__name__="Demo\\n\\u202etest"\n__id__="preview_test"\n'
            'from base_plugin import BasePlugin\nclass Plugin(BasePlugin): pass\n'
        )

    def inspect(self):
        return subprocess.run([HOST, "--preview", sys.executable, self.path],
                              capture_output=True, timeout=12)

    def test_review_does_not_execute_and_uses_same_approved_bytes(self):
        self.path.write_text(self.source, encoding="utf-8")
        result = self.inspect()
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(result.stdout)
        self.assertEqual(data["digest"], hashlib.sha256(self.path.read_bytes()).hexdigest())
        self.assertEqual(data["name"], "Demo  test")
        self.assertEqual(data["rejection"], "")
        self.assertFalse(self.marker.exists())
        cmd = [HOST, "--approve-sha256", data["digest"], sys.executable, self.path, self.root]
        self.path.write_text(self.source + "# changed", encoding="utf-8")
        refused = subprocess.run(cmd, capture_output=True, timeout=10)
        self.assertIn(b"DIGEST_MISMATCH", refused.stderr)
        self.assertFalse(self.marker.exists())
        self.path.write_text(self.source, encoding="utf-8")
        self.assertEqual(subprocess.run(cmd, capture_output=True, timeout=10).returncode, 0)
        self.assertTrue(self.marker.exists())

    def test_ineligible_plugin_can_still_be_reviewed(self):
        self.path.write_text(self.source + '__permissions__=["messages.read"]\n__requirements__=["httpx"]\n',
                             encoding="utf-8")
        data = json.loads(self.inspect().stdout)
        self.assertEqual(data["rejection"], "UNAVAILABLE_REQUIREMENTS")
        self.assertEqual(data["permissions"], ["messages.read"])
        self.assertEqual(data["requirements"], ["httpx"])
        self.assertFalse(self.marker.exists())

    def test_missing_or_invalid_file_does_not_offer_approval(self):
        self.assertNotEqual(self.inspect().returncode, 0)
        self.path.write_text("__id__ = call()", encoding="utf-8")
        self.assertNotEqual(self.inspect().returncode, 0)
