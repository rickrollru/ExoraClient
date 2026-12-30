import gc
import hashlib
import json
import os
import tempfile
import threading
import unittest
from unittest.mock import patch
from urllib.request import urlopen

import server


class ServerListTest(unittest.TestCase):
	def test_presence(self):
		with tempfile.TemporaryDirectory() as directory, patch.object(server, "DB_PATH", os.path.join(directory, "test.db")), server.ThreadingHTTPServer(("127.0.0.1", 0), server.Handler) as http:
			thread = threading.Thread(target=http.serve_forever, daemon=True)
			thread.start()

			def api(path, body=None):
				data = json.dumps(body).encode() if body else None
				with urlopen(f"http://127.0.0.1:{http.server_port}/v1/{path}", data, timeout=3) as response:
					return json.load(response)

			def beat(i, key, track=""):
				body = dict(id=str(i) * 16, secret=str(i) * 32)
				if key:
					body.update(server=key, track=track, cid=i, name=f"Test{i}", bundle="{}", hash=hashlib.sha256(b"{}").hexdigest()[:16])
				self.assertTrue(api("beat", body)["ok"])

			try:
				a, b = ("ff" + hashlib.sha256(f"exora-server|{name}".encode()).hexdigest()[:24] for name in ("First", "Second"))
				beat(1, a, "Artist - Track")
				self.assertEqual(api("server?addr=" + a)["players"][0]["track"], "Artist - Track")
				self.assertNotIn("Track", str(api("servers")))
				beat(1, a)
				self.assertEqual(api("server?addr=" + a)["players"][0]["track"], "")
				beat(2, a)
				self.assertEqual(api("servers")["servers"], {a: ["Test1", "Test2"]})
				beat(2, b)
				self.assertEqual(api("servers")["servers"], {a: ["Test1"], b: ["Test2"]})
				beat(2, None)
				self.assertEqual(api("servers")["servers"], {a: ["Test1"]})
				beat(2, "127.0.0.1:8303")
				self.assertEqual(api("servers")["servers"], {a: ["Test1"]})
				with patch.object(server, "PRESENCE_TTL", 0):
					self.assertEqual(api("servers")["servers"], {})
			finally:
				http.shutdown()
				thread.join()
				gc.collect()  # release SQLite connections before Windows removes the database


if __name__ == "__main__":
	unittest.main()
