import json
import logging
from pathlib import Path
import runpy
import unittest
from unittest.mock import Mock

from lunaengine.metadata import parse_metadata

EXAMPLE = Path(__file__).resolve().parents[1] / "examples/game_stat_informer.plugin"


class GameStatTest(unittest.TestCase):
    def setUp(self):
        self.plugin = runpy.run_path(str(EXAMPLE))["GameInformerPlugin"]()
        self.plugin.logger = logging.getLogger("test.game")
        self.plugin._notice = lambda _: None
        self.plugin._command_settings = {
            "osu_client_id": "123", "osu_client_secret": "fixture",
            "osu_favorites": "friend=Player", "osu_map_favorites": "fav=123",
            "osu_show_avatar": False, "mc_show_icon": False,
        }
        self.plugin.on_plugin_load()
        self.plugin._http_post_json = Mock(return_value=(200, '{"access_token":"fixture-token"}'))

    def api(self, url, headers=None):
        user = {"id": 42, "username": "Player", "statistics": {"pp": 1200}}
        beatmap = {"id": 123, "mode": "osu", "difficulty_rating": 5.5, "beatmapset_id": 15,
                   "beatmapset": {"id": 15, "title": "Song", "artist": "Artist"}, "version": "Hard"}
        score = {"pp": 99, "user": user, "beatmap": beatmap, "beatmapset": beatmap["beatmapset"]}
        if "/scores/recent?" in url or "/scores/best?" in url:
            data = [score]
        elif "/scores" in url:
            data = {"scores": [score]}
        elif "/users/" in url:
            data = user
        elif "/beatmaps/lookup" in url:
            data = beatmap
        elif "/beatmapsets/search" in url:
            data = {"beatmapsets": [{"id": 19, "title": "Related", "beatmaps": [dict(beatmap, id=99)]}]}
        elif "/beatmapsets/" in url:
            data = dict(beatmap["beatmapset"], beatmaps=[beatmap])
        elif url == "https://api.mcsrvstat.us/3/play.example.org:25565":
            data = {"online": True, "version": "1.21", "players": {"online": 5, "max": 20}}
        else:
            self.fail("Unexpected API endpoint " + url)
        if "osu.ppy.sh" in url:
            self.assertEqual(headers["Authorization"], "Bearer fixture-token")
        return 200, json.dumps(data)

    def test_all_commands(self):
        self.plugin._http_get_text = self.api
        cases = {
            ".mc play.example.org:25565": "5 / 20",
            ".osu friend mania": "Player",
            ".osu recent Player taiko": "Последний скор",
            ".osu top Player catch": "99.00pp",
            ".osu vs Player Rival std": "Player",
            ".osumap fav": "Song",
            ".osumap top 123": "Топ скоры",
            ".osumap set https://osu.ppy.sh/beatmapsets/15": "Диффы сета",
            ".osumap similar 123": "Related",
            ".osumap random 5-6 std": "Случайная карта",
        }
        for command, expected in cases.items():
            with self.subTest(command=command):
                result = self.plugin.handle_chat_command(command)
                self.assertIn(expected, result["text"])
                self.assertNotIn("fixture", result["text"])
        self.plugin._http_post_json.assert_called_once()

    def test_empty_recent_scores(self):
        self.plugin._fetch_osu_profile = Mock(return_value={"id": 42, "username": "Player"})
        self.plugin._osu_api_get = Mock(return_value=[])
        self.assertIn("нет недавних скоров", self.plugin.handle_chat_command(".osu recent Player")["text"])

    def test_metadata_and_formatting(self):
        self.assertEqual(parse_metadata(EXAMPLE.read_bytes())["__commands__"], [".mc", ".osu", ".osumap"])
        self.plugin._send_result(None, "😀 <b>x&amp;y</b>")
        self.assertEqual(self.plugin._result["tags"], [[3, 3, "b"]])
        self.assertEqual(self.plugin._result["text"], "😀 x&y")
