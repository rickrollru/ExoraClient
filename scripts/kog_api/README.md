# Local KoG map API

Run from this directory with Python 3.12 and a desktop session.

```sh
python -m pip install playwright==1.66.1
python -m playwright install chromium --no-shell
python server.py
```

Leave the dedicated Chromium window open. The first request loads the public
[KoG catalog](https://kog.tw/#p=maps). Close the window or press Ctrl+C to stop.
No account required. This unofficial reader depends on the website layout and availability.

- [GET /v1/maps](http://127.0.0.1:8765/v1/maps) returns the catalog, cached for one hour.
- [GET /v1/map?name=001&limit=10](http://127.0.0.1:8765/v1/map?name=001&limit=10)
  returns map, difficulty, stars, fetched_at (UTC) and top, cached for five minutes.
  Each entry has rank, player (null if blank) and seconds. Use a URL-encoded map
  name and keep leading zeros. Limit defaults to 10, maximum 99. Zero skips the
  leaderboard and uses catalog data only.

The server listens on loopback only. Call it from a local application or backend.
Requests are serialized with a two-second pause between website loads.
HTTP 400 means invalid input, 404 unknown map, 502 unavailable or unreadable data
(including missing ranking tables). A website verification prompt may interrupt loading.
