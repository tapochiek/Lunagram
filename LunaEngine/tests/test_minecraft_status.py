import io
import json
import logging
from pathlib import Path
import runpy
from tempfile import TemporaryDirectory
import threading
import unittest
from unittest.mock import patch

EXAMPLE = Path(__file__).resolve().parents[1] / "examples" / "minecraft_status.plugin"


class MinecraftStatusTests(unittest.TestCase):
    def setUp(self):
        self.plugin = runpy.run_path(str(EXAMPLE))["MinecraftStatus"]()
        self.plugin.logger = logging.getLogger("test.minecraft")
        self.globals = self.plugin._check.__globals__

    def test_address(self):
        with TemporaryDirectory() as tmp:
            config = Path(tmp) / "minecraft-server.txt"
            read = self.globals["read_server"]
            self.assertEqual(read(config), "hypixel.net")
            config.write_text("play.example.org:25566\n", encoding="utf-8-sig")
            self.assertEqual(read(config), "play.example.org:25566")
            for bad in ("host:0", "host:65536", "foo/bar", "foo?query", "a\nb", "x" * 513):
                with self.subTest(bad=bad):
                    config.write_bytes(bad.encode())
                    with self.assertRaises(ValueError):
                        read(config)

    def test_public_status(self):
        with patch.dict(self.globals, urlopen=lambda req, timeout: io.BytesIO(json.dumps({
            "online": True, "version": "1.21", "players": {"online": 0, "max": 20}
        }).encode())):
            status = self.globals["fetch_status"]("example.org")
        render = self.globals["status_text"]
        self.assertIn("0 / 20", render("example.org", status))
        self.assertIn("1.21", render("example.org", status))
        self.assertIn("офлайн", render("example.org", {"online": False}))
        with self.assertRaises(ValueError):
            render("example.org", {"error": "unavailable"})
        with patch.dict(self.globals, urlopen=lambda req, timeout: io.BytesIO(b"x" * (512 * 1024 + 1))):
            with self.assertRaises(ValueError):
                self.globals["fetch_status"]("example.org")

    def test_disable_during_fetch(self):
        started, release, finished = (threading.Event() for _ in range(3))

        def slow_fetch(address):
            started.set()
            release.wait(3)
            return {"online": False}

        original_check = self.plugin._check

        def check(address):
            try:
                original_check(address)
            finally:
                finished.set()

        with patch.dict(self.globals, fetch_status=slow_fetch, read_server=lambda _: "example.org"):
            with patch.object(self.plugin, "_check", check), self.assertLogs("test.minecraft") as log:
                self.plugin.on_plugin_load()
                self.assertTrue(started.wait(1))
                self.plugin.on_plugin_unload()
                release.set()
                self.assertTrue(finished.wait(1))
            self.assertEqual(len(log.output), 1)
