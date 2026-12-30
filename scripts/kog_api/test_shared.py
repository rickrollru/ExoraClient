import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from shared import Cache, handle, PLAYER
from server import point_history


class SharedApiTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "maps.sqlite3"
        self.cache = Cache(self.path)
        self.addCleanup(self.cache.db.close)
        self.map = dict(map="001", difficulty="Main", stars=1)
        self.cache.save("", {"001": self.map})
        self.cache.save("001", dict(self.map, top=[
            dict(rank=1, player="A", seconds=17.1),
            dict(rank=2, player=None, seconds=17.2),
        ]))

    def test_player(self):
        for query in ("", "a&name=b", "%0A", "A"*17):
            self.assertEqual(handle(self.cache, "/v1/player?name=" + query)[0], 400)
        self.cache.save(PLAYER + "001", {"player": "001", "points": 31})
        status, data = handle(self.cache, "/v1/player?name=001")
        self.assertEqual((status, data["points"], data["stale"]), (200, 31, False))
        self.assertNotIn("player", handle(self.cache, "/v1/map?name=001")[1])

    def test_player_refresh_without_wait(self):
        key = PLAYER + "EL"
        self.cache.save(key, {"player": "EL", "points": 204})
        with patch("shared.time.time", return_value=10**10):
            with patch("threading.Event.wait", side_effect=AssertionError):
                for _ in range(2):
                    status, data = handle(self.cache, "/v1/player?name=EL")
                    self.assertEqual((status, data["stale"], data["refreshing"]), (200, True, True))
            self.assertEqual(self.cache.jobs.qsize(), 1)
            self.cache.finish(key, False)
            self.assertFalse(handle(self.cache, "/v1/player?name=EL")[1]["refreshing"])

    def test_monthly_points(self):
        row = {"data": '{"points":{"Name":"EL"},"points_over_time":[{"label":"2025-03","y":4},{"label":"2025-02","y":0},{"label":"2025-13","y":9}]}'}
        self.assertEqual(point_history(row, "EL"), [("2025-02", 0), ("2025-03", 4)])
        self.assertEqual(point_history(row, "Other"), [])

    def test_pending_player(self):
        with patch.object(self.cache, "get", return_value=(None, False)):
            with patch.object(self.cache, "is_pending", return_value=True):
                self.assertEqual(handle(self.cache, "/v1/player?name=EL")[0], 202)
            self.assertEqual(handle(self.cache, "/v1/player?name=EL")[0], 503)

    def test_limit_and_identity(self):
        self.assertEqual(handle(self.cache, "/v1/maps"), (200, [self.map]))
        self.assertNotIn("top", handle(self.cache, "/v1/map?name=001&limit=0")[1])
        self.assertEqual(len(handle(self.cache, "/v1/map?name=001&limit=1")[1]["top"]), 1)
        self.assertIsNone(handle(self.cache, "/v1/map?name=001")[1]["top"][1]["player"])
        self.assertEqual(handle(self.cache, "/v1/map?name=1")[0], 404)
        self.assertEqual(handle(self.cache, "/v1/map?name=001&limit=100")[0], 400)
        self.assertTrue(self.cache.jobs.empty())

    def test_shared_queue_and_stale_after_restart(self):
        cache = Cache(self.path)
        self.addCleanup(cache.db.close)
        with patch("shared.time.time", return_value=10**10):
            cache.get("001", wait=0)
            cache.get("001", wait=0)
            self.assertEqual(cache.jobs.qsize(), 1)
            cache.finish("001", False)
            status, data = handle(cache, "/v1/map?name=001")
            self.assertEqual(status, 200)
            self.assertTrue(data["stale"])
            self.assertEqual(data["top"][0]["player"], "A")


if __name__ == "__main__":
    unittest.main()
